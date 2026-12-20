#include "eclipse_ds/context_state.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace eclipse_ds {

namespace {

uint32_t readBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

bool getBit(const uint8_t* bytes, size_t byteLen, uint32_t bitIndex) {
    const size_t byteOff = static_cast<size_t>(bitIndex >> 3);
    if (byteOff >= byteLen) return false;
    return (bytes[byteOff] & static_cast<uint8_t>(1u << (bitIndex & 7u))) != 0;
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    out.clear();
    uint8_t buf[8192];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) {
        out.insert(out.end(), buf, buf + n);
        if (out.size() > 1024u * 1024u) {
            std::fclose(fp);
            return false;
        }
    }
    std::fclose(fp);
    return !out.empty();
}

std::string formatRatioSpaced(uint16_t num, uint16_t den) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%u / %u",
                  static_cast<unsigned>(num), static_cast<unsigned>(den));
    return buf;
}

std::string formatPercent(float ratio) {
    const int pct = static_cast<int>(std::clamp(ratio, 0.0f, 1.0f) * 100.0f + 0.5f);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d%%", pct);
    return buf;
}

std::array<CharacterBadge, 4> buildCharacterBadges(uint8_t mask) {
    const uint8_t effectiveMask = static_cast<uint8_t>(mask | kCharBitMario);
    return {{
        {CharacterId::Mario, "M", "MARIO", (effectiveMask & kCharBitMario) != 0},
        {CharacterId::Luigi, "L", "LUIGI", (effectiveMask & kCharBitLuigi) != 0},
        {CharacterId::Piantissimo, "P", "PIANTISSIMO", (effectiveMask & kCharBitPiantissimo) != 0},
        {CharacterId::ShadowMario, "SM", "SHADOW MARIO", (effectiveMask & kCharBitShadowMario) != 0},
    }};
}

}  // namespace

ContextRoute routeContextView(const CompanionSnapshot& snap) {
    ContextRoute route{};
    switch (snap.phase) {
    case GamePhase::Boot:
        route.view = ContextViewKind::TitleBanner;
        route.showHudStrip = false;
        route.showTabBar = false;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "BOOTING ECLIPSE";
        break;
    case GamePhase::Title:
        route.view = ContextViewKind::TitleBanner;
        route.showHudStrip = false;
        route.showTabBar = false;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "TITLE SCREEN";
        break;
    case GamePhase::FileSelect:
        route.view = ContextViewKind::FileSelectSummary;
        route.showHudStrip = false;
        route.showTabBar = false;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "SELECT SAVE FILE";
        break;
    case GamePhase::EpisodeSelect:
        route.view = ContextViewKind::GameplayTabs;
        route.showHudStrip = true;
        route.showTabBar = true;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "EPISODE SELECT";
        break;
    case GamePhase::InStage:
        route.view = ContextViewKind::GameplayTabs;
        route.showHudStrip = true;
        route.showTabBar = true;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "IN STAGE";
        break;
    case GamePhase::Pause:
        route.view = ContextViewKind::GameplayTabs;
        route.showHudStrip = true;
        route.showTabBar = true;
        route.isTransitionOrCutscene = false;
        route.phaseLabel = "PAUSED";
        break;
    case GamePhase::Cutscene:
        route.view = ContextViewKind::GameplayTabs;
        route.showHudStrip = true;
        route.showTabBar = true;
        route.isTransitionOrCutscene = true;
        route.phaseLabel = "CUTSCENE";
        break;
    case GamePhase::Loading:
        route.view = ContextViewKind::GameplayTabs;
        route.showHudStrip = true;
        route.showTabBar = true;
        route.isTransitionOrCutscene = true;
        route.phaseLabel = "LOADING";
        break;
    }
    return route;
}

TitleViewModel buildTitleViewModel(const CompanionSnapshot& snap) {
    TitleViewModel vm{};
    vm.title = "SUPER MARIO ECLIPSE DS";
    vm.isBooting = (snap.phase == GamePhase::Boot);
    vm.subtitle = vm.isBooting ? "BOOTING ECLIPSE" : "TITLE SCREEN";
    vm.versionTag = "v1.1.0 DUAL-SCREEN COMPANION";
    if (snap.secondaryDisplayActive) {
        vm.statusLine = (snap.effectiveTopHud == TopHudMode::CleanTop)
            ? "DUAL SCREEN ACTIVE - CLEAN TOP HUD"
            : "DUAL SCREEN ACTIVE - CLASSIC TOP HUD";
    } else {
        vm.statusLine = "COMPANION STANDBY";
    }
    vm.hintLine = "PRESS START ON TOP SCREEN - TAP OLED OFF TO SAVE POWER";
    return vm;
}

