#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/map_baker.h"
#include "eclipse_ds/map_tab.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", file, line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

struct TempDir {
    fs::path path;
    TempDir() {
        const std::string tmpl = (fs::temp_directory_path() / "eclipse_ds_map_test_XXXXXX").string();
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        char* created = mkdtemp(buf.data());
        if (created) {
            path = created;
        }
    }
    ~TempDir() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    }
};

// Helper: append a horizontal quad (two upward-facing triangles) on the XZ plane at height y.
void addHorizontalQuad(std::vector<eclipse_ds::MapTriangle>& tris,
                       float x0, float z0, float x1, float z1, float y,
                       uint16_t bgType = 0, bool isGoop = false) {
    // Upward normal in right-handed Y-up: (v1 - v0) x (v2 - v0) has +Y when wound CCW looking from +Y:
    // (x0,y,z0) -> (x0,y,z1) -> (x1,y,z1): (0,0,+dz) x (+dx,0,+dz) = (0, +dz*dx, 0)
    eclipse_ds::MapTriangle t1{};
    t1.v0[0] = x0; t1.v0[1] = y; t1.v0[2] = z0;
    t1.v1[0] = x0; t1.v1[1] = y; t1.v1[2] = z1;
    t1.v2[0] = x1; t1.v2[1] = y; t1.v2[2] = z1;
    t1.surfaceType = bgType;
    t1.isGoop = isGoop;

    eclipse_ds::MapTriangle t2{};
    t2.v0[0] = x0; t2.v0[1] = y; t2.v0[2] = z0;
    t2.v1[0] = x1; t2.v1[1] = y; t2.v1[2] = z1;
    t2.v2[0] = x1; t2.v2[1] = y; t2.v2[2] = z0;
    t2.surfaceType = bgType;
    t2.isGoop = isGoop;

    tris.push_back(t1);
    tris.push_back(t2);
}

void samplePixelAtWorld(const eclipse_ds::BakedStageMap& map,
                        float wx, float wz,
                        uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    const float u = (wx - map.bounds.minX) / map.bounds.width();
    const float v = (wz - map.bounds.minZ) / map.bounds.depth();
    const uint32_t px = static_cast<uint32_t>(std::max(0.0f, std::min(static_cast<float>(map.image.width - 1), u * map.image.width)));
    const uint32_t py = static_cast<uint32_t>(std::max(0.0f, std::min(static_cast<float>(map.image.height - 1), v * map.image.height)));
    const size_t idx = (static_cast<size_t>(py) * map.image.width + px) * 4u;
    r = map.image.rgba[idx + 0];
    g = map.image.rgba[idx + 1];
    b = map.image.rgba[idx + 2];
    a = map.image.rgba[idx + 3];
}

void testTriangleSoupBakeElevationAndSurfaceTinting() {
    std::vector<eclipse_ds::MapTriangle> tris;
    // Low terrain platform on left-top (-1000..0, -1000..0) at y = 0
    addHorizontalQuad(tris, -1000.0f, -1000.0f, -100.0f, -100.0f, 0.0f, 0x0000, false);
    // High cliff plateau on right-top (100..1000, -1000..-100) at y = 600
    addHorizontalQuad(tris, 100.0f, -1000.0f, 1000.0f, -100.0f, 600.0f, 0x0000, false);
    // Water pool on left-bottom (-1000..-100, 100..1000) at y = 50 (BG_TYPE_WATER = 0x100)
    addHorizontalQuad(tris, -1000.0f, 100.0f, -100.0f, 1000.0f, 50.0f, 0x0100, false);
    // Damaging water / hazard on center-bottom (100..500, 100..1000) at y = 50 (BG_TYPE_DAMAGING_WATER = 0x101)
    addHorizontalQuad(tris, 100.0f, 100.0f, 500.0f, 1000.0f, 50.0f, 0x0101, false);
    // Goop-covered terrain on right-bottom (600..1000, 100..1000) at y = 100
    addHorizontalQuad(tris, 600.0f, 100.0f, 1000.0f, 1000.0f, 100.0f, 0x0000, true);
    // Non-walkable death plane (BG_TYPE_DEATH_PLANE = 0x800) far away — must be ignored in bounds!
    addHorizontalQuad(tris, -50000.0f, -50000.0f, 50000.0f, 50000.0f, -5000.0f, 0x0800, false);

    eclipse_ds::BakedStageMap baked;
    CHECK(eclipse_ds::bakeStageMap(tris.data(), tris.size(), 512, baked));
    CHECK(baked.valid());
    CHECK(baked.image.width == 512);
    CHECK(baked.image.height == 512);
    // Death plane must not blow out world bounds.
    CHECK(baked.bounds.minX > -3000.0f && baked.bounds.maxX < 3000.0f);
    CHECK(baked.bounds.minZ > -3000.0f && baked.bounds.maxZ < 3000.0f);
    CHECK(baked.bounds.minX <= -1000.0f && baked.bounds.maxX >= 1000.0f);
    CHECK(baked.bounds.minZ <= -1000.0f && baked.bounds.maxZ >= 1000.0f);

    uint8_t lr, lg, lb, la;
    uint8_t hr, hg, hb, ha;
    uint8_t wr, wg, wb, wa;
    uint8_t zr, zg, zb, za;
    uint8_t gr, gg, gb, ga;

    samplePixelAtWorld(baked, -550.0f, -550.0f, lr, lg, lb, la);
    samplePixelAtWorld(baked, 550.0f, -550.0f, hr, hg, hb, ha);
    samplePixelAtWorld(baked, -550.0f, 550.0f, wr, wg, wb, wa);
    samplePixelAtWorld(baked, 300.0f, 550.0f, zr, zg, zb, za);
    samplePixelAtWorld(baked, 800.0f, 550.0f, gr, gg, gb, ga);

    // Higher terrain plateau is visibly brighter than low terrain.
    const int lowLuma = lr + lg + lb;
    const int highLuma = hr + hg + hb;
    CHECK(highLuma > lowLuma + 40);

    // Water is distinctly blue-dominant.
    CHECK(wb > wr + 40 && wb > wg);

    // Hazard (damaging water) is distinctly warm/red-orange dominant.
    CHECK(zr > zb + 40 && zr > zg);

    // Goop is distinctly purple/magenta tinted (both R and B elevated over G).
    CHECK(gr > gg + 20 && gb > gg + 20);
}

