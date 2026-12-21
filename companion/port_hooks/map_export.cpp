// Thin game-thread hook compiled inside sms_game (-std=gnu++03) to export
// loaded stage collision geometry to the offline map baker and live world
// coordinates of Shines, Blue Coins, and exit/transit portals into snapshots.
#include "map_export.h"
#include "eclipse_ds/bridge_c.h"

#include <Map/MapCollisionData.hpp>
#include <Map/MapData.hpp>
#include <Map/PollutionManager.hpp>
#include <MoveBG/ItemManager.hpp>
#include <MoveBG/MapObjBase.hpp>
#include <MoveBG/MapObjManager.hpp>
#include <System/Application.hpp>
#include <System/FlagManager.hpp>
#include <System/MarDirector.hpp>
#include <System/StageUtil.hpp>
#include <dolphin/dvd.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

// Verified Sunshine / Eclipse actor type IDs from MapObjInit.cpp.
static const u32 kActorTypeCoinBlue = 0x20000010u;
static const u32 kActorTypeShine = 0x20000013u;
static const u32 kActorTypeChangeStage = 0x40000050u;

static const uint32_t kMaxExportedTris = 200000u;
static const size_t kMaxCachedExitClusters = 32u;

struct CachedExitPin {
    float x;
    float y;
    float z;
    uint16_t flagId;
};

struct ExitClusterAccum {
    uint16_t keyType;
    int16_t keyData;
    double sumX;
    double sumY;
    double sumZ;
    uint32_t count;
};

static const TMapCollisionData* sLastColObj = 0;
static const TBGCheckData* sLastColData = 0;
static u32 sLastColCount = 0;
static uint8_t sLastStageId = 255;
static uint8_t sLastEpisodeId = 255;
static CachedExitPin sCachedExits[kMaxCachedExitClusters];
static size_t sCachedExitCount = 0;

