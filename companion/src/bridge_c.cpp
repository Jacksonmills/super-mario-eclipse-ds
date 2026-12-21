#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_mode.h"
#include "eclipse_ds/map_baker.h"
#include "eclipse_ds/quick_deck.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace {

std::mutex g_hudCtrlMutex;
std::atomic<bool> s_runtimeReady{false};

void resolveEffectiveMapDirectories(std::string& outCustomDir, std::string& outCacheDir) {
    namespace fs = std::filesystem;
    const eclipse_ds::StageMapStore& store = eclipse_ds::globalStageMapStore();
    outCustomDir = store.customMapsDir();
    outCacheDir = store.cacheRootDir();

    if (outCustomDir.empty()) {
        if (const char* envCustom = std::getenv("SMS_CUSTOM_MAPS_DIR"); envCustom && envCustom[0]) {
            outCustomDir = envCustom;
        } else if (const char* saveDir = std::getenv("SMS_SAVE_DIR"); saveDir && saveDir[0]) {
            const fs::path p(saveDir);
            outCustomDir = ((p.has_parent_path() ? p.parent_path() : p) / "custom_maps").string();
        } else if (const char* xdgData = std::getenv("XDG_DATA_HOME"); xdgData && xdgData[0]) {
            outCustomDir = (fs::path(xdgData) / "eclipse-ds" / "custom_maps").string();
        } else if (const char* home = std::getenv("HOME"); home && home[0]) {
            outCustomDir = (fs::path(home) / ".local" / "share" / "eclipse-ds" / "custom_maps").string();
        }
    }

    if (outCacheDir.empty()) {
        if (const char* envCache = std::getenv("SMS_MAP_CACHE_DIR"); envCache && envCache[0]) {
            outCacheDir = envCache;
        } else if (const char* saveDir = std::getenv("SMS_SAVE_DIR"); saveDir && saveDir[0]) {
            const fs::path p(saveDir);
            outCacheDir = ((p.has_parent_path() ? p.parent_path() : p) / "baked_maps").string();
        } else if (const char* xdgCache = std::getenv("XDG_CACHE_HOME"); xdgCache && xdgCache[0]) {
            outCacheDir = (fs::path(xdgCache) / "eclipse-ds" / "baked_maps").string();
        } else if (const char* home = std::getenv("HOME"); home && home[0]) {
            outCacheDir = (fs::path(home) / ".cache" / "eclipse-ds" / "baked_maps").string();
        }
    }
}

}  // namespace