void testOfflineCacheAndCustomMapPackOverride() {
    TempDir tmp;
    CHECK(!tmp.path.empty());
    const std::string customDir = (tmp.path / "custom_maps").string();
    const std::string cacheDir = (tmp.path / "baked_maps").string();
    const std::string discHash = "GMSE04_testdisc";
    const std::string stageKey = eclipse_ds::buildStageKey(61, "erto0", 0x123456789ABCDEF0ULL);
    CHECK(!stageKey.empty());

    std::vector<eclipse_ds::MapTriangle> tris;
    addHorizontalQuad(tris, -500.0f, -500.0f, 500.0f, 500.0f, 120.0f, 0x0000, false);

    // 1. First load: cache miss -> bakes offline and persists PNG + meta to cache.
    eclipse_ds::BakedStageMap first;
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 128, first));
    CHECK(first.valid());
    CHECK(!first.fromCache);
    CHECK(!first.fromCustomOverride);
    CHECK(first.image.width == 128 && first.image.height == 128);

    const fs::path cachedPng = fs::path(cacheDir) / discHash / (stageKey + ".png");
    const fs::path cachedMeta = fs::path(cacheDir) / discHash / (stageKey + ".meta");
    CHECK(fs::exists(cachedPng));
    CHECK(fs::exists(cachedMeta));

    // 2. Second load: cache hit (works even with 0 triangles passed!).
    eclipse_ds::BakedStageMap second;
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         nullptr, 0, 128, second));
    CHECK(second.valid());
    CHECK(second.fromCache);
    CHECK(!second.fromCustomOverride);
    CHECK(second.image.width == 128 && second.image.height == 128);
    CHECK(std::fabs(second.bounds.minX - first.bounds.minX) < 1e-2f);
    CHECK(std::fabs(second.bounds.maxZ - first.bounds.maxZ) < 1e-2f);

    // 3. Custom map pack override: dropping custom_maps/<stageKey>.png overrides cached/auto-baked map.
    fs::create_directories(customDir);
    eclipse_ds::RgbaImage customImg;
    customImg.width = 64;
    customImg.height = 64;
    customImg.rgba.resize(64u * 64u * 4u);
    for (size_t i = 0; i < 64u * 64u; ++i) {
        customImg.rgba[i * 4 + 0] = 0x12;
        customImg.rgba[i * 4 + 1] = 0xAB;
        customImg.rgba[i * 4 + 2] = 0x77;
        customImg.rgba[i * 4 + 3] = 0xFF;
    }
    const fs::path customPng = fs::path(customDir) / (stageKey + ".png");
    CHECK(eclipse_ds::writePngRgba(customPng.string(), customImg));

    eclipse_ds::BakedStageMap third;
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 128, third));
    CHECK(third.valid());
    CHECK(third.fromCustomOverride);
    CHECK(third.image.width == 64 && third.image.height == 64);
    CHECK(third.image.rgba[0] == 0x12 && third.image.rgba[1] == 0xAB && third.image.rgba[2] == 0x77);
    // Bounds fall back cleanly to stage collision/cached bounds when no custom .meta exists.
    CHECK(std::fabs(third.bounds.minX - first.bounds.minX) < 1e-2f);

    // 4. Verify real zlib-compressed custom PNG (DEFLATE Huffman + Sub filter) decodes identically.
    static const uint8_t kCompressedPng[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
        0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02,
        0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xB6, 0x0D, 0x24, 0x00, 0x00, 0x00,
        0x15, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0xF8, 0xCF, 0xC0, 0xF0,
        0x1F, 0x04, 0x19, 0x81, 0x34, 0x10, 0x30, 0x36, 0x02, 0x00, 0x47, 0x57,
        0x08, 0x7C, 0x95, 0x11, 0x3D, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
        0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
    };
    const fs::path compPath = fs::path(customDir) / "compressed_test.png";
    {
        FILE* f = std::fopen(compPath.string().c_str(), "wb");
        CHECK(f != nullptr);
        if (f) {
            std::fwrite(kCompressedPng, 1, sizeof(kCompressedPng), f);
            std::fclose(f);
        }
    }
    eclipse_ds::RgbaImage decodedComp;
    CHECK(eclipse_ds::readPngRgba(compPath.string(), decodedComp));
    CHECK(decodedComp.width == 2 && decodedComp.height == 2);
    CHECK(decodedComp.rgba[0] == 255 && decodedComp.rgba[1] == 0 && decodedComp.rgba[2] == 0 && decodedComp.rgba[3] == 255);
    CHECK(decodedComp.rgba[4] == 0 && decodedComp.rgba[5] == 255 && decodedComp.rgba[6] == 0 && decodedComp.rgba[7] == 255);
    CHECK(decodedComp.rgba[8] == 0 && decodedComp.rgba[9] == 0 && decodedComp.rgba[10] == 255 && decodedComp.rgba[11] == 255);
    CHECK(decodedComp.rgba[12] == 255 && decodedComp.rgba[13] == 255 && decodedComp.rgba[14] == 0 && decodedComp.rgba[15] == 128);
}