static uint64_t fnv1aUpdate(uint64_t h, const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void buildDiscIdentity(char* outBuf, size_t cap) {
    if (!outBuf || cap == 0) return;
    const DVDDiskID* id = DVDGetCurrentDiskID();
    if (!id) {
        snprintf(outBuf, cap, "unknown");
        return;
    }
    char code[7];
    for (int i = 0; i < 4; ++i) {
        const unsigned char c = (unsigned char)id->gameName[i];
        code[i] = (c >= 0x21 && c <= 0x7E) ? (char)c : '_';
    }
    for (int i = 0; i < 2; ++i) {
        const unsigned char c = (unsigned char)id->company[i];
        code[4 + i] = (c >= 0x21 && c <= 0x7E) ? (char)c : '_';
    }
    code[6] = '\0';

    uint64_t h = 14695981039346656037ULL;
    h = fnv1aUpdate(h, id, sizeof(DVDDiskID));
    snprintf(outBuf, cap, "%s_v%02u_%08llx",
             code,
             (unsigned)id->gameVersion,
             (unsigned long long)(h & 0xFFFFFFFFULL));
}

static bool getShineCollectedLocal(const TFlagManager* flags, uint16_t shineId) {
    if (!flags || shineId >= 240) {
        return false;
    }
    if (shineId < 120) {
        return flags->getFlag(0x10000u + shineId) != 0;
    }
    return flags->getFlag(0x60040u + (shineId - 120u)) != 0;
}

static bool getBlueCoinCollectedLocal(const TFlagManager* flags, uint8_t stageId, uint16_t coinId) {
    if (!flags) return false;
    uint8_t shineStage = SMS_getShineStage(stageId);
    if (shineStage == 0) {
        shineStage = 1;  // Airstrip maps into Delfino Plaza blue coin table
    }
    if (shineStage >= 61 && shineStage < 75 && shineStage != 71) {
        int idx = (int)shineStage;
        if (idx >= 71) idx -= 1;
        idx -= 61;
        if (coinId >= 20) coinId = 0;
        return flags->getBool(0x1023Au + (u32)idx * 20u + (u32)coinId);
    }
    if (shineStage >= 1 && shineStage <= 9) {
        if (coinId >= 50) coinId = 0;
        return flags->getBool(0x10078u + (u32)(shineStage - 1u) * 50u + (u32)coinId);
    }
    return false;
}

static bool isNearlyZeroPos(const JGeometry::TVec3<f32>& p) {
    return fabsf(p.x) < 1e-3f && fabsf(p.y) < 1e-3f && fabsf(p.z) < 1e-3f;
}

static bool isPinNearExistingExit(const struct EclipseDsSnapshotRaw* raw, float x, float z) {
    for (uint16_t i = 0; i < raw->pinCount; ++i) {
        if (raw->pins[i].kind != 2u) continue;
        const float dx = raw->pins[i].x - x;
        const float dz = raw->pins[i].z - z;
        if (dx * dx + dz * dz < 260.0f * 260.0f) {
            return true;
        }
    }
    return false;
}

static void appendPin(struct EclipseDsSnapshotRaw* raw,
                      float x, float y, float z,
                      uint16_t flagId, uint8_t kind, bool collected) {
    if (!raw || raw->pinCount >= ECLIPSE_DS_MAX_PINS) {
        return;
    }
    if (!isfinite(x) || !isfinite(y) || !isfinite(z)) {
        return;
    }
    struct EclipseDsPinRaw& dst = raw->pins[raw->pinCount++];
    dst.x = x;
    dst.y = y;
    dst.z = z;
    dst.flagId = flagId;
    dst.kind = kind;
    dst.collected = collected ? 1u : 0u;
}

static bool looksLikeExitObjectName(const char* name) {
    if (!name || !name[0]) return false;
    return strstr(name, "ChangeStage") != 0 ||
           strstr(name, "Gate") != 0 ||
           strstr(name, "manhole") != 0 ||
           strstr(name, "Manhole") != 0 ||
           strstr(name, "Warp") != 0 ||
           strstr(name, "warp") != 0 ||
           strstr(name, "Portal") != 0 ||
           strstr(name, "Transit") != 0;
}

static void rebuildStageMapIfChanged(TApplication* app, const struct EclipseDsSnapshotRaw* raw) {
    TMapCollisionData* col = gpMapCollisionData;
    if (!col || !col->unk28 || col->unk34 == 0) {
        sLastColObj = 0;
        sLastColData = 0;
        sLastColCount = 0;
        sCachedExitCount = 0;
        if (raw->phase == ECLIPSE_DS_PHASE_BOOT ||
            raw->phase == ECLIPSE_DS_PHASE_TITLE ||
            raw->phase == ECLIPSE_DS_PHASE_FILE_SELECT) {
            eclipse_ds_clear_stage_map();
        }
        return;
    }

    u32 triCount = col->unk34;
    if (col->unk1C > 0 && triCount > col->unk1C) {
        triCount = col->unk1C;
    }
    if (triCount > kMaxExportedTris) {
        triCount = kMaxExportedTris;
    }

    const uint8_t stageId = app ? app->mCurrArea.getStage() : raw->stageId;
    const uint8_t episodeId = app ? app->mCurrArea.getScenario() : raw->episodeId;

    if (col == sLastColObj &&
        col->unk28 == sLastColData &&
        triCount == sLastColCount &&
        stageId == sLastStageId &&
        episodeId == sLastEpisodeId) {
        return;
    }

    // Compute a deterministic collision hash and cluster warp/exit trigger triangles.
    uint64_t colHash = 14695981039346656037ULL;
    ExitClusterAccum exitClusters[kMaxCachedExitClusters];
    size_t exitClusterCount = 0;

    const bool canQueryGoop = (gpPollution != 0 &&
                               gpPollution->mLayerInfos != 0 &&
                               gpPollution->getJointModelNum() > 0 &&
                               gpPollution->getJointModels() != 0);

    EclipseDsMapTriangleRaw* rawTris = (EclipseDsMapTriangleRaw*)malloc(
        (size_t)triCount * sizeof(EclipseDsMapTriangleRaw));
    if (!rawTris) {
        return;
    }

    uint32_t validCount = 0;
    for (u32 i = 0; i < triCount; ++i) {
        const TBGCheckData& cd = col->unk28[i];
        if (cd.isIllegalData()) {
            continue;
        }
        const JGeometry::TVec3<f32>& p1 = cd.getPoint1();
        const JGeometry::TVec3<f32>& p2 = cd.getPoint2();
        const JGeometry::TVec3<f32>& p3 = cd.getPoint3();

        // Collect warp / map-change / floor-exit portal centroids for non-spoiler exit pins.
        const uint16_t baseType = (uint16_t)(cd.mBGType & 0x0FFFu);
        if (baseType == 0x200u || baseType == 0x201u ||
            baseType == 0x202u || baseType == 0x203u ||
            baseType == 0x300u) {
            const float cx = (p1.x + p2.x + p3.x) * (1.0f / 3.0f);
            const float cy = (p1.y + p2.y + p3.y) * (1.0f / 3.0f);
            const float cz = (p1.z + p2.z + p3.z) * (1.0f / 3.0f);
            if (isfinite(cx) && isfinite(cy) && isfinite(cz)) {
                const int16_t dataKey = cd.getData();
                bool merged = false;
                for (size_t c = 0; c < exitClusterCount; ++c) {
                    if (exitClusters[c].keyType == baseType && exitClusters[c].keyData == dataKey) {
                        exitClusters[c].sumX += (double)cx;
                        exitClusters[c].sumY += (double)cy;
                        exitClusters[c].sumZ += (double)cz;
                        exitClusters[c].count += 1u;
                        merged = true;
                        break;
                    }
                }
                if (!merged && exitClusterCount < kMaxCachedExitClusters) {
                    ExitClusterAccum& acc = exitClusters[exitClusterCount++];
                    acc.keyType = baseType;
                    acc.keyData = dataKey;
                    acc.sumX = (double)cx;
                    acc.sumY = (double)cy;
                    acc.sumZ = (double)cz;
                    acc.count = 1u;
                }
            }
            continue;
        }

        EclipseDsMapTriangleRaw& dst = rawTris[validCount++];
        dst.v0[0] = p1.x; dst.v0[1] = p1.y; dst.v0[2] = p1.z;
        dst.v1[0] = p2.x; dst.v1[1] = p2.y; dst.v1[2] = p2.z;
        dst.v2[0] = p3.x; dst.v2[1] = p3.y; dst.v2[2] = p3.z;
        dst.surfaceType = cd.mBGType;
        dst.isGoop = 0;
        dst.pad = 0;

        if (canQueryGoop && !cd.isWaterSurface() && cd.getNormal().y >= 0.35f) {
            const float cx = (p1.x + p2.x + p3.x) * (1.0f / 3.0f);
            const float cy = (p1.y + p2.y + p3.y) * (1.0f / 3.0f);
            const float cz = (p1.z + p2.z + p3.z) * (1.0f / 3.0f);
            if (gpPollution->isPolluted(cx, cy, cz)) {
                dst.isGoop = 1;
            }
        }

        // Hash only static map geometry (getActor() == 0) so moving platforms/objects
        // never perturb the stage cache key across boots or frames.
        if (cd.getActor() == 0) {
            int32_t q[10];
            q[0] = (int32_t)p1.x; q[1] = (int32_t)p1.y; q[2] = (int32_t)p1.z;
            q[3] = (int32_t)p2.x; q[4] = (int32_t)p2.y; q[5] = (int32_t)p2.z;
            q[6] = (int32_t)p3.x; q[7] = (int32_t)p3.y; q[8] = (int32_t)p3.z;
            q[9] = (int32_t)cd.mBGType;
            colHash = fnv1aUpdate(colHash, q, sizeof(q));
        }
    }

    sCachedExitCount = 0;
    for (size_t c = 0; c < exitClusterCount && sCachedExitCount < kMaxCachedExitClusters; ++c) {
        const ExitClusterAccum& acc = exitClusters[c];
        if (acc.count == 0) continue;
        CachedExitPin& ep = sCachedExits[sCachedExitCount++];
        ep.x = (float)(acc.sumX / (double)acc.count);
        ep.y = (float)(acc.sumY / (double)acc.count);
        ep.z = (float)(acc.sumZ / (double)acc.count);
        ep.flagId = (uint16_t)acc.keyData;
    }

    char discHash[64];
    buildDiscIdentity(discHash, sizeof(discHash));

    char stageKey[96];
    const char* sceneHint = (raw->stageName[0] != '\0') ? raw->stageName : 0;
    eclipse_ds_build_stage_key(stageId, sceneHint, colHash, stageKey, (uint32_t)sizeof(stageKey));

    if (validCount > 0 && !eclipse_ds_has_stage_map(discHash, stageKey)) {
        const int src = eclipse_ds_submit_stage_collision(discHash, stageKey, rawTris, validCount, 512u);
        if (src != ECLIPSE_DS_MAP_SOURCE_FAILED) {
            const char* srcLabel = (src == ECLIPSE_DS_MAP_SOURCE_CUSTOM) ? "custom"
                                 : (src == ECLIPSE_DS_MAP_SOURCE_CACHE)  ? "cache"
                                                                         : "baked";
            fprintf(stderr, "[eclipse-ds] stage map ready: key=%s disc=%s tris=%u source=%s exits=%u\n",
                    stageKey, discHash, (unsigned)validCount, srcLabel, (unsigned)sCachedExitCount);
        }
    }

    free(rawTris);

    sLastColObj = col;
    sLastColData = col->unk28;
    sLastColCount = triCount;
    sLastStageId = stageId;
    sLastEpisodeId = episodeId;
}

static void exportStagePins(struct EclipseDsSnapshotRaw* raw) {
    raw->pinCount = 0;
    if (!gpMapCollisionData) {
        return;
    }

    // 1. Exits & interconnected transit portals (from cached warp/exit collision clusters).
    for (size_t i = 0; i < sCachedExitCount && raw->pinCount < ECLIPSE_DS_MAX_PINS; ++i) {
        const CachedExitPin& ep = sCachedExits[i];
        if (!isPinNearExistingExit(raw, ep.x, ep.z)) {
            appendPin(raw, ep.x, ep.y, ep.z, ep.flagId, 2u /* ExitPortal */, false);
        }
    }

    // 2. Stage-change / gate / warp map objects in gpMapObjManager.
    if (gpMapObjManager) {
        const int objNum = gpMapObjManager->getObjNum();
        for (int i = 0; i < objNum && raw->pinCount < ECLIPSE_DS_MAX_PINS; ++i) {
            THitActor* hit = gpMapObjManager->getObj(i);
            if (!hit) continue;
            TMapObjBase* mob = (TMapObjBase*)hit;
            bool isExit = hit->isActorType(kActorTypeChangeStage);
            if (!isExit && mob->getMapObjData() && looksLikeExitObjectName(mob->getMapObjData()->unk0)) {
                isExit = true;
            }
            if (!isExit) continue;

            JGeometry::TVec3<f32> pos = mob->getPosition();
            if (isNearlyZeroPos(pos) && !isNearlyZeroPos(mob->getInitialPosition())) {
                pos = mob->getInitialPosition();
            }
            if (!isPinNearExistingExit(raw, pos.x, pos.z)) {
                appendPin(raw, pos.x, pos.y, pos.z, (uint16_t)mob->getEventId(), 2u /* ExitPortal */, false);
            }
        }
    }

    // 3. Shines & Blue Coins in gpItemManager (with live collected flag state).
    TFlagManager* flags = TFlagManager::getInstance();
    if (gpItemManager) {
        const int itemNum = gpItemManager->getObjNum();
        for (int i = 0; i < itemNum && raw->pinCount < ECLIPSE_DS_MAX_PINS; ++i) {
            THitActor* hit = gpItemManager->getObj(i);
            if (!hit) continue;

            const bool isShine = hit->isActorType(kActorTypeShine);
            const bool isBlueCoin = hit->isActorType(kActorTypeCoinBlue);
            if (!isShine && !isBlueCoin) continue;

            TMapObjBase* mob = (TMapObjBase*)hit;
            JGeometry::TVec3<f32> pos = mob->getPosition();
            if (isNearlyZeroPos(pos) && !isNearlyZeroPos(mob->getInitialPosition())) {
                pos = mob->getInitialPosition();
            }
            const uint16_t eventId = (uint16_t)mob->getEventId();
            if (isShine) {
                const bool got = getShineCollectedLocal(flags, eventId);
                appendPin(raw, pos.x, pos.y, pos.z, eventId, 0u /* Shine */, got);
            } else {
                const bool got = getBlueCoinCollectedLocal(flags, raw->stageId, eventId);
                appendPin(raw, pos.x, pos.y, pos.z, eventId, 1u /* BlueCoin */, got);
            }
        }
    }
}

}  // namespace

void eclipse_ds_export_stage_map_and_pins(TApplication* app, struct EclipseDsSnapshotRaw* raw) {
    if (!raw || !app || app->mAppState != TApplication::APP_STATE_GAMEPLAY ||
        !gpMarDirector ||
        gpMarDirector->mState == TMarDirector::STATE_UNK0 ||
        gpMarDirector->mState == TMarDirector::STATE_UNK1) {
        return;
    }
    rebuildStageMapIfChanged(app, raw);
    exportStagePins(raw);
}
