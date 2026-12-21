#ifndef ECLIPSE_DS_BRIDGE_C_H
#define ECLIPSE_DS_BRIDGE_C_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ECLIPSE_DS_MAX_PINS 96
#define ECLIPSE_DS_SAVE_SLOTS 3

/* Top HUD element bitmask matching eclipse_ds::kHudElem* */
enum {
    ECLIPSE_DS_HUD_COINS = 1u << 0,
    ECLIPSE_DS_HUD_SHINES = 1u << 1,
    ECLIPSE_DS_HUD_BLUE_COINS = 1u << 2,
    ECLIPSE_DS_HUD_HEALTH = 1u << 3,
    ECLIPSE_DS_HUD_WATER = 1u << 4,
    ECLIPSE_DS_HUD_LIVES = 1u << 5,
    ECLIPSE_DS_HUD_RED_COINS = 1u << 6,
    ECLIPSE_DS_HUD_GAMEPLAY_ALL = 0x7Fu
};

/* GamePhase values matching eclipse_ds::GamePhase */
enum {
    ECLIPSE_DS_PHASE_BOOT = 0,
    ECLIPSE_DS_PHASE_TITLE = 1,
    ECLIPSE_DS_PHASE_FILE_SELECT = 2,
    ECLIPSE_DS_PHASE_EPISODE_SELECT = 3,
    ECLIPSE_DS_PHASE_IN_STAGE = 4,
    ECLIPSE_DS_PHASE_PAUSE = 5,
    ECLIPSE_DS_PHASE_CUTSCENE = 6,
    ECLIPSE_DS_PHASE_LOADING = 7
};

/* CommandType values matching eclipse_ds::CommandType */
enum {
    ECLIPSE_DS_CMD_SET_TOP_HUD_MODE = 0,
    ECLIPSE_DS_CMD_RESET_AREA = 1,
    ECLIPSE_DS_CMD_RETURN_TO_HUB = 2,
    ECLIPSE_DS_CMD_SWAP_CHARACTER = 3,
    ECLIPSE_DS_CMD_SAVE_PORTABLE_STATE = 4,
    ECLIPSE_DS_CMD_LOAD_PORTABLE_STATE = 5,
    ECLIPSE_DS_CMD_SAVE_EXACT_STATE = 6,
    ECLIPSE_DS_CMD_LOAD_EXACT_STATE = 7,
    ECLIPSE_DS_CMD_OPEN_PORT_SETTINGS = 8
};

#define ECLIPSE_DS_EXTENDED_FLAGS_BYTES 0x90
#define ECLIPSE_DS_QUICK_DECK_SLOTS 3

/* DiscIconId values matching eclipse_ds::DiscIconId */
enum {
    ECLIPSE_DS_ICON_SHINE = 0,
    ECLIPSE_DS_ICON_BLUE_COIN = 1,
    ECLIPSE_DS_ICON_COIN = 2,
    ECLIPSE_DS_ICON_BRUSH_STROKE = 3,
    ECLIPSE_DS_ICON_CHAR_MARIO = 4,
    ECLIPSE_DS_ICON_CHAR_LUIGI = 5,
    ECLIPSE_DS_ICON_CHAR_PIANTISSIMO = 6,
    ECLIPSE_DS_ICON_CHAR_SHADOW_MARIO = 7,
    ECLIPSE_DS_ICON_CURSOR = 8,
    ECLIPSE_DS_ICON_CROSS_X = 9,
    ECLIPSE_DS_ICON_SLASH = 10,
    ECLIPSE_DS_ICON_DIGIT_0 = 11,
    ECLIPSE_DS_ICON_NOZZLE_SPRAY = 21,
    ECLIPSE_DS_ICON_NOZZLE_HOVER = 22,
    ECLIPSE_DS_ICON_NOZZLE_ROCKET = 23,
    ECLIPSE_DS_ICON_NOZZLE_TURBO = 24,
    ECLIPSE_DS_ICON_NOZZLE_YOSHI = 25,
    ECLIPSE_DS_ICON_ABILITY_BALLOON = 26,
    ECLIPSE_DS_ICON_ABILITY_BRUSH = 27,
    ECLIPSE_DS_ICON_RED_COIN = 28
};

struct EclipseDsPinRaw {
    float x;
    float y;
    float z;
    uint16_t flagId;
    uint8_t kind;
    uint8_t collected;
};

struct EclipseDsSaveSlotRaw {
    uint8_t present;
    uint16_t totalShines;
    uint16_t totalBlueCoins;
    uint8_t unlockedCharMask;
};

struct EclipseDsSnapshotRaw {
    uint8_t phase;
    float fadeAlpha;
    uint8_t stageId;
    uint8_t episodeId;
    uint8_t activeCharacter;
    uint8_t unlockedCharMask;
    float playerX;
    float playerY;
    float playerZ;
    float playerYawRad;
    int16_t health;
    int16_t lives;
    int32_t coins;
    int16_t redCoins;
    uint8_t redCoinsActive;
    uint8_t currentNozzle;
    uint8_t secondaryNozzle;
    float fluddWaterRatio;
    uint8_t hasFludd;
    float abilityChargeRatio;
    uint8_t abilityCount;
    uint32_t shineBits[8];
    uint32_t blueCoinBits[14];
    uint16_t stageShineGot;
    uint16_t stageShineTotal;
    uint16_t stageBlueGot;
    uint16_t stageBlueTotal;
    uint16_t totalShines;
    uint16_t totalBlueCoins;
    uint16_t pinCount;
    struct EclipseDsPinRaw pins[ECLIPSE_DS_MAX_PINS];
    struct EclipseDsSaveSlotRaw saveSlots[ECLIPSE_DS_SAVE_SLOTS];
    char stageName[64];
    char episodeName[64];
};