void testUniversalEclipseStageKeys() {
    // Vanilla Delfino, New Eclipse Delfino, Transit, Daisy Cruiser postgame, Peach's Castle.
    const std::string kPlaza = eclipse_ds::buildStageKey(1, "dolpic0", 0x1111ULL);
    const std::string kErto = eclipse_ds::buildStageKey(61, "erto0", 0x2222ULL);
    const std::string kTransit = eclipse_ds::buildStageKey(78, "delfino_transit0", 0x3333ULL);
    const std::string kCruiser = eclipse_ds::buildStageKey(68, "cruiser0", 0x4444ULL);
    const std::string kCastle = eclipse_ds::buildStageKey(77, "peachcastle0", 0x5555ULL);

    CHECK(!kPlaza.empty() && !kErto.empty() && !kTransit.empty() && !kCruiser.empty() && !kCastle.empty());
    CHECK(kPlaza != kErto);
    CHECK(kErto != kTransit);
    CHECK(kTransit != kCruiser);
    CHECK(kCruiser != kCastle);
    // Keys must never contain path separators.
    for (const std::string& k : {kPlaza, kErto, kTransit, kCruiser, kCastle}) {
        CHECK(k.find('/') == std::string::npos);
        CHECK(k.find('\\') == std::string::npos);
    }
}

void testWorldToMapProjectionAndNorthUpVsHeadingUp() {
    eclipse_ds::StageMapBounds bounds{};
    bounds.minX = -1000.0f;
    bounds.maxX = 1000.0f;
    bounds.minZ = -1000.0f;
    bounds.maxZ = 1000.0f;

    const eclipse_ds::Rect viewport{0.0f, 0.0f, 400.0f, 400.0f};
    const float kPi = 3.14159265f;

    eclipse_ds::MapCameraState cam{};
    cam.centerWorldX = 0.0f;
    cam.centerWorldZ = 0.0f;
    cam.zoom = 1.0f;
    cam.orientation = eclipse_ds::MapOrientation::NorthUp;

    // 1. North-Up projection: world center -> viewport center; +X -> right; -Z -> up (North).
    const auto pCenter = eclipse_ds::worldToMapScreen(0.0f, 0.0f, cam, bounds, viewport, 0.0f);
    CHECK(std::fabs(pCenter.screenX - 200.0f) < 1e-3f);
    CHECK(std::fabs(pCenter.screenY - 200.0f) < 1e-3f);
    CHECK(pCenter.insideViewport);

    const auto pEast = eclipse_ds::worldToMapScreen(500.0f, 0.0f, cam, bounds, viewport, 0.0f);
    CHECK(std::fabs(pEast.screenX - 300.0f) < 1e-3f);
    CHECK(std::fabs(pEast.screenY - 200.0f) < 1e-3f);

    const auto pNorth = eclipse_ds::worldToMapScreen(0.0f, -500.0f, cam, bounds, viewport, 0.0f);
    CHECK(std::fabs(pNorth.screenX - 200.0f) < 1e-3f);
    CHECK(std::fabs(pNorth.screenY - 100.0f) < 1e-3f);

    // 2. Heading-Up projection when player faces East (+X, yaw = +PI/2):
    //    - A landmark directly ahead (+X = +500, Z = 0) must project straight UP (screenX=200, screenY=100).
    //    - A landmark to player's right (South, X = 0, +Z = +500) must project RIGHT (screenX=300, screenY=200).
    cam.orientation = eclipse_ds::MapOrientation::HeadingUp;
    const float yawEast = 0.5f * kPi;
    const auto aheadEast = eclipse_ds::worldToMapScreen(500.0f, 0.0f, cam, bounds, viewport, yawEast);
    CHECK(std::fabs(aheadEast.screenX - 200.0f) < 1e-2f);
    CHECK(std::fabs(aheadEast.screenY - 100.0f) < 1e-2f);

    const auto rightOfEast = eclipse_ds::worldToMapScreen(0.0f, 500.0f, cam, bounds, viewport, yawEast);
    CHECK(std::fabs(rightOfEast.screenX - 300.0f) < 1e-2f);
    CHECK(std::fabs(rightOfEast.screenY - 200.0f) < 1e-2f);

    // 3. Player arrow direction in North-Up vs Heading-Up:
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 1;
    snap.playerX = 0.0f;
    snap.playerZ = 0.0f;
    snap.playerYawRad = yawEast;  // Facing +X (East)

    cam.orientation = eclipse_ds::MapOrientation::NorthUp;
    const auto northModel = eclipse_ds::buildMapRenderModel(snap, cam, bounds, {0, 0, 500, 420}, 1.0f);
    CHECK(std::fabs(northModel.playerArrowDirX - 1.0f) < 1e-2f);
    CHECK(std::fabs(northModel.playerArrowDirY - 0.0f) < 1e-2f);

    cam.orientation = eclipse_ds::MapOrientation::HeadingUp;
    const auto headingModel = eclipse_ds::buildMapRenderModel(snap, cam, bounds, {0, 0, 500, 420}, 1.0f);
    // In Heading-Up mode, the player arrow ALWAYS points straight UP (0, -1).
    CHECK(std::fabs(headingModel.playerArrowDirX - 0.0f) < 1e-2f);
    CHECK(std::fabs(headingModel.playerArrowDirY - (-1.0f)) < 1e-2f);
}