extern "C" {

void eclipse_ds_mark_runtime_ready(void) {
    s_runtimeReady.store(true, std::memory_order_release);
}

int eclipse_ds_is_runtime_ready(void) {
    return s_runtimeReady.load(std::memory_order_acquire) ? 1 : 0;
}

void eclipse_ds_publish_snapshot_raw(const struct EclipseDsSnapshotRaw* raw) {
    eclipse_ds_mark_runtime_ready();
    if (!raw) {
        return;
    }
    eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = static_cast<eclipse_ds::GamePhase>(raw->phase);
    snap.fadeAlpha = raw->fadeAlpha;
    snap.stageId = raw->stageId;
    snap.episodeId = raw->episodeId;
    snap.activeCharacter = raw->activeCharacter;
    snap.unlockedCharMask = raw->unlockedCharMask;
    snap.playerX = raw->playerX;
    snap.playerY = raw->playerY;
    snap.playerZ = raw->playerZ;
    snap.playerYawRad = raw->playerYawRad;
    snap.health = raw->health;
    snap.lives = raw->lives;
    snap.coins = raw->coins;
    snap.redCoins = raw->redCoins;
    snap.redCoinsActive = raw->redCoinsActive != 0;
    snap.currentNozzle = raw->currentNozzle;
    snap.secondaryNozzle = raw->secondaryNozzle;
    snap.fluddWaterRatio = raw->fluddWaterRatio;
    snap.hasFludd = raw->hasFludd != 0;
    snap.abilityChargeRatio = raw->abilityChargeRatio;
    snap.abilityCount = raw->abilityCount;
    std::memcpy(snap.shineBits, raw->shineBits, sizeof(snap.shineBits));
    std::memcpy(snap.blueCoinBits, raw->blueCoinBits, sizeof(snap.blueCoinBits));
    snap.stageShineGot = raw->stageShineGot;
    snap.stageShineTotal = raw->stageShineTotal;
    snap.stageBlueGot = raw->stageBlueGot;
    snap.stageBlueTotal = raw->stageBlueTotal;
    snap.totalShines = raw->totalShines;
    snap.totalBlueCoins = raw->totalBlueCoins;
    snap.secondaryDisplayActive = bridge.isSecondaryDisplayActive();
    snap.effectiveTopHud = eclipse_ds::resolveEffectiveTopHud(
        bridge.requestedTopHudMode(), snap.secondaryDisplayActive);

    const uint16_t pinCount = std::min<uint16_t>(raw->pinCount, static_cast<uint16_t>(eclipse_ds::kMaxStagePins));
    snap.pinCount = pinCount;
    for (uint16_t i = 0; i < pinCount; ++i) {
        snap.pins[i].x = raw->pins[i].x;
        snap.pins[i].y = raw->pins[i].y;
        snap.pins[i].z = raw->pins[i].z;
        snap.pins[i].flagId = raw->pins[i].flagId;
        snap.pins[i].kind = raw->pins[i].kind;
        snap.pins[i].collected = raw->pins[i].collected != 0;
    }

    for (size_t i = 0; i < eclipse_ds::kSaveSlotCount; ++i) {
        snap.saveSlots[i].present = raw->saveSlots[i].present != 0;
        snap.saveSlots[i].totalShines = raw->saveSlots[i].totalShines;
        snap.saveSlots[i].totalBlueCoins = raw->saveSlots[i].totalBlueCoins;
        snap.saveSlots[i].unlockedCharMask = raw->saveSlots[i].unlockedCharMask;
    }

    std::memcpy(snap.stageName, raw->stageName, sizeof(snap.stageName));
    snap.stageName[sizeof(snap.stageName) - 1] = '\0';
    std::memcpy(snap.episodeName, raw->episodeName, sizeof(snap.episodeName));
    snap.episodeName[sizeof(snap.episodeName) - 1] = '\0';

    bridge.publishSnapshot(snap);
}

int eclipse_ds_pop_command_raw(uint8_t* outType, int32_t* outArg0) {
    eclipse_ds::CompanionCommand cmd{};
    if (!eclipse_ds::globalBridge().popCommand(cmd)) {
        return 0;
    }
    if (outType) {
        *outType = static_cast<uint8_t>(cmd.type);
    }
    if (outArg0) {
        *outArg0 = cmd.arg0;
    }
    return 1;
}

int eclipse_ds_is_secondary_display_active(void) {
    return eclipse_ds::globalBridge().isSecondaryDisplayActive() ? 1 : 0;
}

uint8_t eclipse_ds_get_effective_top_hud(void) {
    const eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    return static_cast<uint8_t>(
        eclipse_ds::resolveEffectiveTopHud(bridge.requestedTopHudMode(),
                                           bridge.isSecondaryDisplayActive()));
}

void eclipse_ds_hud_init_with_path(const char* configPath) {
    std::lock_guard<std::mutex> lock(g_hudCtrlMutex);
    eclipse_ds::HudModeController& ctrl = eclipse_ds::globalHudModeController();
    std::string resolved;
    if (configPath && configPath[0] != '\0') {
        resolved = std::string(configPath);
    } else if (!ctrl.configPath().empty()) {
        resolved = ctrl.configPath();
    } else {
        resolved = eclipse_ds::resolveDefaultConfigPath();
    }
    ctrl.loadFromDisk(resolved);
    eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    ctrl.setSecondaryDisplayActive(bridge.isSecondaryDisplayActive());
    bridge.setRequestedTopHudMode(ctrl.requestedMode());
    bridge.setExperimentalExactStates(ctrl.experimentalExactStates());
}

void eclipse_ds_hud_init_with_default(const char* configPath, int32_t defaultMode) {
    std::lock_guard<std::mutex> lock(g_hudCtrlMutex);
    eclipse_ds::HudModeController& ctrl = eclipse_ds::globalHudModeController();
    const std::string resolved = (configPath && configPath[0] != '\0')
        ? std::string(configPath)
        : eclipse_ds::resolveDefaultConfigPath();
    const bool loaded = ctrl.loadFromDisk(resolved);
    if (!loaded) {
        const eclipse_ds::TopHudMode seed =
            (defaultMode == static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop))
                ? eclipse_ds::TopHudMode::ClassicTop
                : eclipse_ds::TopHudMode::CleanTop;
        ctrl.setRequestedMode(seed, true);
    }
    eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    ctrl.setSecondaryDisplayActive(bridge.isSecondaryDisplayActive());
    bridge.setRequestedTopHudMode(ctrl.requestedMode());
    bridge.setExperimentalExactStates(ctrl.experimentalExactStates());
}

