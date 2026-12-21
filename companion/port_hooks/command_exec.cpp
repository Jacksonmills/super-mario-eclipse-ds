// Game-thread command validator and executor for Ticket 06 Quick Deck actions.
// Core policy compiles cleanly in both C++17 host tests and gnu++03 sms_game.
#include "command_exec.h"
#include "eclipse_ds/bridge_c.h"

#include <stdio.h>
#include <string.h>

extern "C" int eclipse_ds_exec_command_with_callbacks(uint8_t cmdType,
                                                      int32_t arg0,
                                                      const struct EclipseDsLiveGameState* live,
                                                      const struct EclipseDsCommandCallbacks* cb) {
    if (!live || !cb) {
        return 0;
    }

    switch (cmdType) {
    case ECLIPSE_DS_CMD_SET_TOP_HUD_MODE:
        if (arg0 != 0 && arg0 != 1) {
            return 0;
        }
        return cb->applyTopHudMode ? cb->applyTopHudMode(cb->userData, arg0) : 0;

    case ECLIPSE_DS_CMD_RESET_AREA: {
        if (!live->inStageReady || !cb->transitionStage) {
            return 0;
        }
        if (eclipse_ds_stage_supports_episode_select(live->stageId)) {
            const uint8_t rootArea = eclipse_ds_resolve_reset_area_root_stage(
                live->stageId, live->prevStageId);
            if (cb->setFlagBool) {
                // Eclipse's Reset Area flag: tells BSE moveStage_override to open Episode Select.
                cb->setFlagBool(cb->userData, 0x50010u, 1);
            }
            return cb->transitionStage(cb->userData, rootArea, 0xFFu);
        }
        // Hub / non-episode-select areas perform a clean area reload.
        return cb->transitionStage(cb->userData, live->stageId, live->episodeId);
    }

    case ECLIPSE_DS_CMD_RETURN_TO_HUB:
        if (!live->inStageReady || !cb->transitionStage) {
            return 0;
        }
        // Delfino Plaza (AREA_DOLPIC = 1, episode = 0xFF -> decideNextScenario(1)).
        return cb->transitionStage(cb->userData, 1u, 0xFFu);

    case ECLIPSE_DS_CMD_SWAP_CHARACTER: {
        if (arg0 < 0 || arg0 > 3) {
            return 0;
        }
        const uint8_t bit = (uint8_t)(1u << (unsigned)arg0);
        // Strictly validate against LIVE save unlock flags (never trust UI state).
        if ((live->unlockedCharMask & bit) == 0u) {
            return 0;
        }
        if (cb->setActiveCharacter) {
            cb->setActiveCharacter(cb->userData, (uint8_t)arg0);
        }
        // Eclipse mounts the active character's .szs at stage load, so trigger a clean stage reload.
        if (live->inStageReady && cb->transitionStage) {
            return cb->transitionStage(cb->userData, live->stageId, live->episodeId);
        }
        return 1;
    }

    case ECLIPSE_DS_CMD_SAVE_PORTABLE_STATE: {
        if (!live->inStageReady || arg0 < 0 || arg0 >= ECLIPSE_DS_QUICK_DECK_SLOTS) {
            return 0;
        }
        if (!cb->savePortableSlot) {
            return 0;
        }
        uint8_t extFlags[ECLIPSE_DS_EXTENDED_FLAGS_BYTES];
        memset(extFlags, 0, sizeof(extFlags));
        if (cb->readExtendedFlags90) {
            cb->readExtendedFlags90(cb->userData, extFlags);
        }
        uint8_t extrasBuf[256];
        uint32_t extrasLen = 0;
        if (!eclipse_ds_serialize_eclipse_extras_raw(
                live->activeCharacter, extFlags, extrasBuf, (uint32_t)sizeof(extrasBuf), &extrasLen)) {
            return 0;
        }
        return cb->savePortableSlot(cb->userData, arg0, extrasBuf, extrasLen);
    }

    case ECLIPSE_DS_CMD_LOAD_PORTABLE_STATE: {
        if (!live->inStageReady || arg0 < 0 || arg0 >= ECLIPSE_DS_QUICK_DECK_SLOTS) {
            return 0;
        }
        if (!cb->loadPortableSlot) {
            return 0;
        }
        uint8_t extrasBuf[256];
        uint32_t extrasLen = 0;
        if (!cb->loadPortableSlot(cb->userData, arg0, extrasBuf, (uint32_t)sizeof(extrasBuf), &extrasLen)) {
            return 0;
        }
        if (extrasLen > 0) {
            uint8_t savedChar = 0;
            uint8_t extFlags[ECLIPSE_DS_EXTENDED_FLAGS_BYTES];
            if (eclipse_ds_deserialize_eclipse_extras_raw(extrasBuf, extrasLen, &savedChar, extFlags)) {
                if (cb->writeExtendedFlags90) {
                    cb->writeExtendedFlags90(cb->userData, extFlags);
                }
                if (cb->setActiveCharacter) {
                    cb->setActiveCharacter(cb->userData, savedChar);
                }
            }
        }
        return 1;
    }

    case ECLIPSE_DS_CMD_SAVE_EXACT_STATE:
        // Strictly reject Exact save states unless opt-in experimental mode is enabled.
        if (!live->experimentalExactStates) {
            return 0;
        }
        if (!live->inStageReady || arg0 < 0 || arg0 >= ECLIPSE_DS_QUICK_DECK_SLOTS) {
            return 0;
        }
        return cb->saveExactSlot ? cb->saveExactSlot(cb->userData, arg0) : 0;

    case ECLIPSE_DS_CMD_LOAD_EXACT_STATE:
        // Strictly reject Exact load states unless opt-in experimental mode is enabled.
        if (!live->experimentalExactStates) {
            return 0;
        }
        if (!live->inStageReady || arg0 < 0 || arg0 >= ECLIPSE_DS_QUICK_DECK_SLOTS) {
            return 0;
        }
        return cb->loadExactSlot ? cb->loadExactSlot(cb->userData, arg0) : 0;

    case ECLIPSE_DS_CMD_OPEN_PORT_SETTINGS:
        if (cb->openPortSettings) {
            cb->openPortSettings(cb->userData);
            return 1;
        }
        return 0;

    default:
        return 0;
    }
}