void eclipse_ds_publish_snapshot_raw(const struct EclipseDsSnapshotRaw* raw);
int eclipse_ds_pop_command_raw(uint8_t* outType, int32_t* outArg0);
int eclipse_ds_is_secondary_display_active(void);
uint8_t eclipse_ds_get_effective_top_hud(void);

/* Signals that the game's 32-bit compatibility arena & MEM1 are reserved (Android EGL ordering). */
void eclipse_ds_mark_runtime_ready(void);
int eclipse_ds_is_runtime_ready(void);

/* Persistent Clean Top / Classic Top HUD mode control across C/C++ game seam. */
void eclipse_ds_hud_init(void);
void eclipse_ds_hud_init_with_path(const char* configPath);
void eclipse_ds_hud_init_with_default(const char* configPath, int32_t defaultMode);
int eclipse_ds_apply_hud_command_raw(uint8_t cmdType, int32_t arg0);
uint32_t eclipse_ds_get_top_hud_hidden_mask(uint8_t phase);

/* Runtime disc texture/font submission from game thread (zero committed assets). */
void eclipse_ds_submit_disc_icon_timg(uint8_t iconId, const void* resTimg, uint32_t maxBytes);
int eclipse_ds_has_disc_icon(uint8_t iconId);
int eclipse_ds_has_disc_font(void);
void eclipse_ds_submit_disc_font_rgba(uint32_t atlasW,
                                      uint32_t atlasH,
                                      const uint8_t* rgba,
                                      float cellW,
                                      float cellH,
                                      float ascent,
                                      float lineHeight,
                                      const float* glyphRects6x95);

/* GC texture decode helper usable by gnu++03 game code when extracting font sheets. */
int eclipse_ds_decode_gc_texture_raw(const uint8_t* src,
                                     uint32_t srcBytes,
                                     uint32_t fmt,
                                     uint32_t width,
                                     uint32_t height,
                                     uint8_t* outRgba);

/* Experimental Exact Save States opt-in flag (false by default; enforced on game thread). */
int eclipse_ds_is_experimental_exact_states_enabled(void);
void eclipse_ds_set_experimental_exact_states_enabled(int enabled);

/* Eclipse extended portable save-state sidecar serialization (0x90-byte +0x1F4 block + character). */
int eclipse_ds_serialize_eclipse_extras_raw(uint8_t activeCharacter,
                                            const uint8_t* extFlags90,
                                            uint8_t* outBuf,
                                            uint32_t outCap,
                                            uint32_t* outLen);
int eclipse_ds_deserialize_eclipse_extras_raw(const uint8_t* data,
                                              uint32_t len,
                                              uint8_t* outActiveCharacter,
                                              uint8_t* outExtFlags90);

/* Eclipse Reset Area root-world helpers callable from C/gnu++03 game hooks. */
uint8_t eclipse_ds_resolve_reset_area_root_stage(uint8_t currentStageId, uint8_t prevStageId);
int eclipse_ds_stage_supports_episode_select(uint8_t stageId);

/* Submit Quick Deck save-state slot metadata + optional live RGBA thumbnail to companion UI. */
struct EclipseDsSlotInfoRaw {
    int slotIndex;
    int occupied;
    uint8_t stageId;
    uint8_t episodeId;
    uint8_t activeCharacter;
    uint16_t shines;
    uint16_t blueCoins;
    int64_t createdEpoch;
    int hasExact;
    const char* stageName;
    const char* timestampText;
    uint32_t thumbW;
    uint32_t thumbH;
    const uint8_t* thumbRgba;
};

void eclipse_ds_submit_slot_info_raw(const struct EclipseDsSlotInfoRaw* info);

/* Offline stage map baker C ABI (callable from gnu++03 game thread). */
enum {
    ECLIPSE_DS_MAP_SOURCE_FAILED = 0,
    ECLIPSE_DS_MAP_SOURCE_BAKED = 1,
    ECLIPSE_DS_MAP_SOURCE_CACHE = 2,
    ECLIPSE_DS_MAP_SOURCE_CUSTOM = 3
};

struct EclipseDsMapTriangleRaw {
    float v0[3];
    float v1[3];
    float v2[3];
    uint16_t surfaceType;
    uint8_t isGoop;
    uint8_t pad;
};

void eclipse_ds_set_map_directories(const char* customMapsDir, const char* cacheRootDir);
int eclipse_ds_has_stage_map(const char* discHash, const char* stageKey);
int eclipse_ds_build_stage_key(uint8_t stageId,
                               const char* sceneName,
                               uint64_t collisionHash,
                               char* outKey,
                               uint32_t outCap);
int eclipse_ds_submit_stage_collision(const char* discHash,
                                      const char* stageKey,
                                      const struct EclipseDsMapTriangleRaw* tris,
                                      uint32_t triCount,
                                      uint32_t resolution);
int eclipse_ds_submit_stage_collision_ex(const char* discHash,
                                         const char* stageKey,
                                         uint8_t episodeId,
                                         const struct EclipseDsMapTriangleRaw* tris,
                                         uint32_t triCount,
                                         uint32_t resolution);
void eclipse_ds_clear_stage_map(void);

#ifdef __cplusplus
}
#endif

#endif  /* ECLIPSE_DS_BRIDGE_C_H */
