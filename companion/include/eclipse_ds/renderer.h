#ifndef ECLIPSE_DS_RENDERER_H
#define ECLIPSE_DS_RENDERER_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/map_baker.h"
#include "eclipse_ds/map_tab.h"

#include <cstdint>

namespace eclipse_ds {

using GlGetProcFn = void* (*)(const char* name);

class CompanionRenderer {
public:
    CompanionRenderer();
    ~CompanionRenderer();

    CompanionRenderer(const CompanionRenderer&) = delete;
    CompanionRenderer& operator=(const CompanionRenderer&) = delete;

    // Must be called with the companion GL 3.3 / GLES 3.1 context current.
    bool init(GlGetProcFn getProc);
    void shutdown();
    bool isInitialized() const;

    // Renders one frame into the currently bound framebuffer of size (width, height).
    void render(int width, int height, const CompanionSnapshot& snapshot, const DiscAssetStore& assets);
    void render(int width,
                int height,
                const CompanionSnapshot& snapshot,
                const DiscAssetStore& assets,
                const StageMapStore& mapStore);

    // Pointer / touch tap in surface coordinates (pixels from top-left).
    bool onTap(int width, int height, float x, float y, CompanionBridge& bridge);

    // Multi-touch / desktop mouse pointer events (drag-pan, pinch-zoom, and tap dispatch).
    bool onPointerEvent(int width,
                        int height,
                        int32_t pointerId,
                        PointerAction action,
                        float x,
                        float y,
                        CompanionBridge& bridge);

    // Desktop scroll-wheel zoom at cursor position (pixels from top-left).
    bool onScrollWheel(int width,
                       int height,
                       float x,
                       float y,
                       float wheelDeltaY,
                       CompanionBridge& bridge);

    const CompanionUiState& uiState() const { return uiState_; }
    CompanionUiState& uiState() { return uiState_; }

    const MapCameraState& mapCamera() const { return mapCamera_; }
    MapCameraState& mapCamera() { return mapCamera_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    CompanionUiState uiState_{};
    MapCameraState mapCamera_{};
    MapGestureTracker gestures_{};
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_RENDERER_H