#ifdef TARGET_PC

#include "port_savestate.h"
#include <Player/Mario.hpp>
#include <System/Application.hpp>
#include <System/FlagManager.hpp>
#include <System/MarDirector.hpp>

#include <stdlib.h>

extern "C" uint8_t eclipse_ds_get_active_character(void) __attribute__((weak));
extern "C" void eclipse_ds_set_active_character(uint8_t id) __attribute__((weak));
extern "C" void eclipse_ds_open_port_settings_platform(void) __attribute__((weak));

// Provided by patches/sms-port/04-quick-deck-actions.patch in Application.cpp & savestate.cpp.
extern void PauseMenuCloseForStateLoad();
extern void eclipse_ds_collect_portable_state(TApplication* app, PortSaveStatePortable* out);
extern void eclipse_ds_begin_portable_warp(TApplication* app,
                                           const PortSaveStatePortable* portable,
                                           int paused);
extern void eclipse_ds_begin_exact_load_path(TApplication* app, const char* path, int paused);

extern "C" int port_savestate_save_quick_slot(int slot,
                                              const PortSaveStatePortable* portable,
                                              const uint8_t* extras,
                                              uint32_t extrasLen,
                                              int includeExact) __attribute__((weak));
extern "C" int port_savestate_load_quick_slot_portable(int slot,
                                                       PortSaveStatePortable* outPortable,
                                                       uint8_t* outExtras,
                                                       uint32_t outCap,
                                                       uint32_t* outLen) __attribute__((weak));
extern "C" int port_savestate_quick_slot_path(int slot, char* outPath, int outPathLen) __attribute__((weak));
extern "C" int port_savestate_quick_slot_info(int slot,
                                              PortSaveStateInfo* outInfo,
                                              uint8_t* outActiveChar,
                                              uint8_t** outThumbRgba,
                                              uint32_t* outThumbW,
                                              uint32_t* outThumbH) __attribute__((weak));
extern "C" int port_savestate_is_writing(void) __attribute__((weak));

