package dev.eclipseds.android;

import android.view.Surface;

/**
 * Native JNI seam into libeclipse_ds_companion.so (android_companion_egl.cpp).
 * Routes Presentation SurfaceView lifecycle, synchronous EGL teardown,
 * multi-touch events, and dual-screen state directly to the shared C++
 * CompanionBridge and CompanionRenderer.
 */
final class CompanionNative {
    static final int TOP_HUD_CLEAN = 0;
    static final int TOP_HUD_CLASSIC = 1;

    private static volatile boolean loaded;

    private CompanionNative() {}

    static void markLoaded() {
        loaded = true;
    }

    static boolean isLoaded() {
        return loaded;
    }

    static native void nativeSurfaceCreated(Surface surface);
    static native void nativeSurfaceChanged(int width, int height);
    static native void nativeSurfaceDestroyed();
    static native void nativeTouchEvent(int actionMasked, int actionIndex, int pointerCount,
                                        int[] pointerIds, float[] xs, float[] ys,
                                        int surfaceWidth, int surfaceHeight);
    static native void nativeSetSecondaryDisplayActive(boolean active);
    static native void nativeSetRequestedTopHudMode(int mode);
    static native void nativeInitHudConfig(String configPath, int defaultMode);
    static native void nativeSetMapDirectories(String customMapsDir, String cacheRootDir);
    static native void nativeShutdown();
}
