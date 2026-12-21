// Android OpenGL ES 3.1 Presentation surface lifecycle & JNI bridge for
// Super Mario Eclipse DS.
//
// Runs the shared C++ CompanionRenderer on a dedicated EGL 3.1 render thread
// fed by CompanionBridge::readSnapshot(), respecting Android's 32-bit
// compatibility arena reservation order and guaranteeing synchronous
// EGLSurface + ANativeWindow teardown before surfaceDestroyed() returns.

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/renderer.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <jni.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x0040
#endif

#ifndef EGL_CONTEXT_MAJOR_VERSION
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#endif

#ifndef EGL_CONTEXT_MINOR_VERSION
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#endif

namespace {

constexpr const char* kLogTag = "EclipseDS-EGL";
constexpr int kMaxTouchPointers = 10;
constexpr int kMaxQueuedTouchEvents = 128;

// Android MotionEvent masked action constants (android.view.MotionEvent).
constexpr int kActionDown = 0;
constexpr int kActionUp = 1;
constexpr int kActionMove = 2;
constexpr int kActionCancel = 3;
constexpr int kActionPointerDown = 5;
constexpr int kActionPointerUp = 6;

struct TouchFrame {
    int actionMasked = 0;
    int actionIndex = 0;
    int pointerCount = 0;
    std::array<int, kMaxTouchPointers> ids{};
    std::array<float, kMaxTouchPointers> xs{};
    std::array<float, kMaxTouchPointers> ys{};
    int surfaceWidth = 0;
    int surfaceHeight = 0;
};

void* androidGlGetProc(const char* name) {
    if (!name) return nullptr;
    if (void* p = reinterpret_cast<void*>(eglGetProcAddress(name))) {
        return p;
    }
    static void* s_glesLib = dlopen("libGLESv3.so", RTLD_LAZY | RTLD_LOCAL);
    if (s_glesLib) {
        if (void* p = dlsym(s_glesLib, name)) {
            return p;
        }
    }
    return dlsym(RTLD_DEFAULT, name);
}

class AndroidCompanionEgl {
public:
    static AndroidCompanionEgl& instance() {
        static AndroidCompanionEgl inst;
        return inst;
    }

    void onSurfaceCreated(ANativeWindow* window) {
        if (!window) return;
        std::unique_lock<std::mutex> lock(mutex_);
        // If a previous surface is still active, tear it down synchronously first.
        if (threadRunning_ && (hasActiveSurface_ || activeWindow_ != nullptr)) {
            destroySurfaceRequested_ = true;
            cv_.notify_all();
            cv_.wait(lock, [this]() {
                return !threadRunning_ || (!hasActiveSurface_ && !destroySurfaceRequested_);
            });
        }
        if (pendingWindow_) {
            ANativeWindow_release(pendingWindow_);
            pendingWindow_ = nullptr;
        }
        pendingWindow_ = window;
        width_ = std::max(0, ANativeWindow_getWidth(window));
        height_ = std::max(0, ANativeWindow_getHeight(window));
        destroySurfaceRequested_ = false;
        shutdownRequested_ = false;

        if (!threadRunning_) {
            if (renderThread_.joinable()) {
                lock.unlock();
                renderThread_.join();
                lock.lock();
            }
            threadRunning_ = true;
            renderThread_ = std::thread(&AndroidCompanionEgl::renderLoop, this);
        }
        cv_.notify_all();
    }

    void onSurfaceChanged(int width, int height) {
        std::lock_guard<std::mutex> lock(mutex_);
        width_ = std::max(0, width);
        height_ = std::max(0, height);
        cv_.notify_all();
    }

    // Blocks synchronously until the companion EGL thread releases its EGLSurface,
    // EGLContext, and ANativeWindow reference before returning to Android.
    void onSurfaceDestroyed() {
        std::unique_lock<std::mutex> lock(mutex_);
        if (pendingWindow_) {
            ANativeWindow_release(pendingWindow_);
            pendingWindow_ = nullptr;
        }
        if (!threadRunning_) {
            hasActiveSurface_ = false;
            destroySurfaceRequested_ = false;
            return;
        }
        destroySurfaceRequested_ = true;
        cv_.notify_all();
        cv_.wait(lock, [this]() {
            return !threadRunning_ || (!hasActiveSurface_ && !destroySurfaceRequested_);
        });
    }

