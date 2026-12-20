#ifndef ECLIPSE_DS_TRACKER_DATA_H
#define ECLIPSE_DS_TRACKER_DATA_H

#include "eclipse_ds/bridge.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace eclipse_ds {

enum class TrackerRegionId : uint8_t {
    IsleDelfino = 0,
    TransitAreas = 1,
    DaisyCruiser = 2,
    PeachsCastle = 3,
    Count = 4,
};

enum class ShineCategory : uint8_t {
    Episode = 0,
    Coin100 = 1,
    Hidden = 2,
};

struct TrackerShineSpec {
    uint16_t shineId = 0;         // 0..239 bit index in CompanionSnapshot::shineBits
    uint32_t flagId = 0;          // 0x10000..0x10077 (0..119) or 0x60040..0x600B7 (120..239)
    ShineCategory category = ShineCategory::Episode;
    bool isBlueCoinTrade = false; // True for Delfino Plaza's 42 Blue Coin Trade Shines
};

struct TrackerStageSpec {
    uint8_t primaryStageId = 0;   // Canonical TGameSequence::Area / SME::Stage ID
    uint8_t shineStageId = 0;     // Eclipse SMS_getShineStage ID
    int8_t episodeFilter = -1;    // -1 for whole stage, 0..8 for STAGE_ISLE_DELFINO Transit areas
    TrackerRegionId region = TrackerRegionId::IsleDelfino;
    const char* name = "";
    const TrackerShineSpec* shines = nullptr;
    uint16_t shineCount = 0;
    uint16_t blueCoinBitStart = 0; // First index in CompanionSnapshot::blueCoinBits (0..419)
    uint16_t blueCoinCount = 0;    // 0, 10, 20, or 30
    uint32_t blueCoinFlagBase = 0; // TFlagManager base flag ID (0x10078+ or 0x1023A+), 0 if none
};

struct TrackerShineSlotState {
    uint16_t shineId = 0;
    uint32_t flagId = 0;
    ShineCategory category = ShineCategory::Episode;
    bool isBlueCoinTrade = false;
    bool collected = false;
};

struct TrackerStageProgress {
    int catalogIndex = -1;
    TrackerRegionId region = TrackerRegionId::IsleDelfino;
    const char* name = "";
    bool isCurrentStage = false;
    uint16_t shinesGot = 0;
    uint16_t shinesTotal = 0;
    uint16_t episodeGot = 0;
    uint16_t episodeTotal = 0;
    uint16_t coin100Got = 0;
    uint16_t coin100Total = 0;
    uint16_t hiddenGot = 0;
    uint16_t hiddenTotal = 0;
    uint16_t blueCoinsGot = 0;
    uint16_t blueCoinsTotal = 0;
    std::vector<TrackerShineSlotState> shineSlots;
};

struct TrackerRegionProgress {
    TrackerRegionId region = TrackerRegionId::IsleDelfino;
    const char* name = "";
    uint16_t shinesGot = 0;
    uint16_t shinesTotal = 0;
    uint16_t blueCoinsGot = 0;
    uint16_t blueCoinsTotal = 0;
    std::vector<TrackerStageProgress> stages;
};

struct TrackerProgressSnapshot {
    uint16_t totalShinesGot = 0;
    uint16_t totalShinesMax = kEclipseTotalShines;
    uint16_t totalBlueCoinsGot = 0;
    uint16_t totalBlueCoinsMax = kEclipseTotalBlueCoins;
    int currentStageCatalogIndex = -1;
    std::array<TrackerRegionProgress, static_cast<size_t>(TrackerRegionId::Count)> regions{};
};

// Region display titles.
const char* trackerRegionName(TrackerRegionId region);

// Authoritative Super Mario Eclipse v1.1.0 240-Shine / 420-Blue-Coin stage catalog.
const TrackerStageSpec* trackerStageCatalog(size_t& outCount);

// Exact Eclipse TFlagManager flag ID helpers.
uint32_t eclipseShineFlagId(uint16_t shineId);
uint32_t eclipseBlueCoinFlagId(uint16_t blueCoinIndex);

// Resolves any raw game stage ID (vanilla 0..60 or Eclipse 61..92, including sub-areas,
// boss arenas, EX stages, and STAGE_ISLE_DELFINO Transit episodes) to its catalog index, or -1.
int findTrackerStageIndex(uint8_t rawStageId, uint8_t episodeId = 0);

// Decodes CompanionSnapshot bitmasks into per-slot, per-stage, per-region, and global 240/420 rollups.
TrackerProgressSnapshot buildTrackerProgress(const CompanionSnapshot& snap);

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_TRACKER_DATA_H