void eclipse_ds_hud_init(void) {
    eclipse_ds_hud_init_with_path(nullptr);
}

int eclipse_ds_apply_hud_command_raw(uint8_t cmdType, int32_t arg0) {
    std::lock_guard<std::mutex> lock(g_hudCtrlMutex);
    eclipse_ds::HudModeController& ctrl = eclipse_ds::globalHudModeController();
    eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    ctrl.setSecondaryDisplayActive(bridge.isSecondaryDisplayActive());
    const eclipse_ds::CompanionCommand cmd{
        static_cast<eclipse_ds::CommandType>(cmdType),
        arg0,
    };
    if (!ctrl.applyCommand(cmd, true)) {
        return 0;
    }
    bridge.setRequestedTopHudMode(ctrl.requestedMode());
    return 1;
}

uint32_t eclipse_ds_get_top_hud_hidden_mask(uint8_t phase) {
    const eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    const eclipse_ds::TopHudMode effective = eclipse_ds::resolveEffectiveTopHud(
        bridge.requestedTopHudMode(), bridge.isSecondaryDisplayActive());
    return eclipse_ds::computeTopHudHiddenMask(effective, static_cast<eclipse_ds::GamePhase>(phase));
}

void eclipse_ds_submit_disc_icon_timg(uint8_t iconId, const void* resTimg, uint32_t maxBytes) {
    if (!resTimg || iconId >= static_cast<uint8_t>(eclipse_ds::DiscIconId::Count)) {
        return;
    }
    eclipse_ds::RgbaImage decoded;
    if (eclipse_ds::decodeResTimg(resTimg, maxBytes, decoded)) {
        eclipse_ds::globalDiscAssets().setIcon(static_cast<eclipse_ds::DiscIconId>(iconId), decoded);
    }
}

int eclipse_ds_has_disc_icon(uint8_t iconId) {
    if (iconId >= static_cast<uint8_t>(eclipse_ds::DiscIconId::Count)) {
        return 0;
    }
    return eclipse_ds::globalDiscAssets().hasIcon(static_cast<eclipse_ds::DiscIconId>(iconId)) ? 1 : 0;
}

int eclipse_ds_has_disc_font(void) {
    return eclipse_ds::globalDiscAssets().hasFontAtlas() ? 1 : 0;
}

void eclipse_ds_submit_disc_font_rgba(uint32_t atlasW,
                                      uint32_t atlasH,
                                      const uint8_t* rgba,
                                      float cellW,
                                      float cellH,
                                      float ascent,
                                      float lineHeight,
                                      const float* glyphRects6x95) {
    if (!rgba || !glyphRects6x95 || atlasW == 0 || atlasH == 0) {
        return;
    }
    eclipse_ds::DiscFontAtlas font;
    font.atlas.width = atlasW;
    font.atlas.height = atlasH;
    const size_t bytes = static_cast<size_t>(atlasW) * atlasH * 4u;
    font.atlas.rgba.assign(rgba, rgba + bytes);
    font.cellWidth = cellW;
    font.cellHeight = cellH;
    font.ascent = ascent;
    font.lineHeight = lineHeight;
    for (size_t i = 0; i < font.glyphs.size(); ++i) {
        const float* g = glyphRects6x95 + i * 6u;
        font.glyphs[i].u0 = g[0];
        font.glyphs[i].v0 = g[1];
        font.glyphs[i].u1 = g[2];
        font.glyphs[i].v1 = g[3];
        font.glyphs[i].leftBearing = g[4];
        font.glyphs[i].advance = g[5];
        font.glyphs[i].valid = (g[2] > g[0] && g[3] > g[1]);
    }
    eclipse_ds::globalDiscAssets().setFontAtlas(font);
}