void testPanZoomClampingAndRecenter() {
    eclipse_ds::StageMapBounds bounds{};
    bounds.minX = -1000.0f;
    bounds.maxX = 1000.0f;
    bounds.minZ = -1000.0f;
    bounds.maxZ = 1000.0f;
    const eclipse_ds::Rect viewport{0.0f, 0.0f, 400.0f, 400.0f};

    eclipse_ds::MapCameraState cam{};
    cam.centerWorldX = 100.0f;
    cam.centerWorldZ = 200.0f;
    cam.zoom = 1.0f;
    cam.followPlayer = true;

    // 1. Zoom clamping (below min and above max).
    eclipse_ds::zoomMapCamera(cam, 0.01f, 200.0f, 200.0f, viewport, bounds, 0.0f);
    CHECK(std::fabs(cam.zoom - eclipse_ds::kMapMinZoom) < 1e-4f);

    eclipse_ds::zoomMapCamera(cam, 100.0f, 200.0f, 200.0f, viewport, bounds, 0.0f);
    CHECK(std::fabs(cam.zoom - eclipse_ds::kMapMaxZoom) < 1e-4f);

    // 2. Dragging pan disables followPlayer and moves camera opposite finger delta, clamped to bounds.
    cam.zoom = 2.0f;
    cam.centerWorldX = 0.0f;
    cam.centerWorldZ = 0.0f;
    cam.followPlayer = true;
    // At zoom=2.0 on 400px viewport for 2000-unit map: pxPerWorldUnit = 0.4, so +40px drag -> -100 world X.
    eclipse_ds::panMapCameraScreenDelta(cam, 40.0f, -20.0f, viewport, bounds, 0.0f);
    CHECK(!cam.followPlayer);
    CHECK(std::fabs(cam.centerWorldX - (-100.0f)) < 1e-2f);
    CHECK(std::fabs(cam.centerWorldZ - 50.0f) < 1e-2f);

    // Extreme pan clamps cleanly inside stage world bounds.
    eclipse_ds::panMapCameraScreenDelta(cam, 100000.0f, -100000.0f, viewport, bounds, 0.0f);
    CHECK(cam.centerWorldX >= bounds.minX - 1e-3f && cam.centerWorldX <= bounds.maxX + 1e-3f);
    CHECK(cam.centerWorldZ >= bounds.minZ - 1e-3f && cam.centerWorldZ <= bounds.maxZ + 1e-3f);

    // 3. One-tap Recenter restores followPlayer and snaps center back to player's live world coords.
    eclipse_ds::recenterMapCamera(cam, 350.0f, -425.0f, bounds);
    CHECK(cam.followPlayer);
    CHECK(std::fabs(cam.centerWorldX - 350.0f) < 1e-3f);
    CHECK(std::fabs(cam.centerWorldZ - (-425.0f)) < 1e-3f);

    // 4. Zoom around an off-center pivot preserves the world point under the pivot when not following.
    cam.followPlayer = false;
    cam.orientation = eclipse_ds::MapOrientation::NorthUp;
    cam.centerWorldX = 0.0f;
    cam.centerWorldZ = 0.0f;
    cam.zoom = 1.0f;
    const auto beforePivot = eclipse_ds::worldToMapScreen(250.0f, -250.0f, cam, bounds, viewport, 0.0f);
    eclipse_ds::zoomMapCamera(cam, 2.0f, beforePivot.screenX, beforePivot.screenY, viewport, bounds, 0.0f);
    const auto afterPivot = eclipse_ds::worldToMapScreen(250.0f, -250.0f, cam, bounds, viewport, 0.0f);
    CHECK(std::fabs(afterPivot.screenX - beforePivot.screenX) < 1e-2f);
    CHECK(std::fabs(afterPivot.screenY - beforePivot.screenY) < 1e-2f);

    // 5. Drag-pan in Heading-Up mode moves projected landmarks along the screen drag vector.
    cam.orientation = eclipse_ds::MapOrientation::HeadingUp;
    cam.centerWorldX = 0.0f;
    cam.centerWorldZ = 0.0f;
    cam.zoom = 2.0f;
    const float yawEast = 0.5f * 3.14159265f;
    const auto p0 = eclipse_ds::worldToMapScreen(100.0f, 50.0f, cam, bounds, viewport, yawEast);
    eclipse_ds::panMapCameraScreenDelta(cam, 24.0f, -16.0f, viewport, bounds, yawEast);
    const auto p1 = eclipse_ds::worldToMapScreen(100.0f, 50.0f, cam, bounds, viewport, yawEast);
    CHECK(std::fabs((p1.screenX - p0.screenX) - 24.0f) < 1e-2f);
    CHECK(std::fabs((p1.screenY - p0.screenY) - (-16.0f)) < 1e-2f);
}