    void enqueueTouch(const TouchFrame& frame) {
        std::lock_guard<std::mutex> lock(touchMutex_);
        if (touchQueue_.size() >= kMaxQueuedTouchEvents) {
            touchQueue_.pop_front();
        }
        touchQueue_.push_back(frame);
    }

    void shutdown() {
        std::thread toJoin;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (pendingWindow_) {
                ANativeWindow_release(pendingWindow_);
                pendingWindow_ = nullptr;
            }
            destroySurfaceRequested_ = true;
            shutdownRequested_ = true;
            cv_.notify_all();
            if (renderThread_.joinable()) {
                toJoin = std::move(renderThread_);
            }
        }
        if (toJoin.joinable()) {
            toJoin.join();
        }
        std::lock_guard<std::mutex> tlock(touchMutex_);
        touchQueue_.clear();
    }

private:
    AndroidCompanionEgl() = default;
    ~AndroidCompanionEgl() { shutdown(); }

    bool waitForRuntimeArenaLocked(std::unique_lock<std::mutex>& lock) {
        // Respect Android's 32-bit compatibility arena reservation order:
        // hold off EGL/GLES driver initialization until smsbootstrap + port_main
        // have reserved the low 4 GiB range and MEM1 (or bounded fallback timeout).
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
        while (!eclipse_ds_is_runtime_ready()) {
            if (destroySurfaceRequested_ || shutdownRequested_) {
                return false;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                __android_log_print(ANDROID_LOG_WARN, kLogTag,
                                    "Runtime arena ready signal timed out; proceeding with EGL init");
                break;
            }
            cv_.wait_for(lock, std::chrono::milliseconds(15));
        }
        return !destroySurfaceRequested_ && !shutdownRequested_;
    }