int eclipse_ds_decode_gc_texture_raw(const uint8_t* src,
                                     uint32_t srcBytes,
                                     uint32_t fmt,
                                     uint32_t width,
                                     uint32_t height,
                                     uint8_t* outRgba) {
    return eclipse_ds::decodeGcTexture(src, srcBytes, fmt, width, height, nullptr, 0, 0, outRgba) ? 1 : 0;
}

int eclipse_ds_is_experimental_exact_states_enabled(void) {
    return eclipse_ds::globalBridge().isExperimentalExactStatesEnabled() ? 1 : 0;
}

void eclipse_ds_set_experimental_exact_states_enabled(int enabled) {
    const bool on = (enabled != 0);
    eclipse_ds::globalBridge().setExperimentalExactStates(on);
    std::lock_guard<std::mutex> lock(g_hudCtrlMutex);
    eclipse_ds::globalHudModeController().setExperimentalExactStates(on, true);
}

int eclipse_ds_serialize_eclipse_extras_raw(uint8_t activeCharacter,
                                            const uint8_t* extFlags90,
                                            uint8_t* outBuf,
                                            uint32_t outCap,
                                            uint32_t* outLen) {
    if (!extFlags90 || !outBuf || !outLen) {
        return 0;
    }
    eclipse_ds::EclipsePortableExtras extras{};
    extras.activeCharacter = activeCharacter;
    std::memcpy(extras.extendedFlags.data(), extFlags90, eclipse_ds::kEclipseExtendedFlagsBytes);
    const std::vector<uint8_t> encoded = eclipse_ds::serializeEclipsePortableExtras(extras);
    if (encoded.size() > outCap) {
        return 0;
    }
    std::memcpy(outBuf, encoded.data(), encoded.size());
    *outLen = static_cast<uint32_t>(encoded.size());
    return 1;
}

int eclipse_ds_deserialize_eclipse_extras_raw(const uint8_t* data,
                                              uint32_t len,
                                              uint8_t* outActiveCharacter,
                                              uint8_t* outExtFlags90) {
    if (!data || !outActiveCharacter || !outExtFlags90) {
        return 0;
    }
    eclipse_ds::EclipsePortableExtras extras{};
    if (!eclipse_ds::deserializeEclipsePortableExtras(data, len, extras)) {
        return 0;
    }
    *outActiveCharacter = extras.activeCharacter;
    std::memcpy(outExtFlags90, extras.extendedFlags.data(), eclipse_ds::kEclipseExtendedFlagsBytes);
    return 1;
}

uint8_t eclipse_ds_resolve_reset_area_root_stage(uint8_t currentStageId, uint8_t prevStageId) {
    return eclipse_ds::resolveResetAreaRootStage(currentStageId, prevStageId);
}

int eclipse_ds_stage_supports_episode_select(uint8_t stageId) {
    return eclipse_ds::stageSupportsEpisodeSelect(stageId) ? 1 : 0;
}

void eclipse_ds_submit_slot_info_raw(const struct EclipseDsSlotInfoRaw* raw) {
    if (!raw || raw->slotIndex < 0 || raw->slotIndex >= eclipse_ds::kQuickDeckSaveSlots) {
        return;
    }
    if (!raw->occupied) {
        eclipse_ds::globalQuickDeckSlots().clearSlot(raw->slotIndex);
        return;
    }
    eclipse_ds::QuickDeckSlotInfo info{};
    info.occupied = true;
    info.slotIndex = raw->slotIndex;
    info.stageId = raw->stageId;
    info.episodeId = raw->episodeId;
    info.activeCharacter = raw->activeCharacter;
    info.shines = raw->shines;
    info.blueCoins = raw->blueCoins;
    info.createdEpoch = raw->createdEpoch;
    info.hasExact = (raw->hasExact != 0);
    if (raw->stageName) {
        info.stageName = raw->stageName;
    }
    if (raw->timestampText) {
        info.timestampText = raw->timestampText;
    }
    if (raw->thumbRgba && raw->thumbW > 0 && raw->thumbH > 0) {
        const size_t bytes = static_cast<size_t>(raw->thumbW) * static_cast<size_t>(raw->thumbH) * 4u;
        info.thumbnail.width = raw->thumbW;
        info.thumbnail.height = raw->thumbH;
        info.thumbnail.rgba.assign(raw->thumbRgba, raw->thumbRgba + bytes);
    }
    eclipse_ds::globalQuickDeckSlots().setSlot(raw->slotIndex, info);
}