void testNonSpoilerDefaultAndIndependentSpoilerToggles() {
    eclipse_ds::StageMapBounds bounds{};
    bounds.minX = -1000.0f;
    bounds.maxX = 1000.0f;
    bounds.minZ = -1000.0f;
    bounds.maxZ = 1000.0f;

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 61;  // Erto Rock
    snap.playerX = 0.0f;
    snap.playerZ = 0.0f;
    snap.pinCount = 5;
    // Pin 0: Exit / Transit portal (always visible)
    snap.pins[0] = {200.0f, 0.0f, 100.0f, 1, static_cast<uint8_t>(eclipse_ds::CollectibleKind::ExitPortal), false};
    // Pin 1: Already-collected Shine (always visible)
    snap.pins[1] = {-200.0f, 0.0f, 100.0f, 120, static_cast<uint8_t>(eclipse_ds::CollectibleKind::Shine), true};
    // Pin 2: Uncollected Shine (hidden by default!)
    snap.pins[2] = {-300.0f, 0.0f, -150.0f, 121, static_cast<uint8_t>(eclipse_ds::CollectibleKind::Shine), false};
    // Pin 3: Already-collected Blue Coin (always visible)
    snap.pins[3] = {150.0f, 0.0f, -200.0f, 240, static_cast<uint8_t>(eclipse_ds::CollectibleKind::BlueCoin), true};
    // Pin 4: Uncollected Blue Coin (hidden by default!)
    snap.pins[4] = {400.0f, 0.0f, 300.0f, 241, static_cast<uint8_t>(eclipse_ds::CollectibleKind::BlueCoin), false};

    const eclipse_ds::Rect content{0.0f, 0.0f, 620.0f, 380.0f};
    eclipse_ds::MapCameraState cam{};

    // Default state: non-spoiler! Both toggles MUST default to OFF.
    CHECK(!cam.showUncollectedShines);
    CHECK(!cam.showUncollectedBlueCoins);

    auto mDefault = eclipse_ds::buildMapRenderModel(snap, cam, bounds, content, 1.0f);
    CHECK(mDefault.visibleExits == 1);
    CHECK(mDefault.visibleCollectedShines == 1);
    CHECK(mDefault.visibleUncollectedShines == 0);
    CHECK(mDefault.visibleCollectedBlueCoins == 1);
    CHECK(mDefault.visibleUncollectedBlueCoins == 0);
    CHECK(mDefault.visiblePins.size() == 3);

    // Tap Uncollected Shines radar button -> reveals uncollected Shines ONLY (Blue Coins stay hidden!).
    const auto& lay = mDefault.layout;
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnSpoilerShines.x + lay.btnSpoilerShines.w * 0.5f,
                                      lay.btnSpoilerShines.y + lay.btnSpoilerShines.h * 0.5f,
                                      snap, bounds));
    CHECK(cam.showUncollectedShines);
    CHECK(!cam.showUncollectedBlueCoins);

    auto mShinesOnly = eclipse_ds::buildMapRenderModel(snap, cam, bounds, content, 1.0f);
    CHECK(mShinesOnly.visibleUncollectedShines == 1);
    CHECK(mShinesOnly.visibleUncollectedBlueCoins == 0);
    CHECK(mShinesOnly.visiblePins.size() == 4);

    // Tap Uncollected Blue Coins radar button -> reveals uncollected Blue Coins too.
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnSpoilerBlues.x + lay.btnSpoilerBlues.w * 0.5f,
                                      lay.btnSpoilerBlues.y + lay.btnSpoilerBlues.h * 0.5f,
                                      snap, bounds));
    CHECK(cam.showUncollectedShines);
    CHECK(cam.showUncollectedBlueCoins);

    auto mBoth = eclipse_ds::buildMapRenderModel(snap, cam, bounds, content, 1.0f);
    CHECK(mBoth.visibleUncollectedShines == 1);
    CHECK(mBoth.visibleUncollectedBlueCoins == 1);
    CHECK(mBoth.visiblePins.size() == 5);

    // Tap Uncollected Shines radar button again -> hides Shines while keeping Blue Coins ON!
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnSpoilerShines.x + lay.btnSpoilerShines.w * 0.5f,
                                      lay.btnSpoilerShines.y + lay.btnSpoilerShines.h * 0.5f,
                                      snap, bounds));
    CHECK(!cam.showUncollectedShines);
    CHECK(cam.showUncollectedBlueCoins);

    auto mBluesOnly = eclipse_ds::buildMapRenderModel(snap, cam, bounds, content, 1.0f);
    CHECK(mBluesOnly.visibleUncollectedShines == 0);
    CHECK(mBluesOnly.visibleUncollectedBlueCoins == 1);
    CHECK(mBluesOnly.visiblePins.size() == 4);

    // Tap Orientation button -> toggles North-Up <-> Heading-Up.
    CHECK(cam.orientation == eclipse_ds::MapOrientation::NorthUp);
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnOrientation.x + lay.btnOrientation.w * 0.5f,
                                      lay.btnOrientation.y + lay.btnOrientation.h * 0.5f,
                                      snap, bounds));
    CHECK(cam.orientation == eclipse_ds::MapOrientation::HeadingUp);
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnOrientation.x + lay.btnOrientation.w * 0.5f,
                                      lay.btnOrientation.y + lay.btnOrientation.h * 0.5f,
                                      snap, bounds));
    CHECK(cam.orientation == eclipse_ds::MapOrientation::NorthUp);

    // Tap Recenter button -> re-enables followPlayer and snaps to player.
    cam.followPlayer = false;
    cam.centerWorldX = 800.0f;
    cam.centerWorldZ = 800.0f;
    snap.playerX = -120.0f;
    snap.playerZ = 95.0f;
    CHECK(eclipse_ds::handleMapTabTap(cam, lay,
                                      lay.btnRecenter.x + lay.btnRecenter.w * 0.5f,
                                      lay.btnRecenter.y + lay.btnRecenter.h * 0.5f,
                                      snap, bounds));
    CHECK(cam.followPlayer);
    CHECK(std::fabs(cam.centerWorldX - (-120.0f)) < 1e-2f);
    CHECK(std::fabs(cam.centerWorldZ - 95.0f) < 1e-2f);
}