FileSelectViewModel buildFileSelectViewModel(const CompanionSnapshot& snap) {
    static constexpr const char* kSlotNames[kSaveSlotCount] = {"FILE A", "FILE B", "FILE C"};

    FileSelectViewModel vm{};
    vm.heading = "SAVE FILE SUMMARY";
    vm.populatedSlotCount = 0;

    for (size_t i = 0; i < kSaveSlotCount; ++i) {
        const SaveSlotSummary& src = snap.saveSlots[i];
        FileSlotViewModel& dst = vm.slots[i];
        dst.slotIndex = static_cast<int>(i);
        dst.slotLabel = kSlotNames[i];
        dst.present = src.present;

        if (src.present) {
            ++vm.populatedSlotCount;
            dst.totalShines = std::min<uint16_t>(src.totalShines, kEclipseTotalShines);
            dst.totalBlueCoins = std::min<uint16_t>(src.totalBlueCoins, kEclipseTotalBlueCoins);
            dst.unlockedCharMask = static_cast<uint8_t>(src.unlockedCharMask | kCharBitMario);
            dst.shinesText = formatRatioSpaced(dst.totalShines, kEclipseTotalShines);
            dst.blueCoinsText = formatRatioSpaced(dst.totalBlueCoins, kEclipseTotalBlueCoins);
            dst.completionRatio = static_cast<float>(dst.totalShines) / static_cast<float>(kEclipseTotalShines);
            dst.completionPercentText = formatPercent(dst.completionRatio);
            dst.summaryLine = "SHINES " + dst.shinesText + "   BLUE " + dst.blueCoinsText;
            dst.characters = buildCharacterBadges(dst.unlockedCharMask);
        } else {
            dst.totalShines = 0;
            dst.totalBlueCoins = 0;
            dst.unlockedCharMask = kCharBitMario;
            dst.shinesText = formatRatioSpaced(0, kEclipseTotalShines);
            dst.blueCoinsText = formatRatioSpaced(0, kEclipseTotalBlueCoins);
            dst.completionRatio = 0.0f;
            dst.completionPercentText = "0%";
            dst.summaryLine = "NEW ADVENTURE";
            dst.characters = buildCharacterBadges(kCharBitMario);
        }
    }

    return vm;
}

uint32_t computeCardSectorChecksum(const uint8_t* sector8k) {
    if (!sector8k) return 0;
    uint32_t top = 0;
    uint32_t bottom = 0;
    for (size_t off = 0; off < 0x1FFC; off += 2) {
        const uint16_t v = static_cast<uint16_t>(
            (static_cast<uint16_t>(sector8k[off]) << 8) | sector8k[off + 1]);
        top += v;
        bottom += static_cast<uint16_t>(~v);
    }
    return (top << 16) | (bottom & 0xFFFFu);
}

bool parseEclipseSaveSector(const uint8_t* sector8k,
                            SaveSlotSummary& outSummary,
                            uint32_t* outWriteCount) {
    outSummary = SaveSlotSummary{};
    if (!sector8k) return false;

    const uint32_t expectedChecksum = readBe32(sector8k + 0x1FFC);
    if (computeCardSectorChecksum(sector8k) != expectedChecksum) {
        return false;
    }

    const uint32_t writeCount = readBe32(sector8k + 0x0000);
    if (outWriteCount) {
        *outWriteCount = writeCount;
    }

    // TFlagManager::save() writes starting at TCardSector + 0x0004.
    const uint8_t* data = sector8k + 0x0004;
    const uint32_t magic = readBe32(data + 0x0000);
    if (magic != 4u) {
        return false;
    }

    // Offsets inside TFlagManager save payload (verified against FlagManager.cpp + BSE extendcount.cpp):
    //   +0x05C: mCardBools[119] (0x10000..0x103B3)
    //   +0x25C: mCardInts[21]   (0x20000..0x20014, 0x54 bytes)
    //   +0x2B0: Eclipse persistent Type 6 bitfield[0x90] (Shines 120..239)
    const uint8_t* cardBools = data + 0x05C;
    constexpr size_t kCardBoolsSize = 119;
    const uint8_t* type6Bits = data + 0x2B0;
    constexpr size_t kType6Size = 0x90;

    uint16_t totalShines = 0;
    for (uint32_t id = 0; id < 120; ++id) {
        if (getBit(cardBools, kCardBoolsSize, id)) {
            ++totalShines;
        }
    }
    for (uint32_t id = 120; id < kEclipseTotalShines; ++id) {
        if (getBit(type6Bits, kType6Size, id - 120u)) {
            ++totalShines;
        }
    }

    uint16_t totalBlueCoins = 0;
    static constexpr uint8_t kVanillaBlueCounts[9] = {20, 30, 30, 30, 30, 30, 30, 30, 10};
    for (int s = 1; s <= 9; ++s) {
        const uint32_t base = 0x78u + static_cast<uint32_t>(s - 1) * 50u;
        for (uint32_t c = 0; c < kVanillaBlueCounts[s - 1]; ++c) {
            if (getBit(cardBools, kCardBoolsSize, base + c)) {
                ++totalBlueCoins;
            }
        }
    }
    static constexpr uint8_t kEclipseBlueCounts[13] = {
        20, 20, 20, 20, 20,
        10, 10, 10, 10, 10, 10, 10, 10
    };
    for (int idx = 0; idx < 13; ++idx) {
        const uint32_t base = 0x23Au + static_cast<uint32_t>(idx) * 20u;
        for (uint32_t c = 0; c < kEclipseBlueCounts[idx]; ++c) {
            if (getBit(cardBools, kCardBoolsSize, base + c)) {
                ++totalBlueCoins;
            }
        }
    }

    uint8_t charMask = kCharBitMario;
    if (getBit(cardBools, kCardBoolsSize, 0x77u)) {
        charMask |= kCharBitLuigi;
    }
    if (getBit(cardBools, kCardBoolsSize, 0x18u) &&
        getBit(cardBools, kCardBoolsSize, 0x41u) &&
        getBit(cardBools, kCardBoolsSize, 0x36u) &&
        getBit(type6Bits, kType6Size, 135u - 120u)) {
        charMask |= kCharBitPiantissimo;
    }
    if (totalShines >= kEclipseTotalShines) {
        charMask |= kCharBitShadowMario;
    }

    outSummary.present = true;
    outSummary.totalShines = totalShines;
    outSummary.totalBlueCoins = totalBlueCoins;
    outSummary.unlockedCharMask = charMask;
    return true;
}

