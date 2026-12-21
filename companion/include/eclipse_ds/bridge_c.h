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
    ECLIPSE_DS_ICON_DIGIT_0 = 11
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
void eclipse_ds_clear_stage_map(void);

#ifdef __cplusplus
}
#endif

#endif  /* ECLIPSE_DS_BRIDGE_C_H */