void testGestureTrackerTapDragPinchAndWheel() {
    eclipse_ds::MapGestureTracker tracker;

    // 1. Tap (press + release within slop -> produces tap, not pan).
    auto gDown = tracker.onPointer(1, eclipse_ds::PointerAction::Down, 100.0f, 100.0f);
    CHECK(!gDown.isTap && !gDown.isPan);
    auto gMoveTiny = tracker.onPointer(1, eclipse_ds::PointerAction::Move, 103.0f, 102.0f);
    CHECK(!gMoveTiny.isPan);
    auto gUp = tracker.onPointer(1, eclipse_ds::PointerAction::Up, 103.0f, 102.0f);
    CHECK(gUp.isTap);
    CHECK(std::fabs(gUp.tapX - 103.0f) < 1e-3f);
    CHECK(tracker.activePointerCount() == 0);

    // 2. Drag pan (move past slop -> produces pan delta, release does NOT emit tap).
    tracker.onPointer(1, eclipse_ds::PointerAction::Down, 200.0f, 200.0f);
    auto gDrag = tracker.onPointer(1, eclipse_ds::PointerAction::Move, 230.0f, 215.0f);
    CHECK(gDrag.isPan);
    CHECK(std::fabs(gDrag.panDx - 30.0f) < 1e-3f);
    CHECK(std::fabs(gDrag.panDy - 15.0f) < 1e-3f);
    auto gDragUp = tracker.onPointer(1, eclipse_ds::PointerAction::Up, 230.0f, 215.0f);
    CHECK(!gDragUp.isTap);

    // 3. Two-finger pinch-zoom (distance doubles -> pinchScale ~ 2.0 around midpoint).
    tracker.onPointer(10, eclipse_ds::PointerAction::Down, 150.0f, 200.0f);
    tracker.onPointer(11, eclipse_ds::PointerAction::Down, 250.0f, 200.0f);
    CHECK(tracker.activePointerCount() == 2);
    auto gPinch = tracker.onPointer(11, eclipse_ds::PointerAction::Move, 350.0f, 200.0f);
    CHECK(gPinch.isPinch);
    CHECK(std::fabs(gPinch.pinchScale - 2.0f) < 1e-2f);
    CHECK(std::fabs(gPinch.pinchCenterX - 250.0f) < 1e-2f);
    tracker.onPointer(10, eclipse_ds::PointerAction::Up, 150.0f, 200.0f);
    tracker.onPointer(11, eclipse_ds::PointerAction::Up, 350.0f, 200.0f);
    CHECK(tracker.activePointerCount() == 0);

    // 4. Desktop scroll wheel -> zoom in on +wheel, zoom out on -wheel.
    auto gWheelIn = tracker.onWheel(220.0f, 180.0f, 1.0f);
    CHECK(gWheelIn.isPinch && gWheelIn.pinchScale > 1.0f);
    auto gWheelOut = tracker.onWheel(220.0f, 180.0f, -1.0f);
    CHECK(gWheelOut.isPinch && gWheelOut.pinchScale < 1.0f && gWheelOut.pinchScale > 0.0f);
}