bool parseEclipseSaveFileBytes(const uint8_t* data,
                               size_t size,
                               std::array<SaveSlotSummary, kSaveSlotCount>& outSlots) {
    for (auto& s : outSlots) {
        s = SaveSlotSummary{};
    }
    if (!data || size < kCardSaveFileSize) {
        return false;
    }

    // Sectors 1..2 = File A, 3..4 = File B, 5..6 = File C.
    for (size_t slot = 0; slot < kSaveSlotCount; ++slot) {
        const uint8_t* secA = data + (slot * 2u + 1u) * kCardSectorSize;
        const uint8_t* secB = data + (slot * 2u + 2u) * kCardSectorSize;

        SaveSlotSummary sumA{};
        SaveSlotSummary sumB{};
        uint32_t wcA = 0;
        uint32_t wcB = 0;
        const bool okA = parseEclipseSaveSector(secA, sumA, &wcA);
        const bool okB = parseEclipseSaveSector(secB, sumB, &wcB);

        if (okA && okB) {
            outSlots[slot] = (wcA >= wcB) ? sumA : sumB;
        } else if (okA) {
            outSlots[slot] = sumA;
        } else if (okB) {
            outSlots[slot] = sumB;
        } else {
            outSlots[slot] = SaveSlotSummary{};
        }
    }
    return true;
}

bool loadEclipseSaveSlotsFromCardDir(const std::string& cardDir,
                                     std::array<SaveSlotSummary, kSaveSlotCount>& outSlots) {
    for (auto& s : outSlots) {
        s = SaveSlotSummary{};
    }
    if (cardDir.empty()) {
        return false;
    }

    static constexpr const char* kCandidates[2] = {
        "/GMSE04_super_mario_sunshine.dat",
        "/super_mario_sunshine.dat",
    };

    std::vector<uint8_t> bytes;
    for (const char* rel : kCandidates) {
        if (readFileBytes(cardDir + rel, bytes)) {
            return parseEclipseSaveFileBytes(bytes.data(), bytes.size(), outSlots);
        }
    }
    return false;
}

float autoDimPresetSeconds(AutoDimPreset preset) {
    switch (preset) {
    case AutoDimPreset::Off:
        return 0.0f;
    case AutoDimPreset::Sec15:
        return 15.0f;
    case AutoDimPreset::Sec30:
        return 30.0f;
    case AutoDimPreset::Sec60:
        return 60.0f;
    }
    return 0.0f;
}

const char* autoDimPresetLabel(AutoDimPreset preset) {
    switch (preset) {
    case AutoDimPreset::Off:
        return "DIM: OFF";
    case AutoDimPreset::Sec15:
        return "DIM: 15S";
    case AutoDimPreset::Sec30:
        return "DIM: 30S";
    case AutoDimPreset::Sec60:
        return "DIM: 60S";
    }
    return "DIM: OFF";
}

AutoDimPreset nextAutoDimPreset(AutoDimPreset preset) {
    switch (preset) {
    case AutoDimPreset::Off:
        return AutoDimPreset::Sec15;
    case AutoDimPreset::Sec15:
        return AutoDimPreset::Sec30;
    case AutoDimPreset::Sec30:
        return AutoDimPreset::Sec60;
    case AutoDimPreset::Sec60:
        return AutoDimPreset::Off;
    }
    return AutoDimPreset::Off;
}