    bool initEglForWindow(ANativeWindow* window) {
        eglDisplay_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (eglDisplay_ == EGL_NO_DISPLAY) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglGetDisplay failed");
            return false;
        }
        EGLint major = 0, minor = 0;
        if (!eglInitialize(eglDisplay_, &major, &minor)) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglInitialize failed (0x%x)", eglGetError());
            eglDisplay_ = EGL_NO_DISPLAY;
            return false;
        }

        const EGLint configAttribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_NONE,
        };
        EGLConfig config = nullptr;
        EGLint numConfigs = 0;
        if (!eglChooseConfig(eglDisplay_, configAttribs, &config, 1, &numConfigs) || numConfigs <= 0) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglChooseConfig GLES3 failed (0x%x)", eglGetError());
            teardownEglAndWindow();
            return false;
        }

        EGLint format = 0;
        if (eglGetConfigAttrib(eglDisplay_, config, EGL_NATIVE_VISUAL_ID, &format)) {
            ANativeWindow_setBuffersGeometry(window, 0, 0, format);
        }

        const EGLint ctxAttribs31[] = {
            EGL_CONTEXT_MAJOR_VERSION, 3,
            EGL_CONTEXT_MINOR_VERSION, 1,
            EGL_NONE,
        };
        eglContext_ = eglCreateContext(eglDisplay_, config, EGL_NO_CONTEXT, ctxAttribs31);
        if (eglContext_ == EGL_NO_CONTEXT) {
            const EGLint ctxAttribs30[] = {
                EGL_CONTEXT_CLIENT_VERSION, 3,
                EGL_NONE,
            };
            eglContext_ = eglCreateContext(eglDisplay_, config, EGL_NO_CONTEXT, ctxAttribs30);
        }
        if (eglContext_ == EGL_NO_CONTEXT) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglCreateContext failed (0x%x)", eglGetError());
            teardownEglAndWindow();
            return false;
        }

        eglSurface_ = eglCreateWindowSurface(eglDisplay_, config, window, nullptr);
        if (eglSurface_ == EGL_NO_SURFACE) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglCreateWindowSurface failed (0x%x)", eglGetError());
            teardownEglAndWindow();
            return false;
        }

        if (!eglMakeCurrent(eglDisplay_, eglSurface_, eglSurface_, eglContext_)) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "eglMakeCurrent failed (0x%x)", eglGetError());
            teardownEglAndWindow();
            return false;
        }

        eglSwapInterval(eglDisplay_, 1);

        if (!renderer_.init(androidGlGetProc)) {
            __android_log_print(ANDROID_LOG_ERROR, kLogTag, "CompanionRenderer::init failed");
            teardownEglAndWindow();
            return false;
        }

        __android_log_print(ANDROID_LOG_INFO, kLogTag,
                            "Companion EGL %d.%d GLES 3.1 surface ready", major, minor);
        return true;
    }

    void teardownEglAndWindow() {
        if (eglDisplay_ != EGL_NO_DISPLAY) {
            if (eglContext_ != EGL_NO_CONTEXT && eglSurface_ != EGL_NO_SURFACE) {
                eglMakeCurrent(eglDisplay_, eglSurface_, eglSurface_, eglContext_);
                renderer_.shutdown();
            } else {
                renderer_.shutdown();
            }
            eglMakeCurrent(eglDisplay_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (eglSurface_ != EGL_NO_SURFACE) {
                eglDestroySurface(eglDisplay_, eglSurface_);
                eglSurface_ = EGL_NO_SURFACE;
            }
            if (eglContext_ != EGL_NO_CONTEXT) {
                eglDestroyContext(eglDisplay_, eglContext_);
                eglContext_ = EGL_NO_CONTEXT;
            }
            // NEVER call eglTerminate(eglDisplay_) here: EGL_DEFAULT_DISPLAY is
            // shared process-wide with SDL2's primary game surface. Terminating it
            // invalidates the top-screen context on sleep/lid-close/hot-unplug.
            eglReleaseThread();
            eglDisplay_ = EGL_NO_DISPLAY;
        } else {
            renderer_.shutdown();
        }
        if (activeWindow_) {
            ANativeWindow_release(activeWindow_);
            activeWindow_ = nullptr;
        }
        renderer_.onPointerEvent(0, 0, 0, eclipse_ds::PointerAction::Cancel,
                                 0.0f, 0.0f, eclipse_ds::globalBridge());
    }

    void processQueuedTouches(int drawW, int drawH) {
        std::deque<TouchFrame> batch;
        {
            std::lock_guard<std::mutex> lock(touchMutex_);
            batch.swap(touchQueue_);
        }
        eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
        for (const TouchFrame& tf : batch) {
            const int w = tf.surfaceWidth > 0 ? tf.surfaceWidth : drawW;
            const int h = tf.surfaceHeight > 0 ? tf.surfaceHeight : drawH;
            if (tf.pointerCount <= 0 || w <= 0 || h <= 0) continue;
            const int idx = std::clamp(tf.actionIndex, 0, tf.pointerCount - 1);

            switch (tf.actionMasked) {
            case kActionDown:
                // Android ACTION_DOWN always starts a fresh gesture sequence.
                renderer_.onPointerEvent(w, h, tf.ids[idx], eclipse_ds::PointerAction::Cancel,
                                         tf.xs[idx], tf.ys[idx], bridge);
                renderer_.onPointerEvent(w, h, tf.ids[idx], eclipse_ds::PointerAction::Down,
                                         tf.xs[idx], tf.ys[idx], bridge);
                break;

            case kActionPointerDown:
                renderer_.onPointerEvent(w, h, tf.ids[idx], eclipse_ds::PointerAction::Down,
                                         tf.xs[idx], tf.ys[idx], bridge);
                break;

            case kActionMove:
                for (int i = 0; i < tf.pointerCount; ++i) {
                    renderer_.onPointerEvent(w, h, tf.ids[i], eclipse_ds::PointerAction::Move,
                                             tf.xs[i], tf.ys[i], bridge);
                }
                break;

            case kActionPointerUp:
            case kActionUp:
                renderer_.onPointerEvent(w, h, tf.ids[idx], eclipse_ds::PointerAction::Up,
                                         tf.xs[idx], tf.ys[idx], bridge);
                break;

            case kActionCancel:
                renderer_.onPointerEvent(w, h, tf.ids[idx], eclipse_ds::PointerAction::Cancel,
                                         tf.xs[idx], tf.ys[idx], bridge);
                break;

            default:
                break;
            }
        }
    }

    void renderLoop() {
        while (true) {
            ANativeWindow* newWindow = nullptr;
            int drawW = 0;
            int drawH = 0;

            {
                std::unique_lock<std::mutex> lock(mutex_);

                if (destroySurfaceRequested_ || shutdownRequested_) {
                    teardownEglAndWindow();
                    hasActiveSurface_ = false;
                    destroySurfaceRequested_ = false;
                    cv_.notify_all();
                    if (shutdownRequested_) {
                        eglReleaseThread();
                        threadRunning_ = false;
                        cv_.notify_all();
                        return;
                    }
                }

                if (!hasActiveSurface_ && pendingWindow_ == nullptr) {
                    cv_.wait(lock, [this]() {
                        return pendingWindow_ != nullptr || destroySurfaceRequested_ || shutdownRequested_;
                    });
                    continue;
                }

                if (!hasActiveSurface_ && pendingWindow_ != nullptr) {
                    if (!waitForRuntimeArenaLocked(lock)) {
                        continue;
                    }
                    newWindow = pendingWindow_;
                    pendingWindow_ = nullptr;
                    activeWindow_ = newWindow;
                    hasActiveSurface_ = true;
                }

                drawW = width_;
                drawH = height_;
            }

            if (newWindow != nullptr) {
                if (!initEglForWindow(newWindow)) {
                    std::lock_guard<std::mutex> lock(mutex_);
                    teardownEglAndWindow();
                    hasActiveSurface_ = false;
                    cv_.notify_all();
                    continue;
                }
            }

            if (eglDisplay_ == EGL_NO_DISPLAY || eglSurface_ == EGL_NO_SURFACE || !renderer_.isInitialized()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }

            EGLint surfW = 0, surfH = 0;
            eglQuerySurface(eglDisplay_, eglSurface_, EGL_WIDTH, &surfW);
            eglQuerySurface(eglDisplay_, eglSurface_, EGL_HEIGHT, &surfH);
            if (surfW > 0 && surfH > 0) {
                drawW = static_cast<int>(surfW);
                drawH = static_cast<int>(surfH);
            }

            if (drawW > 0 && drawH > 0) {
                processQueuedTouches(drawW, drawH);
                const eclipse_ds::CompanionSnapshot snap = eclipse_ds::globalBridge().readSnapshot();
                renderer_.render(drawW, drawH, snap, eclipse_ds::globalDiscAssets());
                if (!eglSwapBuffers(eglDisplay_, eglSurface_)) {
                    const EGLint err = eglGetError();
                    __android_log_print(ANDROID_LOG_WARN, kLogTag,
                                        "eglSwapBuffers failed (0x%x); releasing EGL surface cleanly", err);
                    std::lock_guard<std::mutex> lock(mutex_);
                    teardownEglAndWindow();
                    hasActiveSurface_ = false;
                    cv_.notify_all();
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    ANativeWindow* pendingWindow_ = nullptr;
    ANativeWindow* activeWindow_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool hasActiveSurface_ = false;
    bool destroySurfaceRequested_ = false;
    bool shutdownRequested_ = false;
    bool threadRunning_ = false;
    std::thread renderThread_;

    EGLDisplay eglDisplay_ = EGL_NO_DISPLAY;
    EGLContext eglContext_ = EGL_NO_CONTEXT;
    EGLSurface eglSurface_ = EGL_NO_SURFACE;
    eclipse_ds::CompanionRenderer renderer_;

    std::mutex touchMutex_;
    std::deque<TouchFrame> touchQueue_;
};

}  // namespace

extern "C" {

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSurfaceCreated(
    JNIEnv* env, jclass /*clazz*/, jobject surface) {
    if (!env || !surface) return;
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "ANativeWindow_fromSurface returned null");
        return;
    }
    AndroidCompanionEgl::instance().onSurfaceCreated(window);
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSurfaceChanged(
    JNIEnv* /*env*/, jclass /*clazz*/, jint width, jint height) {
    AndroidCompanionEgl::instance().onSurfaceChanged(static_cast<int>(width), static_cast<int>(height));
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSurfaceDestroyed(
    JNIEnv* /*env*/, jclass /*clazz*/) {
    AndroidCompanionEgl::instance().onSurfaceDestroyed();
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeTouchEvent(
    JNIEnv* env, jclass /*clazz*/,
    jint actionMasked, jint actionIndex, jint pointerCount,
    jintArray pointerIds, jfloatArray xs, jfloatArray ys,
    jint surfaceWidth, jint surfaceHeight) {
    if (!env || pointerCount <= 0 || !pointerIds || !xs || !ys) return;
    const int count = std::min<int>(static_cast<int>(pointerCount), kMaxTouchPointers);
    TouchFrame frame{};
    frame.actionMasked = static_cast<int>(actionMasked);
    frame.actionIndex = static_cast<int>(actionIndex);
    frame.pointerCount = count;
    frame.surfaceWidth = static_cast<int>(surfaceWidth);
    frame.surfaceHeight = static_cast<int>(surfaceHeight);

    env->GetIntArrayRegion(pointerIds, 0, count, frame.ids.data());
    env->GetFloatArrayRegion(xs, 0, count, frame.xs.data());
    env->GetFloatArrayRegion(ys, 0, count, frame.ys.data());
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    AndroidCompanionEgl::instance().enqueueTouch(frame);
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSetSecondaryDisplayActive(
    JNIEnv* /*env*/, jclass /*clazz*/, jboolean active) {
    eclipse_ds::globalBridge().setSecondaryDisplayActive(active != JNI_FALSE);
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSetRequestedTopHudMode(
    JNIEnv* /*env*/, jclass /*clazz*/, jint mode) {
    const eclipse_ds::TopHudMode resolved = (mode == static_cast<int>(eclipse_ds::TopHudMode::ClassicTop))
        ? eclipse_ds::TopHudMode::ClassicTop
        : eclipse_ds::TopHudMode::CleanTop;
    eclipse_ds::globalBridge().setRequestedTopHudMode(resolved);
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeInitHudConfig(
    JNIEnv* env, jclass /*clazz*/, jstring configPath, jint defaultMode) {
    const char* pathChars = (env && configPath) ? env->GetStringUTFChars(configPath, nullptr) : nullptr;
    eclipse_ds_hud_init_with_default(pathChars, static_cast<int32_t>(defaultMode));
    if (pathChars) {
        env->ReleaseStringUTFChars(configPath, pathChars);
    }
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeSetMapDirectories(
    JNIEnv* env, jclass /*clazz*/, jstring customMapsDir, jstring cacheRootDir) {
    const char* customChars = (env && customMapsDir) ? env->GetStringUTFChars(customMapsDir, nullptr) : nullptr;
    const char* cacheChars = (env && cacheRootDir) ? env->GetStringUTFChars(cacheRootDir, nullptr) : nullptr;
    eclipse_ds_set_map_directories(customChars, cacheChars);
    if (customChars) {
        env->ReleaseStringUTFChars(customMapsDir, customChars);
    }
    if (cacheChars) {
        env->ReleaseStringUTFChars(cacheRootDir, cacheChars);
    }
}

JNIEXPORT void JNICALL __attribute__((visibility("default")))
Java_dev_eclipseds_android_CompanionNative_nativeShutdown(
    JNIEnv* /*env*/, jclass /*clazz*/) {
    eclipse_ds::globalBridge().setSecondaryDisplayActive(false);
    AndroidCompanionEgl::instance().shutdown();
}

}  // extern "C"