void testCAbiStageCollisionSubmissionAndStoreSync() {
    TempDir tmp;
    CHECK(!tmp.path.empty());
    const std::string customDir = (tmp.path / "custom_maps").string();
    const std::string cacheDir = (tmp.path / "baked_maps").string();
    eclipse_ds_set_map_directories(customDir.c_str(), cacheDir.c_str());
    eclipse_ds_clear_stage_map();

    char stageKey[96] = {};
    const int keyLen = eclipse_ds_build_stage_key(1, "dolpic0", 0xCAFEBABE12345678ULL,
                                                  stageKey, static_cast<uint32_t>(sizeof(stageKey)));
    CHECK(keyLen > 0);
    CHECK(eclipse_ds_has_stage_map("GMSE04_test", stageKey) == 0);

    EclipseDsMapTriangleRaw rawTris[2] = {};
    rawTris[0].v0[0] = -400.0f; rawTris[0].v0[1] = 0.0f; rawTris[0].v0[2] = -400.0f;
    rawTris[0].v1[0] = -400.0f; rawTris[0].v1[1] = 0.0f; rawTris[0].v1[2] =  400.0f;
    rawTris[0].v2[0] =  400.0f; rawTris[0].v2[1] = 0.0f; rawTris[0].v2[2] =  400.0f;
    rawTris[0].surfaceType = 0x0000;
    rawTris[0].isGoop = 0;

    rawTris[1].v0[0] = -400.0f; rawTris[1].v0[1] = 0.0f; rawTris[1].v0[2] = -400.0f;
    rawTris[1].v1[0] =  400.0f; rawTris[1].v1[1] = 0.0f; rawTris[1].v1[2] =  400.0f;
    rawTris[1].v2[0] =  400.0f; rawTris[1].v2[1] = 0.0f; rawTris[1].v2[2] = -400.0f;
    rawTris[1].surfaceType = 0x0100;  // Water
    rawTris[1].isGoop = 0;

    const uint64_t gen0 = eclipse_ds::globalStageMapStore().generation();
    const int rc1 = eclipse_ds_submit_stage_collision("GMSE04_test", stageKey, rawTris, 2, 128);
    CHECK(rc1 == ECLIPSE_DS_MAP_SOURCE_BAKED);
    CHECK(eclipse_ds_has_stage_map("GMSE04_test", stageKey) == 1);
    CHECK(eclipse_ds::globalStageMapStore().generation() > gen0);

    // Clear active store and re-submit -> must load from persistent cache!
    eclipse_ds_clear_stage_map();
    CHECK(eclipse_ds_has_stage_map("GMSE04_test", stageKey) == 0);
    const int rc2 = eclipse_ds_submit_stage_collision("GMSE04_test", stageKey, rawTris, 2, 128);
    CHECK(rc2 == ECLIPSE_DS_MAP_SOURCE_CACHE);
    CHECK(eclipse_ds_has_stage_map("GMSE04_test", stageKey) == 1);

    // Drop custom override PNG and re-submit -> must load from custom override!
    fs::create_directories(customDir);
    eclipse_ds::RgbaImage customImg;
    customImg.width = 32;
    customImg.height = 32;
    customImg.rgba.assign(32u * 32u * 4u, 200u);
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / (std::string(stageKey) + ".png")).string(), customImg));
    eclipse_ds_clear_stage_map();
    const int rc3 = eclipse_ds_submit_stage_collision("GMSE04_test", stageKey, rawTris, 2, 128);
    CHECK(rc3 == ECLIPSE_DS_MAP_SOURCE_CUSTOM);

    eclipse_ds_clear_stage_map();
    eclipse_ds_set_map_directories("", "");
}