void eclipse_ds_set_map_directories(const char* customMapsDir, const char* cacheRootDir) {
    eclipse_ds::globalStageMapStore().setDirectories(
        customMapsDir ? std::string(customMapsDir) : std::string(),
        cacheRootDir ? std::string(cacheRootDir) : std::string());
}

int eclipse_ds_has_stage_map(const char* discHash, const char* stageKey) {
    if (!stageKey || !stageKey[0]) {
        return 0;
    }
    return eclipse_ds::globalStageMapStore().hasStage(
        discHash ? std::string(discHash) : std::string(),
        std::string(stageKey)) ? 1 : 0;
}

int eclipse_ds_build_stage_key(uint8_t stageId,
                               const char* sceneName,
                               uint64_t collisionHash,
                               char* outKey,
                               uint32_t outCap) {
    if (!outKey || outCap == 0) {
        return 0;
    }
    const std::string key = eclipse_ds::buildStageKey(stageId, sceneName, collisionHash);
    const size_t copyLen = std::min<size_t>(key.size(), static_cast<size_t>(outCap - 1u));
    if (copyLen > 0) {
        std::memcpy(outKey, key.data(), copyLen);
    }
    outKey[copyLen] = '\0';
    return static_cast<int>(copyLen);
}

int eclipse_ds_submit_stage_collision(const char* discHash,
                                      const char* stageKey,
                                      const struct EclipseDsMapTriangleRaw* tris,
                                      uint32_t triCount,
                                      uint32_t resolution) {
    return eclipse_ds_submit_stage_collision_ex(discHash, stageKey, 0xFFu, tris, triCount, resolution);
}

int eclipse_ds_submit_stage_collision_ex(const char* discHash,
                                         const char* stageKey,
                                         uint8_t episodeId,
                                         const struct EclipseDsMapTriangleRaw* tris,
                                         uint32_t triCount,
                                         uint32_t resolution) {
    if (!stageKey || !stageKey[0]) {
        return ECLIPSE_DS_MAP_SOURCE_FAILED;
    }
    std::string customDir;
    std::string cacheDir;
    resolveEffectiveMapDirectories(customDir, cacheDir);

    std::vector<eclipse_ds::MapTriangle> converted;
    if (tris && triCount > 0) {
        converted.resize(triCount);
        for (uint32_t i = 0; i < triCount; ++i) {
            for (int k = 0; k < 3; ++k) {
                converted[i].v0[k] = tris[i].v0[k];
                converted[i].v1[k] = tris[i].v1[k];
                converted[i].v2[k] = tris[i].v2[k];
            }
            converted[i].surfaceType = tris[i].surfaceType;
            converted[i].isGoop = tris[i].isGoop != 0;
        }
    }

    eclipse_ds::BakedStageMap baked{};
    const uint32_t res = (resolution >= 16 && resolution <= 2048)
        ? resolution
        : eclipse_ds::kDefaultMapResolution;
    if (!eclipse_ds::loadOrBakeStageMap(customDir,
                                        cacheDir,
                                        discHash ? std::string(discHash) : std::string(),
                                        std::string(stageKey),
                                        converted.empty() ? nullptr : converted.data(),
                                        converted.size(),
                                        res,
                                        baked,
                                        episodeId)) {
        return ECLIPSE_DS_MAP_SOURCE_FAILED;
    }
    eclipse_ds::globalStageMapStore().setActiveMap(baked);
    if (baked.fromCustomOverride) {
        return ECLIPSE_DS_MAP_SOURCE_CUSTOM;
    }
    if (baked.fromCache) {
        return ECLIPSE_DS_MAP_SOURCE_CACHE;
    }
    return ECLIPSE_DS_MAP_SOURCE_BAKED;
}

void eclipse_ds_clear_stage_map(void) {
    eclipse_ds::globalStageMapStore().clear();
}

}  // extern "C"
