// Thin game-thread hook compiled inside sms_game (-std=gnu++03) to export
// live Super Mario Eclipse state snapshots and runtime-extracted disc UI
// textures/fonts across the narrow CompanionBridge seam.
#include "state_export.h"
#include "command_exec.h"
#include "file_select_export.h"
#include "game_state_helpers.h"
#include "map_export.h"
#include "eclipse_ds/bridge_c.h"

#include <GC2D/ExPane.hpp>
#include <GC2D/GCConsole2.hpp>
#include <GC2D/ScrnFader.hpp>
#include <JSystem/J2D/J2DPane.hpp>
#include <JSystem/J2D/J2DScreen.hpp>
#include <JSystem/JKernel/JKRFileLoader.hpp>
#include <JSystem/JUtility/JUTResFont.hpp>
#include <JSystem/ResTIMG.hpp>
#include <Player/Mario.hpp>
#include <Player/WaterGun.hpp>
#include <System/Application.hpp>
#include <System/FlagManager.hpp>
#include <System/MarDirector.hpp>
#include <System/StageUtil.hpp>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" uint8_t eclipse_ds_get_active_character(void) __attribute__((weak));
extern "C" void eclipse_ds_set_active_character(uint8_t id) __attribute__((weak));

namespace {

// Eclipse shine stage totals & blue coin totals matching verified Eclipse v1.1.0 tables.
struct StageMeta {
    uint8_t shineStage;
    const char* name;
    uint16_t totalShines;
    uint16_t totalBlueCoins;
};

static const StageMeta kStageMeta[] = {
    {0, "Delfino Airstrip", 1, 0},
    {1, "Delfino Plaza", 61, 20},
    {2, "Bianco Hills", 11, 30},
    {3, "Ricco Harbor", 11, 30},
    {4, "Gelato Beach", 11, 30},
    {5, "Pinna Park", 11, 30},
    {6, "Sirena Beach", 11, 30},
    {7, "Pianta Village", 11, 30},
    {8, "Noki Bay", 11, 30},
    {9, "Corona Mountain", 0, 10},
    {61, "Erto Rock", 11, 20},
    {62, "Lighthouse Island", 11, 20},
    {63, "Warship Island", 11, 20},
    {64, "Hotel Lacrima", 11, 20},
    {65, "Pianta Pit", 7, 20},
    {66, "Daisy Cruiser", 6, 10},
    {67, "Mario's Dream", 5, 10},
    {68, "Lancia Fredda", 5, 10},
    {69, "Vaporwave", 5, 10},
    {70, "Yoshi Village", 5, 10},
    {72, "Red Lily City", 5, 10},
    {73, "Peach Beach", 5, 10},
    {74, "Spettro Casino", 5, 10},
    {75, "Peach's Castle", 0, 0},
    {76, "Isle Delfino Transit", 9, 0},
    {77, "Tutorial", 0, 0},
};

static const StageMeta* findStageMeta(uint8_t shineStage) {
    const size_t n = sizeof(kStageMeta) / sizeof(kStageMeta[0]);
    for (size_t i = 0; i < n; ++i) {
        if (kStageMeta[i].shineStage == shineStage) {
            return &kStageMeta[i];
        }
    }
    return 0;
}

static uint16_t countStageShines(const TFlagManager* flags, uint8_t shineStage) {
    if (!flags) return 0;
    uint16_t got = 0;
    if (shineStage == 0) {
        return eclipse_ds_get_shine_collected(flags, 86) ? 1 : 0;
    }
    if (shineStage == 1) {
        for (uint16_t id = 87; id <= 99; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        for (uint16_t id = 116; id <= 119; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, 107) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, 239) ? 1 : 0;
        for (uint16_t id = 70; id <= 85; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        for (uint16_t id = 108; id <= 115; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        for (uint16_t id = 221; id <= 238; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        return got;
    }
    if (shineStage >= 2 && shineStage <= 8) {
        // Note: shineStage 7 = Pianta Village (Shines 60..69, 106), 8 = Noki Bay (Shines 50..59, 105).
        uint16_t base = 0;
        uint16_t coin100 = 0;
        if (shineStage <= 6) {
            base = (uint16_t)((shineStage - 2) * 10);
            coin100 = (uint16_t)(100 + (shineStage - 2));
        } else if (shineStage == 7) {
            base = 60;
            coin100 = 106;
        } else {
            base = 50;
            coin100 = 105;
        }
        for (uint16_t i = 0; i < 10; ++i) got += eclipse_ds_get_shine_collected(flags, (uint16_t)(base + i)) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, coin100) ? 1 : 0;
        return got;
    }
    if (shineStage >= 61 && shineStage <= 64) {
        const uint16_t idx = (uint16_t)(shineStage - 61);
        const uint16_t base = (uint16_t)(120 + idx * 10);
        for (uint16_t i = 0; i < 10; ++i) got += eclipse_ds_get_shine_collected(flags, (uint16_t)(base + i)) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, (uint16_t)(207 + idx)) ? 1 : 0;
        return got;
    }
    if (shineStage == 65) {
        for (uint16_t id = 160; id <= 165; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, 211) ? 1 : 0;
        return got;
    }
    if (shineStage == 66) {
        for (uint16_t id = 166; id <= 170; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, 212) ? 1 : 0;
        return got;
    }
    if (shineStage >= 67 && shineStage <= 74 && shineStage != 71) {
        uint16_t idx = (uint16_t)(shineStage - 67);
        if (shineStage > 71) --idx;  // skip unused 71
        const uint16_t base = (uint16_t)(171 + idx * 4);
        for (uint16_t i = 0; i < 4; ++i) got += eclipse_ds_get_shine_collected(flags, (uint16_t)(base + i)) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, (uint16_t)(213 + idx)) ? 1 : 0;
        return got;
    }
    if (shineStage == 76) {
        for (uint16_t id = 199; id <= 206; ++id) got += eclipse_ds_get_shine_collected(flags, id) ? 1 : 0;
        got += eclipse_ds_get_shine_collected(flags, 220) ? 1 : 0;
        return got;
    }
    return 0;
}

static uint16_t countStageBlueCoins(const TFlagManager* flags, uint8_t shineStage) {
    if (!flags) return 0;
    const StageMeta* meta = findStageMeta(shineStage);
    if (!meta || meta->totalBlueCoins == 0) return 0;
    uint16_t got = 0;
    if (shineStage >= 1 && shineStage <= 9) {
        const u32 base = 0x10078u + (u32)(shineStage - 1u) * 50u;
        for (uint16_t c = 0; c < 50; ++c) {
            if (flags->getFlag(base + c) != 0) ++got;
        }
        return got;
    }
    if (shineStage >= 61 && shineStage <= 74 && shineStage != 71) {
        int idx = shineStage;
        if (idx >= 71) idx -= 1;
        idx -= 61;
        const u32 base = 0x1023Au + (u32)idx * 20u;
        for (uint16_t c = 0; c < 20; ++c) {
            if (flags->getFlag(base + c) != 0) ++got;
        }
        return got;
    }
    return 0;
}

static void extractDiscIconsIfMounted() {
    struct IconSpec {
        uint8_t id;
        const char* path;
    };
    static const IconSpec kIcons[] = {
        {ECLIPSE_DS_ICON_SHINE, "/game_6/timg/shine_icon.bti"},
        {ECLIPSE_DS_ICON_BLUE_COIN, "/game_6/timg/bluecoin_icon.bti"},
        {ECLIPSE_DS_ICON_COIN, "/game_6/timg/coin_icon.bti"},
        {ECLIPSE_DS_ICON_BRUSH_STROKE, "/game_6/timg/coin_back.bti"},
        {ECLIPSE_DS_ICON_CHAR_MARIO, "/game_6/timg/mario_icon.bti"},
        {ECLIPSE_DS_ICON_CHAR_LUIGI, "/game_6/timg/luigi_icon.bti"},
        {ECLIPSE_DS_ICON_CHAR_PIANTISSIMO, "/game_6/timg/piantissimo_icon.bti"},
        {ECLIPSE_DS_ICON_CHAR_SHADOW_MARIO, "/game_6/timg/shadow_mario_icon.bti"},
        {ECLIPSE_DS_ICON_CURSOR, "/game_6/timg/cursor.bti"},
        {ECLIPSE_DS_ICON_CROSS_X, "/game_6/timg/coin_number_x.bti"},
        {ECLIPSE_DS_ICON_SLASH, "/game_6/timg/balloon_slash.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 0, "/game_6/timg/coin_number_0.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 1, "/game_6/timg/coin_number_1.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 2, "/game_6/timg/coin_number_2.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 3, "/game_6/timg/coin_number_3.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 4, "/game_6/timg/coin_number_4.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 5, "/game_6/timg/coin_number_5.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 6, "/game_6/timg/coin_number_6.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 7, "/game_6/timg/coin_number_7.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 8, "/game_6/timg/coin_number_8.bti"},
        {ECLIPSE_DS_ICON_DIGIT_0 + 9, "/game_6/timg/coin_number_9.bti"},
        {ECLIPSE_DS_ICON_NOZZLE_SPRAY, "/game_6/timg/water_nozzle_01.bti"},
        {ECLIPSE_DS_ICON_NOZZLE_HOVER, "/game_6/timg/water_nozzle_02.bti"},
        {ECLIPSE_DS_ICON_NOZZLE_ROCKET, "/game_6/timg/water_nozzle_03.bti"},
        {ECLIPSE_DS_ICON_NOZZLE_TURBO, "/game_6/timg/water_nozzle_04.bti"},
        {ECLIPSE_DS_ICON_NOZZLE_YOSHI, "/game_6/timg/juice_icon.bti"},
        {ECLIPSE_DS_ICON_ABILITY_BALLOON, "/game_6/timg/balloon_icon.bti"},
        {ECLIPSE_DS_ICON_ABILITY_BRUSH, "/game_6/timg/sm_brush.bti"},
        {ECLIPSE_DS_ICON_RED_COIN, "/game_6/timg/redcoin_icon.bti"},
    };
    const size_t n = sizeof(kIcons) / sizeof(kIcons[0]);
    for (size_t i = 0; i < n; ++i) {
        if (eclipse_ds_has_disc_icon(kIcons[i].id)) {
            continue;
        }
        void* res = JKRFileLoader::getGlbResource(kIcons[i].path);
        if (!res) {
            continue;
        }
        long sz = JKRFileLoader::getResSize(res, 0);
        if (sz >= (long)sizeof(ResTIMG)) {
            eclipse_ds_submit_disc_icon_timg(kIcons[i].id, res, (uint32_t)sz);
        }
    }
}

static void extractDiscFontIfLoaded() {
    if (eclipse_ds_has_disc_font() || !gpSystemFont || !gpSystemFont->mInfoBlock
        || gpSystemFont->mGlyphBlockNum == 0 || !gpSystemFont->mpGlyphBlocks) {
        return;
    }
    const ResFONT::GLY1* firstGly = gpSystemFont->mpGlyphBlocks[0];
    if (!firstGly || firstGly->cellWidth == 0 || firstGly->cellHeight == 0
        || firstGly->textureWidth == 0 || firstGly->textureHeight == 0) {
        return;
    }

    // Pack all 95 printable ASCII glyphs (0x20..0x7E) into a single 16x6 RGBA8 atlas.
    const uint32_t cellW = firstGly->cellWidth;
    const uint32_t cellH = firstGly->cellHeight;
    const uint32_t cols = 16;
    const uint32_t rows = 6;
    const uint32_t atlasW = cols * cellW;
    const uint32_t atlasH = rows * cellH;
    const size_t atlasBytes = (size_t)atlasW * atlasH * 4u;
    uint8_t* atlasRgba = (uint8_t*)calloc(1, atlasBytes);
    if (!atlasRgba) {
        return;
    }

    float glyphRects[95 * 6];
    memset(glyphRects, 0, sizeof(glyphRects));

    // Cache decoded page temporarily to avoid re-decoding the same GLY1 texture sheet per glyph.
    int cachedBlock = -1;
    int cachedPage = -1;
    uint32_t cachedPageW = 0;
    uint32_t cachedPageH = 0;
    uint8_t* pageRgba = 0;

    int extractedCount = 0;
    for (int ch = 0x20; ch <= 0x7E; ++ch) {
        const int gi = ch - 0x20;
        const int fontCode = gpSystemFont->getFontCode(ch);
        JUTFont::TWidth wEntry;
        gpSystemFont->getWidthEntry(ch, &wEntry);
        float* outRect = glyphRects + gi * 6;
        outRect[4] = (float)wEntry.field_0x0;
        outRect[5] = (float)wEntry.field_0x1;

        int blockIdx = -1;
        for (int b = 0; b < (int)gpSystemFont->mGlyphBlockNum; ++b) {
            const ResFONT::GLY1* gly = gpSystemFont->mpGlyphBlocks[b];
            if (gly && gly->startCode <= fontCode && fontCode <= gly->endCode) {
                blockIdx = b;
                break;
            }
        }
        if (blockIdx < 0) continue;

        const ResFONT::GLY1* gly = gpSystemFont->mpGlyphBlocks[blockIdx];
        if (gly->numRows == 0 || gly->numColumns == 0) continue;
        const int localCode = fontCode - (int)gly->startCode;
        const int pageCells = (int)gly->numRows * (int)gly->numColumns;
        if (pageCells <= 0) continue;
        const int pageIdx = localCode / pageCells;
        const int cellInPage = localCode % pageCells;
        // Matches JUTResFont::loadImage indexing order in JUTResFont.cpp.
        const int srcRow = cellInPage / (int)gly->numRows;
        const int srcCol = cellInPage - srcRow * (int)gly->numRows;

        if (cachedBlock != blockIdx || cachedPage != pageIdx) {
            free(pageRgba);
            cachedPageW = gly->textureWidth;
            cachedPageH = gly->textureHeight;
            pageRgba = (uint8_t*)malloc((size_t)cachedPageW * cachedPageH * 4u);
            if (!pageRgba) {
                cachedBlock = -1;
                cachedPage = -1;
                continue;
            }
            const uint8_t* sheetSrc = gly->data + (size_t)pageIdx * gly->textureSize;
            if (!eclipse_ds_decode_gc_texture_raw(sheetSrc, gly->textureSize,
                                                  gly->textureFormat,
                                                  cachedPageW, cachedPageH, pageRgba)) {
                free(pageRgba);
                pageRgba = 0;
                cachedBlock = -1;
                cachedPage = -1;
                continue;
            }
            cachedBlock = blockIdx;
            cachedPage = pageIdx;
        }

        const uint32_t dstX = (uint32_t)(gi % (int)cols) * cellW;
        const uint32_t dstY = (uint32_t)(gi / (int)cols) * cellH;
        const uint32_t srcX = (uint32_t)srcCol * gly->cellWidth;
        const uint32_t srcY = (uint32_t)srcRow * gly->cellHeight;
        const uint32_t copyW = gly->cellWidth < cellW ? gly->cellWidth : cellW;
        const uint32_t copyH = gly->cellHeight < cellH ? gly->cellHeight : cellH;

        for (uint32_t y = 0; y < copyH; ++y) {
            if (srcY + y >= cachedPageH) break;
            for (uint32_t x = 0; x < copyW; ++x) {
                if (srcX + x >= cachedPageW) break;
                const uint8_t* sp = pageRgba + ((size_t)(srcY + y) * cachedPageW + (srcX + x)) * 4u;
                uint8_t* dp = atlasRgba + ((size_t)(dstY + y) * atlasW + (dstX + x)) * 4u;
                // White RGB tinted at draw time, alpha taken from decoded glyph intensity.
                dp[0] = 255;
                dp[1] = 255;
                dp[2] = 255;
                dp[3] = sp[3];
            }
        }

        outRect[0] = (float)dstX / (float)atlasW;
        outRect[1] = (float)dstY / (float)atlasH;
        outRect[2] = (float)(dstX + copyW) / (float)atlasW;
        outRect[3] = (float)(dstY + copyH) / (float)atlasH;
        ++extractedCount;
    }

    free(pageRgba);

    if (extractedCount > 0) {
        const float ascent = (float)gpSystemFont->getAscent();
        const float lineH = (float)gpSystemFont->getHeight();
        eclipse_ds_submit_disc_font_rgba(atlasW, atlasH, atlasRgba,
                                         (float)cellW, (float)cellH,
                                         ascent, lineH > 0.0f ? lineH : (float)cellH,
                                         glyphRects);
        fprintf(stderr, "[eclipse-ds] extracted disc system font (%d ASCII glyphs, %ux%u atlas)\n",
                extractedCount, atlasW, atlasH);
    }

    free(atlasRgba);
}

static uint8_t mapGamePhase(const TApplication* app) {
    if (!app) return ECLIPSE_DS_PHASE_BOOT;
    const TMarDirector* dir = gpMarDirector;
    const int hasDir = dir ? 1 : 0;
    const int dirState = dir ? (int)dir->mState : 0;
    const int isDemo = (dir && dir->isDemoModeNow()) ? 1 : 0;
    return eclipse_ds_classify_game_phase(app->mAppState,
                                          app->mCurrArea.getStage(),
                                          hasDir,
                                          dirState,
                                          isDemo);
}

static float readFadeAlpha(const TApplication* app) {
    if (!app || !app->mFader) return 0.0f;
    const TSMSFader* f = app->mFader;
    if (f->mFadeStatus == TSMSFader::FADE_STATUS_FULLY_FADED_OUT) return 1.0f;
    if (f->mFadeStatus == TSMSFader::FADE_STATUS_FULLY_FADED_IN) return 0.0f;
    float a = (float)f->mFadeColor.a / 255.0f;
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    return a;
}

}  // namespace

void eclipse_ds_game_frame(TApplication* app) {
    static bool sHudInitialized = false;
    static uint8_t sLastLoggedPhase = 255;
    static bool sLoggedInStage = false;
    static uint32_t sFrameCounter = 0;
    ++sFrameCounter;

    if (!sHudInitialized) {
        sHudInitialized = true;
        eclipse_ds_hud_init();
    }

    // Extract disc font and HUD icons lazily as soon as archives mount (every 15 frames if missing).
    if ((sFrameCounter % 15u) == 1u) {
        extractDiscFontIfLoaded();
        extractDiscIconsIfMounted();
    }

    EclipseDsSnapshotRaw raw;
    memset(&raw, 0, sizeof(raw));

    raw.phase = mapGamePhase(app);
    raw.fadeAlpha = readFadeAlpha(app);
    if (raw.phase == ECLIPSE_DS_PHASE_TITLE || raw.phase == ECLIPSE_DS_PHASE_FILE_SELECT) {
        eclipse_ds_export_file_select_slots(raw.saveSlots, ECLIPSE_DS_SAVE_SLOTS);
    }
    if (app) {
        raw.stageId = app->mCurrArea.getStage();
        raw.episodeId = app->mCurrArea.getScenario();
    }

    raw.activeCharacter = eclipse_ds_get_active_character ? eclipse_ds_get_active_character() : 0;
    raw.unlockedCharMask = 1u;  // Mario always unlocked

    TFlagManager* flags = TFlagManager::getInstance();
    if (flags) {
        uint16_t totalShines = 0;
        for (uint16_t id = 0; id < 240; ++id) {
            if (eclipse_ds_get_shine_collected(flags, id)) {
                raw.shineBits[id >> 5] |= (1u << (id & 31u));
                ++totalShines;
            }
        }
        raw.totalShines = totalShines;

        // Pack all 420 Blue Coins: vanilla worlds 1..9 (240) + Eclipse worlds 61..74 skipping 71 (180).
        uint16_t blueIdx = 0;
        uint16_t totalBlue = 0;
        static const uint8_t kVanillaBlueCounts[9] = {20, 30, 30, 30, 30, 30, 30, 30, 10};
        for (int s = 1; s <= 9; ++s) {
            const u32 base = 0x10078u + (u32)(s - 1) * 50u;
            for (int c = 0; c < kVanillaBlueCounts[s - 1]; ++c) {
                if (flags->getFlag(base + (u32)c) != 0) {
                    raw.blueCoinBits[blueIdx >> 5] |= (1u << (blueIdx & 31u));
                    ++totalBlue;
                }
                ++blueIdx;
            }
        }
        static const uint8_t kEclipseBlueCounts[13] = {
            20, 20, 20, 20, 20,  // Erto, Lighthouse, Warship, Lacrima, Pianta Pit
            10, 10, 10, 10, 10, 10, 10, 10  // Daisy Cruiser .. Spettro Casino
        };
        for (int idx = 0; idx < 13; ++idx) {
            const u32 base = 0x1023Au + (u32)idx * 20u;
            for (int c = 0; c < kEclipseBlueCounts[idx]; ++c) {
                if (flags->getFlag(base + (u32)c) != 0) {
                    raw.blueCoinBits[blueIdx >> 5] |= (1u << (blueIdx & 31u));
                    ++totalBlue;
                }
                ++blueIdx;
            }
        }
        raw.totalBlueCoins = totalBlue;

        raw.unlockedCharMask = eclipse_ds_compute_unlocked_char_mask(flags, 0);

        raw.lives = (int16_t)flags->getFlag(0x20001u);
        raw.coins = flags->getFlag(0x40002u);
        raw.redCoins = (int16_t)flags->getFlag(0x60000u);

        const uint8_t shineStage = SMS_getShineStage(raw.stageId);
        const StageMeta* meta = findStageMeta(shineStage);
        if (meta) {
            raw.stageShineGot = countStageShines(flags, shineStage);
            raw.stageShineTotal = meta->totalShines;
            raw.stageBlueGot = countStageBlueCoins(flags, shineStage);
            raw.stageBlueTotal = meta->totalBlueCoins;
            snprintf(raw.stageName, sizeof(raw.stageName), "%s", meta->name);
        } else {
            snprintf(raw.stageName, sizeof(raw.stageName), "Stage %u", (unsigned)raw.stageId);
        }
    }

    const bool stageReady = (app != 0 &&
                             app->mAppState == TApplication::APP_STATE_GAMEPLAY &&
                             raw.stageId != ECLIPSE_DS_STAGE_TITLE &&
                             gpMarDirector != 0 &&
                             gpMarDirector->mState != TMarDirector::STATE_UNK0 &&
                             gpMarDirector->mState != TMarDirector::STATE_UNK1);

    if (stageReady && gpMarDirector->getConsole()) {
        TGCConsole2* console = gpMarDirector->getConsole();
        if (console->unk428 && console->unk428->getPane() && console->unk428->getPane()->isVisible()) {
            raw.redCoinsActive = 1;
        }
    }
    if (raw.redCoins > 0) {
        raw.redCoinsActive = 1;
    }

    if (stageReady && gpMarioOriginal) {
        TMario* m = gpMarioOriginal;
        raw.playerX = m->mPosition.x;
        raw.playerY = m->mPosition.y;
        raw.playerZ = m->mPosition.z;
        raw.playerYawRad = (float)m->mFaceAngle.y * (6.2831853f / 65536.0f);
        raw.health = m->mHealth;
        raw.hasFludd = m->checkFlag(MARIO_FLAG_HAS_FLUDD) ? 1 : 0;
        if (raw.hasFludd && m->mWaterGun) {
            TWaterGun* gun = m->mWaterGun;
            raw.currentNozzle = gun->mCurrentNozzle;
            raw.secondaryNozzle = gun->mSecondNozzle;
            const s32 maxW = gun->getMaxWater();
            raw.fluddWaterRatio = maxW > 0 ? ((float)gun->mCurrentWater / (float)maxW) : 0.0f;
            raw.abilityChargeRatio = raw.fluddWaterRatio;
            raw.abilityCount = 0;
        } else {
            raw.currentNozzle = 255;
            raw.secondaryNozzle = 255;
            if (raw.activeCharacter == 3u) {
                // Shadow Mario: query live Eclipse portal-brush readiness pane ('s_br') in console screen.
                bool brushReady = true;
                TGCConsole2* console = gpMarDirector ? gpMarDirector->getConsole() : 0;
                if (console && console->unkB0) {
                    if (J2DPane* brushPane = console->unkB0->search('s_br')) {
                        brushReady = brushPane->isVisible();
                    }
                }
                raw.abilityChargeRatio = brushReady ? 1.0f : 0.0f;
                raw.abilityCount = brushReady ? 1u : 0u;
            } else if (raw.activeCharacter == 2u) {
                // Il Piantissimo: 4-balloon throw pool available without FLUDD.
                raw.abilityChargeRatio = 1.0f;
                raw.abilityCount = 4u;
            } else {
                raw.abilityChargeRatio = 0.0f;
                raw.abilityCount = 0u;
            }
        }
    }

    // Tick deferred stage transitions & Quick Deck save-slot thumbnail scans.
    eclipse_ds_command_exec_tick(app);

    // Drain any queued companion commands safely on the game thread before publishing
    // this frame's snapshot so both screens reflect mode changes on the exact same frame.
    uint8_t cmdType = 0;
    int32_t cmdArg = 0;
    while (eclipse_ds_pop_command_raw(&cmdType, &cmdArg)) {
        eclipse_ds_exec_game_command(app, cmdType, cmdArg);
    }

    if (stageReady) {
        eclipse_ds_export_stage_map_and_pins(app, &raw);
    } else if (raw.phase == ECLIPSE_DS_PHASE_BOOT ||
               raw.phase == ECLIPSE_DS_PHASE_TITLE ||
               raw.phase == ECLIPSE_DS_PHASE_FILE_SELECT) {
        eclipse_ds_clear_stage_map();
    }
    eclipse_ds_publish_snapshot_raw(&raw);

    if (raw.phase != sLastLoggedPhase) {
        sLastLoggedPhase = raw.phase;
        fprintf(stderr, "[eclipse-ds] live snapshot active: phase=%s stageId=%u shines=%u/240 blue=%u/420 stage=%s hud=%s\n",
                eclipse_ds_phase_name(raw.phase), (unsigned)raw.stageId,
                (unsigned)raw.totalShines, (unsigned)raw.totalBlueCoins,
                raw.stageName[0] ? raw.stageName : "<boot>",
                eclipse_ds_get_effective_top_hud() == 0 ? "clean" : "classic");
    }
    if (!sLoggedInStage && raw.phase == ECLIPSE_DS_PHASE_IN_STAGE) {
        sLoggedInStage = true;
        fprintf(stderr, "[eclipse-ds] in-stage snapshot: stage=%s ep=%u hp=%d lives=%d coins=%d shines=%u/240 blue=%u/420 hud=%s\n",
                raw.stageName, (unsigned)raw.episodeId, (int)raw.health, (int)raw.lives,
                (int)raw.coins, (unsigned)raw.totalShines, (unsigned)raw.totalBlueCoins,
                eclipse_ds_get_effective_top_hud() == 0 ? "clean" : "classic");
    }
}