void testHumanReadableCustomMapPackFilenames() {
    TempDir tmp;
    CHECK(!tmp.path.empty());
    const std::string customDir = (tmp.path / "custom_maps").string();
    const std::string cacheDir = (tmp.path / "baked_maps").string();
    fs::create_directories(customDir);

    const std::string discHash = "GMSE04_testdisc";
    const std::string stageKey = eclipse_ds::buildStageKey(1, "Delfino Plaza", 0x11223344AABBCCDDULL);
    std::vector<eclipse_ds::MapTriangle> tris;
    addHorizontalQuad(tris, -500.0f, -500.0f, 500.0f, 500.0f, 80.0f, 0x0000, false);

    auto makeSolidPng = [](uint8_t r, uint8_t g, uint8_t b) {
        eclipse_ds::RgbaImage img;
        img.width = 16;
        img.height = 16;
        img.rgba.resize(16u * 16u * 4u);
        for (size_t i = 0; i < 16u * 16u; ++i) {
            img.rgba[i * 4 + 0] = r;
            img.rgba[i * 4 + 1] = g;
            img.rgba[i * 4 + 2] = b;
            img.rgba[i * 4 + 3] = 0xFF;
        }
        return img;
    };

    // 1. Clean <stageId>.png (e.g. s01.png) overrides baked/cached maps without any collision hash!
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / "s01.png").string(), makeSolidPng(10, 20, 30)));
    eclipse_ds::BakedStageMap mStageId{};
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 64, mStageId, 2));
    CHECK(mStageId.fromCustomOverride);
    CHECK(mStageId.image.rgba[0] == 10 && mStageId.image.rgba[1] == 20 && mStageId.image.rgba[2] == 30);

    // 2. Episode-specific s01_e2.png takes precedence over s01.png when episodeId == 2.
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / "s01_e2.png").string(), makeSolidPng(40, 50, 60)));
    eclipse_ds::BakedStageMap mStageEp{};
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 64, mStageEp, 2));
    CHECK(mStageEp.fromCustomOverride);
    CHECK(mStageEp.image.rgba[0] == 40 && mStageEp.image.rgba[1] == 50 && mStageEp.image.rgba[2] == 60);

    // 3. Human-readable <stageSlug>.png (s01_delfino_plaza.png) takes precedence over s01_e2.png / s01.png!
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / "s01_delfino_plaza.png").string(), makeSolidPng(70, 80, 90)));
    eclipse_ds::BakedStageMap mSlug{};
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 64, mSlug, 2));
    CHECK(mSlug.fromCustomOverride);
    CHECK(mSlug.image.rgba[0] == 70 && mSlug.image.rgba[1] == 80 && mSlug.image.rgba[2] == 90);

    // 4. Episode-qualified <stageSlug>_e<ep>.png (s01_delfino_plaza_e2.png) wins highest priority!
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / "s01_delfino_plaza_e2.png").string(), makeSolidPng(110, 120, 130)));
    eclipse_ds::BakedStageMap mSlugEp{};
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 64, mSlugEp, 2));
    CHECK(mSlugEp.fromCustomOverride);
    CHECK(mSlugEp.image.rgba[0] == 110 && mSlugEp.image.rgba[1] == 120 && mSlugEp.image.rgba[2] == 130);

    // 5. Collision-hash-qualified <stageKey>.png remains supported as fallback when no clean name exists.
    fs::remove(fs::path(customDir) / "s01_delfino_plaza_e2.png");
    fs::remove(fs::path(customDir) / "s01_delfino_plaza.png");
    fs::remove(fs::path(customDir) / "s01_e2.png");
    fs::remove(fs::path(customDir) / "s01.png");
    CHECK(eclipse_ds::writePngRgba((fs::path(customDir) / (stageKey + ".png")).string(), makeSolidPng(200, 210, 220)));
    eclipse_ds::BakedStageMap mHashFallback{};
    CHECK(eclipse_ds::loadOrBakeStageMap(customDir, cacheDir, discHash, stageKey,
                                         tris.data(), tris.size(), 64, mHashFallback, 2));
    CHECK(mHashFallback.fromCustomOverride);
    CHECK(mHashFallback.image.rgba[0] == 200 && mHashFallback.image.rgba[1] == 210 && mHashFallback.image.rgba[2] == 220);
}

}  // namespace

int main() {
    testTriangleSoupBakeElevationAndSurfaceTinting();
    testOfflineCacheAndCustomMapPackOverride();
    testUniversalEclipseStageKeys();
    testWorldToMapProjectionAndNorthUpVsHeadingUp();
    testPanZoomClampingAndRecenter();
    testNonSpoilerDefaultAndIndependentSpoilerToggles();
    testGestureTrackerTapDragPinchAndWheel();
    testCAbiStageCollisionSubmissionAndStoreSync();
    testHumanReadableCustomMapPackFilenames();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d map tab assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: Map baker & interactive map tab unit tests (0 failures)\n");
    return 0;
}
