// Linux desktop dual-window SDL2 companion preview (~8:7 AYN Thor bottom aspect).
// Shares the exact same C++ OpenGL/GLES CompanionRenderer as Android.
#include "desktop_window.h"

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/renderer.h"

#if !defined(__ANDROID__) && defined(SMS_GX_HAVE_SDL2)
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kThorBaseW = 620;  // 1240 / 2 -> exact AYN Thor 3.92" ~8:7 bottom ratio (1.148)
constexpr int kThorBaseH = 540;  // 1080 / 2

int s_cliEnabled = -1;  // -1 = auto (default ON on Linux Eclipse DS unless SMS_DUAL_SCREEN=0)
SDL_Window* s_compWindow = nullptr;
SDL_GLContext s_compCtx = nullptr;
Uint32 s_compWindowId = 0;
eclipse_ds::CompanionRenderer s_renderer;

void* sdlGetProc(const char* name) {
    return SDL_GL_GetProcAddress(name);
}

bool shouldEnableDualWindow() {
    if (s_cliEnabled >= 0) {
        return s_cliEnabled != 0;
    }
    if (const char* env = std::getenv("SMS_DUAL_SCREEN")) {
        if (std::strcmp(env, "0") == 0 || std::strcmp(env, "false") == 0 || std::strcmp(env, "off") == 0) {
            return false;
        }
        return true;
    }
    return true;
}

}  // namespace

