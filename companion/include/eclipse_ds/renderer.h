#ifndef ECLIPSE_DS_RENDERER_H
#define ECLIPSE_DS_RENDERER_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/context_state.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_strip.h"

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

    // Pointer / touch tap in surface coordinates (pixels from top-left).
    bool onTap(int width, int height, float x, float y, CompanionBridge& bridge);

    // Updates last routed view & power state (used by render() and deterministic host tests).
    void syncSnapshotState(const CompanionSnapshot& snapshot, float dtSeconds);

    const CompanionUiState& uiState() const { return uiState_; }
    CompanionUiState& uiState() { return uiState_; }

    const OledPowerController& powerController() const { return powerCtrl_; }
    OledPowerController& powerController() { return powerCtrl_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    CompanionUiState uiState_{};
    OledPowerController powerCtrl_{};
    ContextRoute lastRoute_{};
    bool hasRenderTimestamp_ = false;
    std::chrono::steady_clock::time_point lastRenderTime_{};
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_RENDERER_H