namespace {

static bool sPendingTransition = false;
static uint8_t sPendingArea = 0;
static uint8_t sPendingEpisode = 0;
static uint16_t sPendingFrames = 0;
static bool sNeedSlotRefresh = true;
static bool sWasWriting = false;

static bool getLiveShineCollected(const TFlagManager* flags, uint16_t shineId) {
    if (!flags || shineId >= 240) {
        return false;
    }
    if (shineId < 120) {
        return flags->getFlag(0x10000u + shineId) != 0;
    }
    return flags->getFlag(0x60040u + (shineId - 120u)) != 0;
}

static uint8_t computeLiveUnlockedCharMask() {
    uint8_t mask = 1u;  // Mario always unlocked
    TFlagManager* flags = TFlagManager::getInstance();
    if (!flags) {
        return mask;
    }
    if (flags->getBool(0x10077u)) {
        mask |= (1u << 1);  // Luigi
    }
    if (flags->getBool(0x10018u) && flags->getBool(0x10041u) &&
        flags->getBool(0x10036u) && getLiveShineCollected(flags, 135)) {
        mask |= (1u << 2);  // Il Piantissimo
    }
    uint16_t totalShines = 0;
    for (uint16_t id = 0; id < 240; ++id) {
        if (getLiveShineCollected(flags, id)) {
            ++totalShines;
        }
    }
    if (totalShines >= 240) {
        mask |= (1u << 3);  // Shadow Mario
    }
    return mask;
}

static void refreshQuickDeckSlotsFromDisk() {
    if (!port_savestate_quick_slot_info) {
        return;
    }
    for (int slot = 0; slot < ECLIPSE_DS_QUICK_DECK_SLOTS; ++slot) {
        PortSaveStateInfo info;
        memset(&info, 0, sizeof(info));
        uint8_t activeChar = 0;
        uint8_t* thumbRgba = 0;
        uint32_t thumbW = 0;
        uint32_t thumbH = 0;
        if (port_savestate_quick_slot_info(slot, &info, &activeChar, &thumbRgba, &thumbW, &thumbH)) {
            eclipse_ds_submit_slot_info_raw(
                slot,
                1,
                info.area >= 0 ? (uint8_t)info.area : 0u,
                0u,
                activeChar,
                (uint16_t)(info.shines > 0 ? info.shines : 0),
                (uint16_t)(info.blueCoins > 0 ? info.blueCoins : 0),
                info.created,
                info.exact,
                info.stageName,
                info.when,
                thumbW,
                thumbH,
                thumbRgba);
            if (thumbRgba) {
                free(thumbRgba);
            }
        } else {
            eclipse_ds_submit_slot_info_raw(slot, 0, 0, 0, 0, 0, 0, 0, 0, "", "", 0, 0, 0);
        }
    }
}

struct RealGameCtx {
    TApplication* app;
    TMarDirector* dir;
    bool paused;
};

static int realApplyTopHudMode(void* ud, int32_t mode) {
    (void)ud;
    if (eclipse_ds_apply_hud_command_raw(ECLIPSE_DS_CMD_SET_TOP_HUD_MODE, mode)) {
        fprintf(stderr, "[eclipse-ds] top HUD mode -> %s (effective=%s)\n",
                mode == 0 ? "CleanTop" : "ClassicTop",
                eclipse_ds_get_effective_top_hud() == 0 ? "CleanTop" : "ClassicTop");
        return 1;
    }
    return 0;
}

static void realSetFlagBool(void* ud, uint32_t flagId, int value) {
    (void)ud;
    if (TFlagManager* flags = TFlagManager::getInstance()) {
        flags->setBool(value != 0, flagId);
    }
}

static int realTransitionStage(void* ud, uint8_t areaId, uint8_t episodeId) {
    RealGameCtx* ctx = (RealGameCtx*)ud;
    if (!ctx || !ctx->dir) {
        return 0;
    }
    if (ctx->paused) {
        sPendingTransition = true;
        sPendingArea = areaId;
        sPendingEpisode = episodeId;
        sPendingFrames = 0;
        PauseMenuCloseForStateLoad();
        return 1;
    }
    if (episodeId == 0xFFu) {
        ctx->dir->setNextStage((u16)areaId, 0);
    } else {
        if (TFlagManager* flags = TFlagManager::getInstance()) {
            flags->setFlag(0x40003u, episodeId);
        }
        ctx->dir->setNextStage((u16)((((u16)areaId + 1u) << 8) | (u16)episodeId), 0);
    }
    return 1;
}

static void realSetActiveCharacter(void* ud, uint8_t charId) {
    (void)ud;
    if (eclipse_ds_set_active_character) {
        eclipse_ds_set_active_character(charId);
    }
}

static void realReadExtendedFlags90(void* ud, uint8_t* outFlags90) {
    (void)ud;
    if (!outFlags90) return;
    if (TFlagManager* flags = TFlagManager::getInstance()) {
        // Verified via sms_offsets.h: TFlagManager + 0x1F4 == mStageInts[64] on both 32-bit & 64-bit.
        memcpy(outFlags90, ((const u8*)flags) + 0x1F4, ECLIPSE_DS_EXTENDED_FLAGS_BYTES);
    } else {
        memset(outFlags90, 0, ECLIPSE_DS_EXTENDED_FLAGS_BYTES);
    }
}

static void realWriteExtendedFlags90(void* ud, const uint8_t* flags90) {
    (void)ud;
    if (!flags90) return;
    if (TFlagManager* flags = TFlagManager::getInstance()) {
        memcpy(((u8*)flags) + 0x1F4, flags90, ECLIPSE_DS_EXTENDED_FLAGS_BYTES);
    }
}

static int realSavePortableSlot(void* ud, int slot, const uint8_t* extras, uint32_t extrasLen) {
    RealGameCtx* ctx = (RealGameCtx*)ud;
    if (!ctx || !ctx->app || !port_savestate_save_quick_slot) {
        return 0;
    }
    PortSaveStatePortable state;
    eclipse_ds_collect_portable_state(ctx->app, &state);
    if (!port_savestate_save_quick_slot(slot, &state, extras, extrasLen, 0)) {
        return 0;
    }
    sNeedSlotRefresh = true;
    return 1;
}

static int realLoadPortableSlot(void* ud,
                                int slot,
                                uint8_t* outExtras,
                                uint32_t outCap,
                                uint32_t* outLen) {
    RealGameCtx* ctx = (RealGameCtx*)ud;
    if (!ctx || !ctx->app || !port_savestate_load_quick_slot_portable) {
        return 0;
    }
    PortSaveStatePortable state;
    memset(&state, 0, sizeof(state));
    if (!port_savestate_load_quick_slot_portable(slot, &state, outExtras, outCap, outLen)) {
        port_savestate_notify("Portable slot is empty or invalid");
        return 0;
    }
    // Apply Eclipse extended flags + character BEFORE triggering warp so stage loads with saved state.
    if (outLen && *outLen > 0) {
        uint8_t savedChar = 0;
        uint8_t extFlags[ECLIPSE_DS_EXTENDED_FLAGS_BYTES];
        if (eclipse_ds_deserialize_eclipse_extras_raw(outExtras, *outLen, &savedChar, extFlags)) {
            realWriteExtendedFlags90(ud, extFlags);
            realSetActiveCharacter(ud, savedChar);
        }
    }
    eclipse_ds_begin_portable_warp(ctx->app, &state, ctx->paused ? 1 : 0);
    return 1;
}

static int realSaveExactSlot(void* ud, int slot) {
    RealGameCtx* ctx = (RealGameCtx*)ud;
    if (!ctx || !ctx->app || !port_savestate_save_quick_slot) {
        return 0;
    }
    uint8_t extFlags[ECLIPSE_DS_EXTENDED_FLAGS_BYTES];
    realReadExtendedFlags90(ud, extFlags);
    uint8_t extrasBuf[256];
    uint32_t extrasLen = 0;
    const uint8_t curChar = eclipse_ds_get_active_character ? eclipse_ds_get_active_character() : 0u;
    eclipse_ds_serialize_eclipse_extras_raw(curChar, extFlags, extrasBuf, (uint32_t)sizeof(extrasBuf), &extrasLen);

    PortSaveStatePortable state;
    eclipse_ds_collect_portable_state(ctx->app, &state);
    if (!port_savestate_save_quick_slot(slot, &state, extrasBuf, extrasLen, 1)) {
        return 0;
    }
    sNeedSlotRefresh = true;
    return 1;
}

static int realLoadExactSlot(void* ud, int slot) {
    RealGameCtx* ctx = (RealGameCtx*)ud;
    if (!ctx || !ctx->app || !port_savestate_quick_slot_path) {
        return 0;
    }
    char path[PORT_SAVESTATE_PATH_LEN];
    if (!port_savestate_quick_slot_path(slot, path, (int)sizeof(path))) {
        port_savestate_notify("Exact slot is empty");
        return 0;
    }
    eclipse_ds_begin_exact_load_path(ctx->app, path, ctx->paused ? 1 : 0);
    return 1;
}

static void realOpenPortSettings(void* ud) {
    (void)ud;
    fprintf(stderr, "[eclipse-ds] opening Port Settings\n");
    if (eclipse_ds_open_port_settings_platform) {
        eclipse_ds_open_port_settings_platform();
    } else {
        port_savestate_notify("Port Settings");
    }
}

}  // namespace

