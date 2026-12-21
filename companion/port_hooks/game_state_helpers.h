#ifndef ECLIPSE_DS_PORT_HOOKS_GAME_STATE_HELPERS_H
#define ECLIPSE_DS_PORT_HOOKS_GAME_STATE_HELPERS_H

#include "eclipse_ds/bridge_c.h"

#include <stdint.h>

/* Verified TApplication / TMarDirector enum values (sms-port Application.hpp & MarDirector.hpp). */
enum {
    ECLIPSE_DS_APP_STATE_WAIT = 0,
    ECLIPSE_DS_APP_STATE_DEFAULT = 1,
    ECLIPSE_DS_APP_STATE_BOOT = 2,
    ECLIPSE_DS_APP_STATE_NLOGO = 3,
    ECLIPSE_DS_APP_STATE_DONE = 4,
    ECLIPSE_DS_APP_STATE_GAMEPLAY = 5,
    ECLIPSE_DS_APP_STATE_MOVIE = 6,
    ECLIPSE_DS_APP_STATE_QUIT = 7,
    ECLIPSE_DS_APP_STATE_TITLE = 8,  /* TSelectDir — Episode Select */
    ECLIPSE_DS_APP_STATE_MENU = 9,   /* TMenuDirector — File Select */
    ECLIPSE_DS_APP_STATE_MOD_SETTINGS = 10 /* BetterSunshineEngine Settings menu (boot/title) */
};

enum {
    ECLIPSE_DS_STAGE_TITLE = 15      /* Delfino Plaza interactive Title Screen stage */
};

enum {
    ECLIPSE_DS_DIR_STATE_LOAD0 = 0,
    ECLIPSE_DS_DIR_STATE_LOAD1 = 1,
    ECLIPSE_DS_DIR_STATE_ACTIVE = 4,
    ECLIPSE_DS_DIR_STATE_PAUSE = 5
};

/*
 * Maps raw Sunshine/Eclipse TApplication + TMarDirector state into CompanionSnapshot GamePhase.
 *
 * Important Sunshine/Eclipse quirk (Application.cpp:545-580):
 *  - APP_STATE_TITLE (8) instantiates TSelectDir (Episode Select), NOT the Title Screen.
 *  - The Title Screen runs under APP_STATE_GAMEPLAY (5) on STAGE_TITLE (15).
 */
static inline uint8_t eclipse_ds_classify_game_phase(uint8_t appState,
                                                     uint8_t stageId,
                                                     int hasMarDirector,
                                                     int marDirectorState,
                                                     int isDemoMode) {
    switch (appState) {
    case ECLIPSE_DS_APP_STATE_WAIT:
    case ECLIPSE_DS_APP_STATE_BOOT:
    case ECLIPSE_DS_APP_STATE_NLOGO:
        return ECLIPSE_DS_PHASE_BOOT;
    case ECLIPSE_DS_APP_STATE_TITLE:
        return ECLIPSE_DS_PHASE_EPISODE_SELECT;
    case ECLIPSE_DS_APP_STATE_MENU:
        return ECLIPSE_DS_PHASE_FILE_SELECT;
    case ECLIPSE_DS_APP_STATE_MOD_SETTINGS:
        return ECLIPSE_DS_PHASE_TITLE;
    case ECLIPSE_DS_APP_STATE_MOVIE:
        return ECLIPSE_DS_PHASE_CUTSCENE;
    case ECLIPSE_DS_APP_STATE_GAMEPLAY:
        if (stageId == ECLIPSE_DS_STAGE_TITLE) {
            return ECLIPSE_DS_PHASE_TITLE;
        }
        if (!hasMarDirector ||
            marDirectorState == ECLIPSE_DS_DIR_STATE_LOAD0 ||
            marDirectorState == ECLIPSE_DS_DIR_STATE_LOAD1) {
            return ECLIPSE_DS_PHASE_LOADING;
        }
        if (marDirectorState == ECLIPSE_DS_DIR_STATE_PAUSE) {
            return ECLIPSE_DS_PHASE_PAUSE;
        }
        if (isDemoMode) {
            return ECLIPSE_DS_PHASE_CUTSCENE;
        }
        return ECLIPSE_DS_PHASE_IN_STAGE;
    default:
        return ECLIPSE_DS_PHASE_LOADING;
    }
}

static inline const char* eclipse_ds_phase_name(uint8_t phase) {
    switch (phase) {
    case ECLIPSE_DS_PHASE_BOOT:
        return "Boot";
    case ECLIPSE_DS_PHASE_TITLE:
        return "Title";
    case ECLIPSE_DS_PHASE_FILE_SELECT:
        return "FileSelect";
    case ECLIPSE_DS_PHASE_EPISODE_SELECT:
        return "EpisodeSelect";
    case ECLIPSE_DS_PHASE_IN_STAGE:
        return "InStage";
    case ECLIPSE_DS_PHASE_PAUSE:
        return "Pause";
    case ECLIPSE_DS_PHASE_CUTSCENE:
        return "Cutscene";
    case ECLIPSE_DS_PHASE_LOADING:
        return "Loading";
    default:
        return "Unknown";
    }
}

#ifdef TARGET_PC
#include <System/FlagManager.hpp>

/* Shared Eclipse 240-Shine flag lookup (vanilla 0..119 at 0x10000+, Eclipse 120..239 at 0x60040+). */
static inline bool eclipse_ds_get_shine_collected(const TFlagManager* flags, uint16_t shineId) {
    if (!flags || shineId >= 240) {
        return false;
    }
    if (shineId < 120) {
        return flags->getFlag(0x10000u + shineId) != 0;
    }
    return flags->getFlag(0x60040u + (shineId - 120u)) != 0;
}

/* Shared progression unlock bitmask matching Eclipse v1.1.0 live save flags. */
static inline uint8_t eclipse_ds_compute_unlocked_char_mask(const TFlagManager* flags,
                                                            uint16_t* outTotalShines) {
    uint8_t mask = 1u;  /* Mario always unlocked */
    uint16_t totalShines = 0;
    if (flags) {
        for (uint16_t id = 0; id < 240; ++id) {
            if (eclipse_ds_get_shine_collected(flags, id)) {
                ++totalShines;
            }
        }
        if (flags->getBool(0x10077u)) {
            mask |= (1u << 1);  /* Luigi */
        }
        if (flags->getBool(0x10018u) && flags->getBool(0x10041u) &&
            flags->getBool(0x10036u) && eclipse_ds_get_shine_collected(flags, 135)) {
            mask |= (1u << 2);  /* Il Piantissimo */
        }
        if (totalShines >= 240) {
            mask |= (1u << 3);  /* Shadow Mario */
        }
    }
    if (outTotalShines) {
        *outTotalShines = totalShines;
    }
    return mask;
}
#endif  /* TARGET_PC */

#endif  /* ECLIPSE_DS_PORT_HOOKS_GAME_STATE_HELPERS_H */
