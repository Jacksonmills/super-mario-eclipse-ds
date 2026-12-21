#ifndef ECLIPSE_DS_RENDERER_H
#define ECLIPSE_DS_RENDERER_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/context_state.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/map_baker.h"
#include "eclipse_ds/map_tab.h"
#include "eclipse_ds/quick_deck.h"
#include "eclipse_ds/tracker_tab.h"

#include <chrono>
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

    // Updates last routed view & power state (used by render() and deterministic host tests).
    void syncSnapshotState(const CompanionSnapshot& snapshot, float dtSeconds);

    // Multi-touch / desktop mouse pointer events (Map drag-pan/pinch-zoom, Tracker scroll, and tap dispatch).
    bool onPointerEvent(int width,
                        int height,
                        int32_t pointerId,
                        PointerAction action,
                        float x,
                        float y,
                        CompanionBridge& bridge);

    // Touch / mouse drag and scroll-wheel events for scrollable tabs (e.g. Tracker).
    bool onPointerDown(int width, int height, float x, float y, CompanionBridge& bridge);
    bool onPointerMove(int width, int height, float x, float y, CompanionBridge& bridge);
    void onPointerUp();
    bool onScrollWheel(int width, int height, float deltaY, CompanionBridge& bridge);

    // Desktop scroll-wheel zoom at cursor position (Map tab) or list scroll (Tracker tab).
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

    const OledPowerController& powerController() const { return powerCtrl_; }
    OledPowerController& powerController() { return powerCtrl_; }

    const TrackerTabController& trackerTab() const { return trackerTab_; }
    TrackerTabController& trackerTab() { return trackerTab_; }

    const QuickDeckController& quickDeck() const { return quickDeck_; }
    QuickDeckController& quickDeck() { return quickDeck_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    CompanionUiState uiState_{};
    MapCameraState mapCamera_{};
    MapGestureTracker gestures_{};
    OledPowerController powerCtrl_{};
    ContextRoute lastRoute_{};
    bool hasRenderTimestamp_ = false;
    bool hasSyncedSnapshot_ = false;
    bool hasSyncedPersistedSettings_ = false;
    std::chrono::steady_clock::time_point lastRenderTime_{};
    TrackerTabController trackerTab_{};
    QuickDeckController quickDeck_{};
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_RENDERER_H
