#include "eclipse_ds/map_tab.h"

#include <algorithm>
#include <cmath>

namespace eclipse_ds {

MapTabLayout computeMapTabLayout(const Rect& contentRect, float uiScale) {
    MapTabLayout out{};
    const float pad = std::max(6.0f, 10.0f * uiScale);
    const float gap = std::max(4.0f, 6.0f * uiScale);

    const Rect inner{
        contentRect.x + pad,
        contentRect.y + pad * 0.5f,
        std::max(32.0f, contentRect.w - 2.0f * pad),
        std::max(32.0f, contentRect.h - pad),
    };

    const float headerH = std::clamp(inner.h * 0.10f, 22.0f, 38.0f);
    const float toolbarH = std::clamp(inner.h * 0.145f, 34.0f, 54.0f);

    out.headerBar = Rect{inner.x, inner.y, inner.w, headerH};
    out.toolbar = Rect{inner.x, inner.y + inner.h - toolbarH, inner.w, toolbarH};

    const float vpY = out.headerBar.y + out.headerBar.h + gap * 0.6f;
    const float vpBottom = out.toolbar.y - gap * 0.6f;
    out.mapViewport = Rect{
        inner.x,
        vpY,
        inner.w,
        std::max(24.0f, vpBottom - vpY),
    };

    // Split toolbar into 4 evenly-sized, thumb-friendly touch controls:
    // [RECENTER] [NORTH/HEAD] [SHINES RADAR] [BLUES RADAR]
    const float btnGap = std::max(4.0f, 6.0f * uiScale);
    const float btnW = std::max(16.0f, (out.toolbar.w - 3.0f * btnGap) * 0.25f);
    float bx = out.toolbar.x;
    out.btnRecenter = Rect{bx, out.toolbar.y, btnW, toolbarH};
    bx += btnW + btnGap;
    out.btnOrientation = Rect{bx, out.toolbar.y, btnW, toolbarH};
    bx += btnW + btnGap;
    out.btnSpoilerShines = Rect{bx, out.toolbar.y, btnW, toolbarH};
    bx += btnW + btnGap;
    out.btnSpoilerBlues = Rect{bx, out.toolbar.y, std::max(16.0f, out.toolbar.x + out.toolbar.w - bx), toolbarH};

    return out;
}

float computeMapPxPerWorldUnit(const StageMapBounds& bounds, const Rect& viewport, float zoom) {
    const float worldSpan = std::max(1.0f, std::max(bounds.width(), bounds.depth()));
    const float vpMin = std::max(1.0f, std::min(viewport.w, viewport.h));
    const float clampedZoom = std::clamp(zoom, kMapMinZoom, kMapMaxZoom);
    return (vpMin / worldSpan) * clampedZoom;
}

void computeMapRotation(MapOrientation orientation, float playerYawRad, float& outCos, float& outSin) {
    if (orientation == MapOrientation::NorthUp) {
        outCos = 1.0f;
        outSin = 0.0f;
        return;
    }
    // Heading-Up: rotates world XZ so player's forward vector (sin(yaw), cos(yaw))
    // points straight up on screen (0, -1), while preserving right-handedness.
    outCos = -std::cos(playerYawRad);
    outSin = -std::sin(playerYawRad);
}

void clampMapCamera(MapCameraState& cam, const StageMapBounds& bounds) {
    cam.zoom = std::clamp(cam.zoom, kMapMinZoom, kMapMaxZoom);
    if (bounds.valid()) {
        cam.centerWorldX = std::clamp(cam.centerWorldX, bounds.minX, bounds.maxX);
        cam.centerWorldZ = std::clamp(cam.centerWorldZ, bounds.minZ, bounds.maxZ);
    }
}

void syncMapCameraToSnapshot(MapCameraState& cam, const CompanionSnapshot& snap, const StageMapBounds& bounds) {
    if (snap.stageId != cam.lastStageId) {
        cam.lastStageId = snap.stageId;
        cam.followPlayer = true;
        cam.zoom = 1.0f;
    }
    if (cam.followPlayer) {
        cam.centerWorldX = snap.playerX;
        cam.centerWorldZ = snap.playerZ;
    }
    clampMapCamera(cam, bounds);
}

void recenterMapCamera(MapCameraState& cam, float playerX, float playerZ, const StageMapBounds& bounds) {
    cam.followPlayer = true;
    cam.centerWorldX = playerX;
    cam.centerWorldZ = playerZ;
    clampMapCamera(cam, bounds);
}

void panMapCameraScreenDelta(MapCameraState& cam,
                             float dxPixels,
                             float dyPixels,
                             const Rect& viewport,
                             const StageMapBounds& bounds,
                             float playerYawRad) {
    if (viewport.w <= 1.0f || viewport.h <= 1.0f) return;
    const float ppu = computeMapPxPerWorldUnit(bounds, viewport, cam.zoom);
    if (ppu <= 1e-6f) return;

    float c = 1.0f, s = 0.0f;
    computeMapRotation(cam.orientation, playerYawRad, c, s);

    // Inverse of M = [[c, -s], [s, c]] is M^T = [[c, s], [-s, c]].
    // Dragging finger by (+dx, +dy) moves the map with the finger -> camera center shifts opposite.
    const float dwx = (c * dxPixels + s * dyPixels) / ppu;
    const float dwz = (-s * dxPixels + c * dyPixels) / ppu;

    cam.followPlayer = false;
    cam.centerWorldX -= dwx;
    cam.centerWorldZ -= dwz;
    clampMapCamera(cam, bounds);
}

void zoomMapCamera(MapCameraState& cam,
                   float zoomFactor,
                   float pivotScreenX,
                   float pivotScreenY,
                   const Rect& viewport,
                   const StageMapBounds& bounds,
                   float playerYawRad) {
    if (!std::isfinite(zoomFactor) || zoomFactor <= 0.0f) return;
    const float oldZoom = std::clamp(cam.zoom, kMapMinZoom, kMapMaxZoom);
    const float newZoom = std::clamp(oldZoom * zoomFactor, kMapMinZoom, kMapMaxZoom);
    if (std::fabs(newZoom - oldZoom) < 1e-5f) {
        cam.zoom = newZoom;
        clampMapCamera(cam, bounds);
        return;
    }

    const float oldPpu = computeMapPxPerWorldUnit(bounds, viewport, oldZoom);
    const float newPpu = computeMapPxPerWorldUnit(bounds, viewport, newZoom);
    const float vpCx = viewport.x + viewport.w * 0.5f;
    const float vpCy = viewport.y + viewport.h * 0.5f;

    // Keep the world point under (pivotScreenX, pivotScreenY) anchored when not following player.
    if (!cam.followPlayer && oldPpu > 1e-6f && newPpu > 1e-6f) {
        const float relX = pivotScreenX - vpCx;
        const float relY = pivotScreenY - vpCy;
        float c = 1.0f, s = 0.0f;
        computeMapRotation(cam.orientation, playerYawRad, c, s);
        const float invDiff = (1.0f / oldPpu) - (1.0f / newPpu);
        cam.centerWorldX += (c * relX + s * relY) * invDiff;
        cam.centerWorldZ += (-s * relX + c * relY) * invDiff;
    }

    cam.zoom = newZoom;
    clampMapCamera(cam, bounds);
}

ProjectedPoint worldToMapScreen(float worldX,
                                float worldZ,
                                const MapCameraState& cam,
                                const StageMapBounds& bounds,
                                const Rect& viewport,
                                float playerYawRad) {
    ProjectedPoint out{};
    const float ppu = computeMapPxPerWorldUnit(bounds, viewport, cam.zoom);
    float c = 1.0f, s = 0.0f;
    computeMapRotation(cam.orientation, playerYawRad, c, s);

    const float wx = worldX - cam.centerWorldX;
    const float wz = worldZ - cam.centerWorldZ;

    const float rx = c * wx - s * wz;
    const float ry = s * wx + c * wz;

    out.screenX = viewport.x + viewport.w * 0.5f + rx * ppu;
    out.screenY = viewport.y + viewport.h * 0.5f + ry * ppu;
    out.insideViewport = viewport.contains(out.screenX, out.screenY);
    return out;
}

bool isMapPinVisible(const CollectiblePin& pin,
                     bool showUncollectedShines,
                     bool showUncollectedBlueCoins) {
    const auto kind = static_cast<CollectibleKind>(pin.kind);
    switch (kind) {
    case CollectibleKind::ExitPortal:
        return true;
    case CollectibleKind::Shine:
        return pin.collected || showUncollectedShines;
    case CollectibleKind::BlueCoin:
        return pin.collected || showUncollectedBlueCoins;
    }
    return false;
}

MapRenderModel buildMapRenderModel(const CompanionSnapshot& snap,
                                   const MapCameraState& cam,
                                   const StageMapBounds& bounds,
                                   const Rect& contentRect,
                                   float uiScale) {
    MapRenderModel model{};
    model.layout = computeMapTabLayout(contentRect, uiScale);
    model.pxPerWorldUnit = computeMapPxPerWorldUnit(bounds, model.layout.mapViewport, cam.zoom);
    computeMapRotation(cam.orientation, snap.playerYawRad, model.mapRotCos, model.mapRotSin);

    model.playerPos = worldToMapScreen(snap.playerX, snap.playerZ, cam, bounds,
                                       model.layout.mapViewport, snap.playerYawRad);

    // Transform player's world forward vector (sin(yaw), cos(yaw)) into screen direction.
    const float fx = std::sin(snap.playerYawRad);
    const float fy = std::cos(snap.playerYawRad);
    model.playerArrowDirX = model.mapRotCos * fx - model.mapRotSin * fy;
    model.playerArrowDirY = model.mapRotSin * fx + model.mapRotCos * fy;
    const float len = std::hypot(model.playerArrowDirX, model.playerArrowDirY);
    if (len > 1e-5f) {
        model.playerArrowDirX /= len;
        model.playerArrowDirY /= len;
    } else {
        model.playerArrowDirX = 0.0f;
        model.playerArrowDirY = -1.0f;
    }

    const uint16_t count = std::min<uint16_t>(snap.pinCount, static_cast<uint16_t>(kMaxStagePins));
    model.visiblePins.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        const CollectiblePin& pin = snap.pins[i];
        if (!isMapPinVisible(pin, cam.showUncollectedShines, cam.showUncollectedBlueCoins)) {
            continue;
        }
        const ProjectedPoint pt = worldToMapScreen(pin.x, pin.z, cam, bounds,
                                                   model.layout.mapViewport, snap.playerYawRad);
        MapVisiblePin vp{};
        vp.kind = static_cast<CollectibleKind>(pin.kind);
        vp.collected = pin.collected;
        vp.flagId = pin.flagId;
        vp.screenX = pt.screenX;
        vp.screenY = pt.screenY;
        vp.insideViewport = pt.insideViewport;
        model.visiblePins.push_back(vp);

        switch (vp.kind) {
        case CollectibleKind::ExitPortal:
            ++model.visibleExits;
            break;
        case CollectibleKind::Shine:
            if (vp.collected) ++model.visibleCollectedShines;
            else ++model.visibleUncollectedShines;
            break;
        case CollectibleKind::BlueCoin:
            if (vp.collected) ++model.visibleCollectedBlueCoins;
            else ++model.visibleUncollectedBlueCoins;
            break;
        }
    }
    return model;
}

bool handleMapTabTap(MapCameraState& cam,
                     const MapTabLayout& layout,
                     float x,
                     float y,
                     const CompanionSnapshot& snap,
                     const StageMapBounds& bounds) {
    if (layout.btnRecenter.contains(x, y)) {
        recenterMapCamera(cam, snap.playerX, snap.playerZ, bounds);
        return true;
    }
    if (layout.btnOrientation.contains(x, y)) {
        cam.orientation = (cam.orientation == MapOrientation::NorthUp)
            ? MapOrientation::HeadingUp
            : MapOrientation::NorthUp;
        return true;
    }
    if (layout.btnSpoilerShines.contains(x, y)) {
        cam.showUncollectedShines = !cam.showUncollectedShines;
        return true;
    }
    if (layout.btnSpoilerBlues.contains(x, y)) {
        cam.showUncollectedBlueCoins = !cam.showUncollectedBlueCoins;
        return true;
    }
    return false;
}

}  // namespace eclipse_ds
