#ifndef ECLIPSE_DS_MAP_TAB_H
#define ECLIPSE_DS_MAP_TAB_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/map_baker.h"

#include <array>
#include <cstdint>
#include <vector>

namespace eclipse_ds {

inline constexpr float kMapMinZoom = 0.75f;
inline constexpr float kMapMaxZoom = 6.0f;
inline constexpr float kTapSlopPx = 10.0f;

enum class MapOrientation : uint8_t {
    NorthUp = 0,
    HeadingUp = 1,
};

struct MapTabLayout {
    Rect headerBar{};
    Rect mapViewport{};
    Rect toolbar{};
    Rect btnRecenter{};
    Rect btnOrientation{};
    Rect btnSpoilerShines{};
    Rect btnSpoilerBlues{};
};

struct MapCameraState {
    float centerWorldX = 0.0f;
    float centerWorldZ = 0.0f;
    float zoom = 1.0f;
    bool followPlayer = true;
    MapOrientation orientation = MapOrientation::NorthUp;
    bool showUncollectedShines = false;     // Non-spoiler default
    bool showUncollectedBlueCoins = false;  // Non-spoiler default
    uint8_t lastStageId = 255;
};

struct ProjectedPoint {
    float screenX = 0.0f;
    float screenY = 0.0f;
    bool insideViewport = false;
};

struct MapVisiblePin {
    CollectibleKind kind = CollectibleKind::Shine;
    bool collected = false;
    uint16_t flagId = 0;
    float screenX = 0.0f;
    float screenY = 0.0f;
    bool insideViewport = false;
};

struct MapRenderModel {
    MapTabLayout layout{};
    ProjectedPoint playerPos{};
    float playerArrowDirX = 0.0f;  // Screen-space unit vector (+X right, +Y down)
    float playerArrowDirY = -1.0f;
    float mapRotCos = 1.0f;        // World->Screen 2D rotation matrix [[c, -s], [s, c]]
    float mapRotSin = 0.0f;
    float pxPerWorldUnit = 1.0f;
    std::vector<MapVisiblePin> visiblePins;
    int visibleExits = 0;
    int visibleCollectedShines = 0;
    int visibleUncollectedShines = 0;
    int visibleCollectedBlueCoins = 0;
    int visibleUncollectedBlueCoins = 0;
};

// Computes non-overlapping Map tab layout inside the companion content pane.
MapTabLayout computeMapTabLayout(const Rect& contentRect, float uiScale);

// Computes the pixels-per-world-unit scale factor for the given viewport, bounds, and zoom.
float computeMapPxPerWorldUnit(const StageMapBounds& bounds, const Rect& viewport, float zoom);

// Computes the world->screen 2D rotation (cos, sin) for North-Up vs Heading-Up.
void computeMapRotation(MapOrientation orientation, float playerYawRad, float& outCos, float& outSin);

// Clamps zoom to [kMapMinZoom, kMapMaxZoom] and camera center within world bounds.
void clampMapCamera(MapCameraState& cam, const StageMapBounds& bounds);

// Updates camera when following the player or switching stages.
void syncMapCameraToSnapshot(MapCameraState& cam, const CompanionSnapshot& snap, const StageMapBounds& bounds);

// Snaps camera back to the player's position and re-enables follow mode.
void recenterMapCamera(MapCameraState& cam, float playerX, float playerZ, const StageMapBounds& bounds);

// Applies a screen-space drag pan delta (pixels) to the map camera and disables follow mode.
void panMapCameraScreenDelta(MapCameraState& cam,
                             float dxPixels,
                             float dyPixels,
                             const Rect& viewport,
                             const StageMapBounds& bounds,
                             float playerYawRad);

// Applies a zoom multiplier around a screen-space pivot point (e.g., pinch midpoint or mouse cursor).
void zoomMapCamera(MapCameraState& cam,
                   float zoomFactor,
                   float pivotScreenX,
                   float pivotScreenY,
                   const Rect& viewport,
                   const StageMapBounds& bounds,
                   float playerYawRad);

// Projects a world (X, Z) position into Map viewport screen coordinates.
ProjectedPoint worldToMapScreen(float worldX,
                                float worldZ,
                                const MapCameraState& cam,
                                const StageMapBounds& bounds,
                                const Rect& viewport,
                                float playerYawRad);

// Spoiler filter rule:
// - Exits/transit portals: ALWAYS visible.
// - Already-collected Shines & Blue Coins: ALWAYS visible.
// - Uncollected Shines: visible ONLY when showUncollectedShines == true.
// - Uncollected Blue Coins: visible ONLY when showUncollectedBlueCoins == true.
bool isMapPinVisible(const CollectiblePin& pin,
                     bool showUncollectedShines,
                     bool showUncollectedBlueCoins);

// Builds the full frame render model (projected player arrow, rotation, visible pins).
MapRenderModel buildMapRenderModel(const CompanionSnapshot& snap,
                                   const MapCameraState& cam,
                                   const StageMapBounds& bounds,
                                   const Rect& contentRect,
                                   float uiScale);

// Handles a tap on the Map tab toolbar controls (Recenter, Orientation, Shine Radar, Blue Coin Radar).
// Returns true if a Map tab control consumed the tap.
bool handleMapTabTap(MapCameraState& cam,
                     const MapTabLayout& layout,
                     float x,
                     float y,
                     const CompanionSnapshot& snap,
                     const StageMapBounds& bounds);

// --- Multi-touch / desktop mouse gesture tracker ---

enum class PointerAction : uint8_t {
    Down = 0,
    Move = 1,
    Up = 2,
    Cancel = 3,
};

struct MapGestureOutput {
    bool consumed = false;
    bool isTap = false;
    float tapX = 0.0f;
    float tapY = 0.0f;
    bool isPan = false;
    float panDx = 0.0f;
    float panDy = 0.0f;
    bool isPinch = false;
    float pinchScale = 1.0f;
    float pinchCenterX = 0.0f;
    float pinchCenterY = 0.0f;
};

class MapGestureTracker {
public:
    MapGestureOutput onPointer(int32_t pointerId, PointerAction action, float x, float y);
    MapGestureOutput onWheel(float x, float y, float wheelDeltaY);
    void reset();
    int activePointerCount() const;

private:
    struct PointerSlot {
        bool active = false;
        int32_t id = 0;
        float startX = 0.0f;
        float startY = 0.0f;
        float x = 0.0f;
        float y = 0.0f;
    };

    std::array<PointerSlot, 2> slots_{};
    bool dragged_ = false;
    bool pinched_ = false;
    float lastPinchDist_ = 0.0f;
    float lastPinchMidX_ = 0.0f;
    float lastPinchMidY_ = 0.0f;
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_MAP_TAB_H