OledPowerController::OledPowerController(const OledPowerConfig& config) : config_(config) {
    if (config_.autoDimSeconds >= 59.5f) {
        preset_ = AutoDimPreset::Sec60;
    } else if (config_.autoDimSeconds >= 29.5f) {
        preset_ = AutoDimPreset::Sec30;
    } else if (config_.autoDimSeconds > 0.0f) {
        preset_ = AutoDimPreset::Sec15;
    } else {
        preset_ = AutoDimPreset::Off;
    }
}

void OledPowerController::setConfig(const OledPowerConfig& config) {
    config_ = config;
    if (config_.autoDimSeconds <= 0.0f) {
        autoDimmed_ = false;
        preset_ = AutoDimPreset::Off;
    }
}

void OledPowerController::setAutoDimPreset(AutoDimPreset preset) {
    preset_ = preset;
    config_.autoDimSeconds = autoDimPresetSeconds(preset);
    idleSeconds_ = 0.0f;
    if (config_.autoDimSeconds <= 0.0f) {
        autoDimmed_ = false;
    }
}

AutoDimPreset OledPowerController::cycleAutoDimPreset() {
    setAutoDimPreset(nextAutoDimPreset(preset_));
    return preset_;
}

void OledPowerController::setOledOff(bool off) {
    oledOff_ = off;
    idleSeconds_ = 0.0f;
    autoDimmed_ = false;
    if (oledOff_) {
        targetLuminance_ = 0.0f;
        currentLuminance_ = 0.0f;
    } else {
        targetLuminance_ = nonIdleTargetLuminance_;
    }
}

void OledPowerController::update(const CompanionSnapshot& snap, float dtSeconds) {
    const float dt = std::max(0.0f, dtSeconds);

    const float fade = std::clamp(snap.fadeAlpha, 0.0f, 1.0f);
    const float maxFade = std::clamp(config_.maxFadeDimFraction, 0.0f, 1.0f);
    const float fadeLum = std::clamp(1.0f - fade * maxFade, 0.0f, 1.0f);

    float phaseLum = 1.0f;
    if (snap.phase == GamePhase::Cutscene) {
        phaseLum = std::clamp(config_.cutsceneLuminance, 0.0f, 1.0f);
    } else if (snap.phase == GamePhase::Loading) {
        phaseLum = std::clamp(config_.loadingLuminance, 0.0f, 1.0f);
    }
    nonIdleTargetLuminance_ = std::min(phaseLum, fadeLum);

    if (oledOff_) {
        targetLuminance_ = 0.0f;
        currentLuminance_ = 0.0f;
        return;
    }

    if (config_.autoDimSeconds > 0.0f) {
        idleSeconds_ += dt;
        if (idleSeconds_ >= config_.autoDimSeconds) {
            autoDimmed_ = true;
        }
    } else {
        idleSeconds_ = 0.0f;
        autoDimmed_ = false;
    }

    const float idleLum = autoDimmed_ ? std::clamp(config_.autoDimLuminance, 0.0f, 1.0f) : 1.0f;
    targetLuminance_ = std::min(nonIdleTargetLuminance_, idleLum);

    if (dt <= 0.0f) {
        return;
    }

    const float rate = (targetLuminance_ < currentLuminance_)
        ? std::max(0.1f, config_.dimLerpRate)
        : std::max(0.1f, config_.brightenLerpRate);
    const float alpha = 1.0f - std::exp(-rate * dt);
    currentLuminance_ += (targetLuminance_ - currentLuminance_) * alpha;
    if (std::fabs(targetLuminance_ - currentLuminance_) < 1e-3f) {
        currentLuminance_ = targetLuminance_;
    }
    currentLuminance_ = std::clamp(currentLuminance_, 0.0f, 1.0f);
}

OledTouchResult OledPowerController::handleTouch(bool oledOffButtonHit) {
    idleSeconds_ = 0.0f;

    if (oledOff_) {
        oledOff_ = false;
        autoDimmed_ = false;
        targetLuminance_ = nonIdleTargetLuminance_;
        return {OledTouchOutcome::WokeFromOledOff, true};
    }

    if (autoDimmed_) {
        autoDimmed_ = false;
        targetLuminance_ = nonIdleTargetLuminance_;
        currentLuminance_ = std::max(currentLuminance_, nonIdleTargetLuminance_);
        return {OledTouchOutcome::RestoredFromAutoDim, false};
    }

    if (oledOffButtonHit) {
        setOledOff(true);
        return {OledTouchOutcome::ToggledOledOff, true};
    }

    return {OledTouchOutcome::PassThrough, false};
}

}  // namespace eclipse_ds