void eclipse_ds_command_exec_tick(TApplication* app) {
    const bool writing = port_savestate_is_writing ? (port_savestate_is_writing() != 0) : false;
    if (sWasWriting && !writing) {
        sNeedSlotRefresh = true;
    }
    sWasWriting = writing;

    if (sNeedSlotRefresh && !writing) {
        sNeedSlotRefresh = false;
        refreshQuickDeckSlotsFromDisk();
    }

    if (sPendingTransition && app) {
        TMarDirector* dir = (app->mAppState == TApplication::APP_STATE_GAMEPLAY) ? gpMarDirector : 0;
        const bool playing = dir && dir->mState == TMarDirector::STATE_UNK4 &&
                             !dir->checkUnk4CFlag(TMarDirector::DIRECTOR_FLAG_STAGE_TRANSITION_PENDING);
        if (playing) {
            sPendingTransition = false;
            RealGameCtx ctx;
            ctx.app = app;
            ctx.dir = dir;
            ctx.paused = false;
            realTransitionStage(&ctx, sPendingArea, sPendingEpisode);
        } else if (++sPendingFrames > 180) {
            sPendingTransition = false;
        }
    }
}

int eclipse_ds_exec_game_command(TApplication* app, uint8_t cmdType, int32_t arg0) {
    TMarDirector* dir = (app && app->mAppState == TApplication::APP_STATE_GAMEPLAY) ? gpMarDirector : 0;
    const bool playing = dir && gpMarioOriginal && dir->mState == TMarDirector::STATE_UNK4 &&
                         !dir->checkUnk4CFlag(TMarDirector::DIRECTOR_FLAG_STAGE_TRANSITION_PENDING);
    const bool paused = dir && dir->mState == TMarDirector::STATE_PAUSE_MENU;

    EclipseDsLiveGameState live;
    memset(&live, 0, sizeof(live));
    live.inStageReady = (playing || paused) ? 1 : 0;
    if (app) {
        live.stageId = app->mCurrArea.getStage();
        live.prevStageId = app->mPrevArea.getStage();
        live.episodeId = app->mCurrArea.getScenario();
    }
    live.activeCharacter = eclipse_ds_get_active_character ? eclipse_ds_get_active_character() : 0u;
    live.unlockedCharMask = computeLiveUnlockedCharMask();
    live.experimentalExactStates = eclipse_ds_is_experimental_exact_states_enabled();

    RealGameCtx ctx;
    ctx.app = app;
    ctx.dir = dir;
    ctx.paused = paused;

    EclipseDsCommandCallbacks cb;
    cb.userData = &ctx;
    cb.applyTopHudMode = realApplyTopHudMode;
    cb.setFlagBool = realSetFlagBool;
    cb.transitionStage = realTransitionStage;
    cb.setActiveCharacter = realSetActiveCharacter;
    cb.savePortableSlot = realSavePortableSlot;
    cb.loadPortableSlot = realLoadPortableSlot;
    cb.saveExactSlot = realSaveExactSlot;
    cb.loadExactSlot = realLoadExactSlot;
    cb.readExtendedFlags90 = realReadExtendedFlags90;
    cb.writeExtendedFlags90 = realWriteExtendedFlags90;
    cb.openPortSettings = realOpenPortSettings;

    const int ok = eclipse_ds_exec_command_with_callbacks(cmdType, arg0, &live, &cb);
    if (!ok) {
        fprintf(stderr, "[eclipse-ds] rejected command type=%u arg=%d (ready=%d unlocked=0x%02x expExact=%d)\n",
                (unsigned)cmdType, (int)arg0, live.inStageReady,
                (unsigned)live.unlockedCharMask, live.experimentalExactStates);
    } else if (cmdType != ECLIPSE_DS_CMD_SET_TOP_HUD_MODE) {
        fprintf(stderr, "[eclipse-ds] executed command type=%u arg=%d (stage=%u ep=%u)\n",
                (unsigned)cmdType, (int)arg0, (unsigned)live.stageId, (unsigned)live.episodeId);
    }
    return ok;
}

#endif  // TARGET_PC