extern "C" {

void eclipse_ds_desktop_set_enabled(int enabled) {
    s_cliEnabled = enabled ? 1 : 0;
}

void eclipse_ds_desktop_init(struct SDL_Window* mainWindow) {
    if (!mainWindow || s_compWindow || !shouldEnableDualWindow()) {
        return;
    }

    int scale = 1;
    if (const char* envScale = std::getenv("SMS_COMPANION_SCALE")) {
        const long parsed = std::strtol(envScale, nullptr, 10);
        if (parsed >= 1 && parsed <= 3) {
            scale = static_cast<int>(parsed);
        }
    }

    int compW = kThorBaseW * scale;
    int compH = kThorBaseH * scale;

    int display = SDL_GetWindowDisplayIndex(mainWindow);
    if (display < 0) display = 0;
    SDL_Rect desktop{0, 0, 1280, 800};
    if (SDL_GetDisplayUsableBounds(display, &desktop) != 0 &&
        SDL_GetDisplayBounds(display, &desktop) != 0) {
        desktop = {0, 0, 1280, 800};
    }

    // Fit within desktop while preserving AYN Thor ~8:7 proportions.
    const float maxW = static_cast<float>(desktop.w) * 0.45f;
    const float maxH = static_cast<float>(desktop.h) * 0.75f;
    if (compW > maxW || compH > maxH) {
        const float shrink = std::min(maxW / static_cast<float>(compW), maxH / static_cast<float>(compH));
        compW = std::max(310, static_cast<int>(static_cast<float>(compW) * shrink));
        compH = std::max(270, static_cast<int>(static_cast<float>(compH) * shrink));
    }

    int mainX = 0, mainY = 0, mainW = 0, mainH = 0;
    SDL_GetWindowPosition(mainWindow, &mainX, &mainY);
    SDL_GetWindowSize(mainWindow, &mainW, &mainH);

    // Place beside the 16:9 game window if room permits, otherwise directly below it.
    int compX = mainX + mainW + 16;
    int compY = mainY + std::max(0, (mainH - compH) / 2);
    if (compX + compW > desktop.x + desktop.w) {
        compX = mainX + std::max(0, (mainW - compW) / 2);
        compY = mainY + mainH + 32;
        if (compY + compH > desktop.y + desktop.h) {
            compY = std::max(desktop.y, desktop.y + desktop.h - compH);
        }
    }
    compX = std::clamp(compX, desktop.x, std::max(desktop.x, desktop.x + desktop.w - compW));

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    s_compWindow = SDL_CreateWindow("Super Mario Eclipse DS — Companion",
                                    compX, compY, compW, compH,
                                    SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!s_compWindow) {
        std::fprintf(stderr, "[eclipse-ds] secondary companion window failed: %s\n", SDL_GetError());
        return;
    }
    SDL_SetWindowMinimumSize(s_compWindow, 310, 270);

    SDL_Window* prevWin = SDL_GL_GetCurrentWindow();
    SDL_GLContext prevCtx = SDL_GL_GetCurrentContext();

    s_compCtx = SDL_GL_CreateContext(s_compWindow);
    if (!s_compCtx) {
        std::fprintf(stderr, "[eclipse-ds] companion OpenGL 3.3 context failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(s_compWindow);
        s_compWindow = nullptr;
        if (prevWin && prevCtx) SDL_GL_MakeCurrent(prevWin, prevCtx);
        return;
    }

    SDL_GL_MakeCurrent(s_compWindow, s_compCtx);
    // Avoid double-vsync wait alongside primary GX swap.
    SDL_GL_SetSwapInterval(0);

    if (!s_renderer.init(sdlGetProc)) {
        std::fprintf(stderr, "[eclipse-ds] companion renderer init failed\n");
        SDL_GL_MakeCurrent(s_compWindow, nullptr);
        SDL_GL_DeleteContext(s_compCtx);
        SDL_DestroyWindow(s_compWindow);
        s_compCtx = nullptr;
        s_compWindow = nullptr;
        if (prevWin && prevCtx) SDL_GL_MakeCurrent(prevWin, prevCtx);
        return;
    }

    s_compWindowId = SDL_GetWindowID(s_compWindow);
    eclipse_ds::globalBridge().setSecondaryDisplayActive(true);
    std::fprintf(stderr, "[eclipse-ds] companion window %dx%d ready (aspect %.2f)\n",
                 compW, compH, static_cast<float>(compW) / static_cast<float>(compH));

    // Render an initial twilight frame immediately so the window is live from frame 0.
    int drawW = 0, drawH = 0;
    SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
    if (drawW > 0 && drawH > 0) {
        const eclipse_ds::CompanionSnapshot snap = eclipse_ds::globalBridge().readSnapshot();
        s_renderer.render(drawW, drawH, snap, eclipse_ds::globalDiscAssets());
        SDL_GL_SwapWindow(s_compWindow);
    }

    SDL_GL_MakeCurrent(prevWin, prevCtx);
    // Keep keyboard/gamepad focus on the primary 16:9 game window.
    SDL_RaiseWindow(mainWindow);
}

void eclipse_ds_desktop_present(void) {
    if (!s_compWindow || !s_compCtx || !s_renderer.isInitialized()) {
        return;
    }
    int drawW = 0, drawH = 0;
    SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
    if (drawW <= 0 || drawH <= 0) {
        return;
    }
    SDL_Window* prevWin = SDL_GL_GetCurrentWindow();
    SDL_GLContext prevCtx = SDL_GL_GetCurrentContext();
    if (SDL_GL_MakeCurrent(s_compWindow, s_compCtx) != 0) {
        return;
    }
    const eclipse_ds::CompanionSnapshot snap = eclipse_ds::globalBridge().readSnapshot();
    s_renderer.render(drawW, drawH, snap, eclipse_ds::globalDiscAssets());
    SDL_GL_SwapWindow(s_compWindow);
    SDL_GL_MakeCurrent(prevWin, prevCtx);
}

int eclipse_ds_desktop_handle_event(const union SDL_Event* ev) {
    if (!ev || !s_compWindow || s_compWindowId == 0) {
        return 0;
    }

    switch (ev->type) {
    case SDL_KEYDOWN:
    case SDL_KEYUP:
        if (ev->key.keysym.scancode == SDL_SCANCODE_H) {
            if (ev->type == SDL_KEYDOWN && !ev->key.repeat) {
                eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
                const eclipse_ds::TopHudMode nextMode =
                    (bridge.requestedTopHudMode() == eclipse_ds::TopHudMode::CleanTop)
                        ? eclipse_ds::TopHudMode::ClassicTop
                        : eclipse_ds::TopHudMode::CleanTop;
                bridge.pushCommand({eclipse_ds::CommandType::SetTopHudMode,
                                    static_cast<int32_t>(nextMode)});
                std::fprintf(stderr, "[eclipse-ds] hotkey H: requesting %s\n",
                             nextMode == eclipse_ds::TopHudMode::CleanTop ? "CleanTop" : "ClassicTop");
            }
            return 1;
        }
        return 0;

    case SDL_WINDOWEVENT:
        if (ev->window.windowID != s_compWindowId) return 0;
        if (ev->window.event == SDL_WINDOWEVENT_CLOSE) {
            std::fprintf(stderr, "[eclipse-ds] companion window closed; suspending Clean Top fallback\n");
            eclipse_ds_desktop_shutdown();
        }
        return 1;

    case SDL_MOUSEBUTTONDOWN:
        if (ev->button.windowID != s_compWindowId) return 0;
        if (ev->button.button == SDL_BUTTON_LEFT) {
            int winW = 1, winH = 1, drawW = 1, drawH = 1;
            SDL_GetWindowSize(s_compWindow, &winW, &winH);
            SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
            const float sx = winW > 0 ? static_cast<float>(drawW) / static_cast<float>(winW) : 1.0f;
            const float sy = winH > 0 ? static_cast<float>(drawH) / static_cast<float>(winH) : 1.0f;
            s_renderer.onPointerEvent(drawW, drawH, 0,
                                      eclipse_ds::PointerAction::Down,
                                      static_cast<float>(ev->button.x) * sx,
                                      static_cast<float>(ev->button.y) * sy,
                                      eclipse_ds::globalBridge());
        }
        return 1;

    case SDL_MOUSEBUTTONUP:
        if (ev->button.windowID != s_compWindowId) return 0;
        if (ev->button.button == SDL_BUTTON_LEFT) {
            int winW = 1, winH = 1, drawW = 1, drawH = 1;
            SDL_GetWindowSize(s_compWindow, &winW, &winH);
            SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
            const float sx = winW > 0 ? static_cast<float>(drawW) / static_cast<float>(winW) : 1.0f;
            const float sy = winH > 0 ? static_cast<float>(drawH) / static_cast<float>(winH) : 1.0f;
            s_renderer.onPointerEvent(drawW, drawH, 0,
                                      eclipse_ds::PointerAction::Up,
                                      static_cast<float>(ev->button.x) * sx,
                                      static_cast<float>(ev->button.y) * sy,
                                      eclipse_ds::globalBridge());
        }
        return 1;

    case SDL_MOUSEMOTION:
        if (ev->motion.windowID != s_compWindowId) return 0;
        if (ev->motion.state & SDL_BUTTON_LMASK) {
            int winW = 1, winH = 1, drawW = 1, drawH = 1;
            SDL_GetWindowSize(s_compWindow, &winW, &winH);
            SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
            const float sx = winW > 0 ? static_cast<float>(drawW) / static_cast<float>(winW) : 1.0f;
            const float sy = winH > 0 ? static_cast<float>(drawH) / static_cast<float>(winH) : 1.0f;
            s_renderer.onPointerEvent(drawW, drawH, 0,
                                      eclipse_ds::PointerAction::Move,
                                      static_cast<float>(ev->motion.x) * sx,
                                      static_cast<float>(ev->motion.y) * sy,
                                      eclipse_ds::globalBridge());
        }
        return 1;

    case SDL_MOUSEWHEEL:
        if (ev->wheel.windowID != s_compWindowId) return 0;
        {
            int winW = 1, winH = 1, drawW = 1, drawH = 1;
            int mx = 0, my = 0;
            SDL_GetWindowSize(s_compWindow, &winW, &winH);
            SDL_GL_GetDrawableSize(s_compWindow, &drawW, &drawH);
            SDL_GetMouseState(&mx, &my);
            const float sx = winW > 0 ? static_cast<float>(drawW) / static_cast<float>(winW) : 1.0f;
            const float sy = winH > 0 ? static_cast<float>(drawH) / static_cast<float>(winH) : 1.0f;
            float wheelY = static_cast<float>(ev->wheel.y);
            if (ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                wheelY = -wheelY;
            }
            s_renderer.onScrollWheel(drawW, drawH,
                                     static_cast<float>(mx) * sx,
                                     static_cast<float>(my) * sy,
                                     wheelY,
                                     eclipse_ds::globalBridge());
        }
        return 1;

    default:
        return 0;
    }
}

void eclipse_ds_desktop_shutdown(void) {
    eclipse_ds::globalBridge().setSecondaryDisplayActive(false);
    SDL_Window* prevWin = SDL_GL_GetCurrentWindow();
    SDL_GLContext prevCtx = SDL_GL_GetCurrentContext();
    const bool restorePrev = prevWin && prevCtx && prevWin != s_compWindow;
    if (s_compWindow && s_compCtx) {
        SDL_GL_MakeCurrent(s_compWindow, s_compCtx);
        s_renderer.shutdown();
        SDL_GL_MakeCurrent(s_compWindow, nullptr);
    } else {
        s_renderer.shutdown();
    }
    if (s_compCtx) {
        SDL_GL_DeleteContext(s_compCtx);
        s_compCtx = nullptr;
    }
    if (s_compWindow) {
        SDL_DestroyWindow(s_compWindow);
        s_compWindow = nullptr;
    }
    s_compWindowId = 0;
    if (restorePrev) {
        SDL_GL_MakeCurrent(prevWin, prevCtx);
    }
}

}  // extern "C"

#else

#include "eclipse_ds/bridge_c.h"

extern "C" {
void eclipse_ds_desktop_set_enabled(int enabled) { (void)enabled; }
void eclipse_ds_desktop_init(struct SDL_Window* mainWindow) {
    (void)mainWindow;
    // Called after smsbootstrap reserves the low 32-bit arena, port_main allocates
    // the low game stack, map_mem1() reserves MEM1, and primary GX initializes.
    eclipse_ds_mark_runtime_ready();
}
void eclipse_ds_desktop_present(void) {}
int eclipse_ds_desktop_handle_event(const union SDL_Event* ev) { (void)ev; return 0; }
void eclipse_ds_desktop_shutdown(void) {}
}

#endif
