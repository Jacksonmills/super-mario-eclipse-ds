#ifndef ECLIPSE_DS_COMMAND_EXEC_H
#define ECLIPSE_DS_COMMAND_EXEC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct EclipseDsLiveGameState {
    int inStageReady;
    uint8_t stageId;
    uint8_t prevStageId;
    uint8_t episodeId;
    uint8_t activeCharacter;
    uint8_t unlockedCharMask;
    int experimentalExactStates;
};

struct EclipseDsCommandCallbacks {
    void* userData;
    int (*applyTopHudMode)(void* userData, int32_t hudMode);
    void (*setFlagBool)(void* userData, uint32_t flagId, int value);
    int (*transitionStage)(void* userData, uint8_t areaId, uint8_t episodeId);
    void (*setActiveCharacter)(void* userData, uint8_t charId);
    int (*savePortableSlot)(void* userData, int slot, const uint8_t* extras, uint32_t extrasLen);
    int (*loadPortableSlot)(void* userData, int slot, uint8_t* outExtras, uint32_t outCap, uint32_t* outLen);
    int (*saveExactSlot)(void* userData, int slot);
    int (*loadExactSlot)(void* userData, int slot);
    void (*readExtendedFlags90)(void* userData, uint8_t* outFlags90);
    void (*writeExtendedFlags90)(void* userData, const uint8_t* flags90);
    void (*openPortSettings)(void* userData);
};

/* Game-thread command validator and dispatcher (host-testable without decomp headers).
 * Returns 1 if the command was accepted and executed, 0 if rejected or invalid. */
int eclipse_ds_exec_command_with_callbacks(uint8_t cmdType,
                                           int32_t arg0,
                                           const struct EclipseDsLiveGameState* live,
                                           const struct EclipseDsCommandCallbacks* cb);

#ifdef __cplusplus
}
#endif

#ifdef TARGET_PC
class TApplication;
void eclipse_ds_command_exec_tick(TApplication* app);
int eclipse_ds_exec_game_command(TApplication* app, uint8_t cmdType, int32_t arg0);
#endif

#endif  /* ECLIPSE_DS_COMMAND_EXEC_H */
