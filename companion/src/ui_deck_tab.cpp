#include "eclipse_ds/quick_deck.h"
#include "eclipse_ds/character_meta.h"

#include <algorithm>
#include <cstring>

namespace eclipse_ds {

namespace {

constexpr uint8_t kExtrasMagic[4] = {'E', 'D', 'S', 'E'};
constexpr uint32_t kExtrasVersion = 1u;
constexpr size_t kExtrasSerializedSize = 4u + 4u + 4u + kEclipseExtendedFlagsBytes + 4u;  // 160 bytes

uint32_t fnv1a32(const uint8_t* data, size_t size) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= 16777619u;
    }
    return h;
}

void writeLe32(uint8_t* dst, uint32_t v) {
    dst[0] = static_cast<uint8_t>(v & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    dst[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    dst[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

uint32_t readLe32(const uint8_t* src) {
    return static_cast<uint32_t>(src[0]) |
           (static_cast<uint32_t>(src[1]) << 8) |
           (static_cast<uint32_t>(src[2]) << 16) |
           (static_cast<uint32_t>(src[3]) << 24);
}

}  // namespace

bool isHubStage(uint8_t stageId) {
    // 1 = Delfino Plaza, 68 = Daisy Cruiser (postgame hub), 77 = Peach's Castle
    return stageId == 1 || stageId == 68 || stageId == 77;
}

bool needsHubReturnConfirmation(const CompanionSnapshot& snap) {
    return snap.phase == GamePhase::InStage && !isHubStage(snap.stageId);
}

bool needsCharacterSwapConfirmation(const CompanionSnapshot& snap) {
    return snap.phase == GamePhase::InStage;
}

bool stageSupportsEpisodeSelect(uint8_t stageId) {
    if (stageId == 0 || stageId == 1 || stageId == 15 ||
        stageId == 68 || stageId == 77 || stageId == 78 || stageId == 80) {
        return false;
    }
    return true;
}

uint8_t resolveResetAreaRootStage(uint8_t currentStageId, uint8_t prevStageId) {
    // Mirrors Eclipse's assignExitAreaDestination / assignShineExitDestination in eclipse/src/stage/warp.cpp.
    switch (currentStageId) {
    // Bianco Hills + Boss + Ex
    case 2:
    case 55:  // AREA_BIANCOBOSS
    case 46:  // AREA_COROEX0
    case 47:  // AREA_COROEX1
        return 2;
    // Ricco Harbor + Boss + Ex
    case 3:
    case 59:  // AREA_RICCOBOSS
    case 48:  // AREA_COROEX2
        return 3;
    // Gelato Beach
    case 4:
    case 49:  // AREA_COROEX3
        return 4;
    // Pinna Park + Beach + Boss + Ex
    case 5:
    case 13:  // AREA_PINNAPARCO
    case 58:  // AREA_PINNABOSS
    case 41:  // AREA_SIRENAEX1
    case 50:  // AREA_COROEX4
        return 5;
    // Sirena Beach + Hotel Delfino + Casino + Boss + Ex
    case 6:
    case 7:   // AREA_DELFINO
    case 14:  // AREA_CASINO
    case 40:  // AREA_SIRENAEX0
    case 51:  // AREA_COROEX5
    case 56:  // AREA_DELFINOBOSS
        return 6;
    // Pianta Village + Pianta Pit
    case 8:
    case 67:  // STAGE_PIANTA_PIT
        return 8;
    // Noki Bay + Undersea + Boss
    case 9:
    case 16:  // AREA_MAREUNDERSEA
    case 57:  // AREA_MAREBOSS
        return 9;
    // Eclipse Delfino worlds + sub-areas + Ex
    case 61:  // STAGE_ERTO
    case 81:  // STAGE_ERTO_EX
        return 61;
    case 62:  // STAGE_LIGHTHOUSE
    case 79:  // STAGE_LIGHTHOUSE_BOSS
    case 82:  // STAGE_LIGHTHOUSE_EX
        return 62;
    case 63:  // STAGE_WARSHIP
    case 83:  // STAGE_WARSHIP_EX
        return 63;
    case 64:  // STAGE_LACRIMA
    case 65:  // STAGE_LACRIMA_INSIDE
    case 66:  // STAGE_LACRIMA_BACKHOUSE
    case 84:  // STAGE_LACRIMA_EX0
    case 89:  // STAGE_LACRIMA_EX1
        return 64;
    // Daisy Cruiser Postgame worlds + Ex
    case 69:  // STAGE_MARIO_DREAM
        return 69;
    case 70:  // STAGE_LANCIA
    case 86:  // STAGE_LANCIA_EX
        return 70;
    case 71:  // STAGE_VAPORWAVE
    case 87:  // STAGE_VAPORWAVE_EX
        return 71;
    case 72:  // STAGE_YOSHI_VILLAGE
    case 88:  // STAGE_YOSHI_EX
        return 72;
    case 74:  // STAGE_RED_LILY
    case 90:  // STAGE_RED_LILY_EX
        return 74;
    case 75:  // STAGE_PEACH_BEACH
    case 91:  // STAGE_PEACH_BEACH_EX
        return 75;
    case 76:  // STAGE_SPETTRO_CASINO
    case 92:  // STAGE_SPETTRO_EX
        return 76;
    case 85:  // STAGE_CRUISER_EX
        return 68;
    default:
        break;
    }

    // Generic vanilla secret courses (0x14..0x34): return to previous world root if valid.
    if (currentStageId >= 0x14 && currentStageId <= 0x34 && prevStageId != 0 && prevStageId != currentStageId) {
        return prevStageId;
    }
    return currentStageId;
}

void resolveHubDestination(uint8_t currentStageId, uint8_t& outAreaId, uint8_t& outEpisodeId) {
    (void)currentStageId;
    // Delfino Plaza (AREA_DOLPIC = 1) with episode = 0xFF so TMarDirector::moveStage()
    // selects the active Plaza progression scenario via decideNextScenario(1).
    outAreaId = 1;
    outEpisodeId = 0xFF;
}

std::vector<uint8_t> serializeEclipsePortableExtras(const EclipsePortableExtras& extras) {
    std::vector<uint8_t> buf(kExtrasSerializedSize, 0u);
    std::memcpy(buf.data(), kExtrasMagic, 4u);
    writeLe32(buf.data() + 4u, kExtrasVersion);
    buf[8] = extras.activeCharacter <= static_cast<uint8_t>(CharacterId::ShadowMario)
                 ? extras.activeCharacter
                 : static_cast<uint8_t>(CharacterId::Mario);
    buf[9] = 0u;
    buf[10] = 0u;
    buf[11] = 0u;
    std::memcpy(buf.data() + 12u, extras.extendedFlags.data(), kEclipseExtendedFlagsBytes);
    const uint32_t checksum = fnv1a32(buf.data(), kExtrasSerializedSize - 4u);
    writeLe32(buf.data() + kExtrasSerializedSize - 4u, checksum);
    return buf;
}

bool deserializeEclipsePortableExtras(const uint8_t* data,
                                      size_t size,
                                      EclipsePortableExtras& outExtras) {
    if (!data || size != kExtrasSerializedSize) {
        return false;
    }
    if (std::memcmp(data, kExtrasMagic, 4u) != 0) {
        return false;
    }
    if (readLe32(data + 4u) != kExtrasVersion) {
        return false;
    }
    const uint32_t expectedCrc = readLe32(data + kExtrasSerializedSize - 4u);
    const uint32_t actualCrc = fnv1a32(data, kExtrasSerializedSize - 4u);
    if (expectedCrc != actualCrc) {
        return false;
    }
    if (data[8] > static_cast<uint8_t>(CharacterId::ShadowMario)) {
        return false;
    }
    outExtras.activeCharacter = data[8];
    std::memcpy(outExtras.extendedFlags.data(), data + 12u, kEclipseExtendedFlagsBytes);
    return true;
}

void QuickDeckSlotStore::setSlot(int slotIndex, const QuickDeckSlotInfo& info) {
    if (slotIndex < 0 || slotIndex >= kQuickDeckSaveSlots) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    slots_[static_cast<size_t>(slotIndex)] = info;
    slots_[static_cast<size_t>(slotIndex)].slotIndex = slotIndex;
    ++generation_;
}

bool QuickDeckSlotStore::getSlot(int slotIndex, QuickDeckSlotInfo& outInfo) const {
    if (slotIndex < 0 || slotIndex >= kQuickDeckSaveSlots) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    outInfo = slots_[static_cast<size_t>(slotIndex)];
    return outInfo.occupied;
}

void QuickDeckSlotStore::clearSlot(int slotIndex) {
    if (slotIndex < 0 || slotIndex >= kQuickDeckSaveSlots) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    slots_[static_cast<size_t>(slotIndex)] = QuickDeckSlotInfo{};
    slots_[static_cast<size_t>(slotIndex)].slotIndex = slotIndex;
    ++generation_;
}

void QuickDeckSlotStore::clearAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
        slots_[static_cast<size_t>(i)] = QuickDeckSlotInfo{};
        slots_[static_cast<size_t>(i)].slotIndex = i;
    }
    ++generation_;
}

uint64_t QuickDeckSlotStore::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

QuickDeckSlotStore& globalQuickDeckSlots() {
    static QuickDeckSlotStore store;
    return store;
}

namespace {

void layoutInlineConfirmBanner(const Rect& rowRect,
                               float pad,
                               float gap,
                               Rect& outBanner,
                               Rect& outYesBtn,
                               Rect& outCancelBtn) {
    outBanner = rowRect;
    const float btnGap = std::max(4.0f, gap * 0.8f);
    const float btnW = std::clamp(rowRect.w * 0.22f, 44.0f, rowRect.w * 0.30f);
    const float btnPadY = std::max(2.0f, rowRect.h * 0.14f);
    const float btnH = std::max(4.0f, rowRect.h - 2.0f * btnPadY);
    const float cancelX = rowRect.x + rowRect.w - pad * 0.6f - btnW;
    const float yesX = cancelX - btnGap - btnW;
    outYesBtn = Rect{yesX, rowRect.y + btnPadY, btnW, btnH};
    outCancelBtn = Rect{cancelX, rowRect.y + btnPadY, btnW, btnH};
}

constexpr float kStatusToastDurationSec = 2.6f;
constexpr float kStatusToastFadeSec = 0.45f;

}  // namespace

QuickDeckLayout computeQuickDeckLayout(const Rect& contentCard,
                                       float uiScale,
                                       bool hubConfirmPending,
                                       bool charSwapConfirmPending,
                                       bool experimentalExactStates) {
    QuickDeckLayout out{};
    out.card = contentCard;

    const float pad = std::max(6.0f, 8.0f * uiScale);
    const float gap = std::max(4.0f, 6.0f * uiScale);
    const float innerX = contentCard.x + pad;
    const float innerW = std::max(16.0f, contentCard.w - 2.0f * pad);
    const float innerY = contentCard.y + pad;
    const float innerH = std::max(16.0f, contentCard.h - 2.0f * pad);

    // Clean 4-band Quick Deck (5th compact warning strip ONLY when opted in via Settings).
    const float totalGaps = experimentalExactStates ? (4.0f * gap) : (3.0f * gap);
    const float usableH = std::max(10.0f, innerH - totalGaps);

    const float row1H = usableH * (experimentalExactStates ? 0.125f : 0.135f);
    const float row2H = usableH * (experimentalExactStates ? 0.145f : 0.155f);
    const float row3H = usableH * (experimentalExactStates ? 0.140f : 0.150f);
    const float warnH = experimentalExactStates ? (usableH * 0.095f) : 0.0f;
    const float row4H = std::max(12.0f, usableH - row1H - row2H - row3H - warnH);

    float y = innerY;

    // --- Row 1: Top HUD Mode (48%) | Auto-Dim (26%) | Settings (26%) ---
    {
        const float wAvail = std::max(6.0f, innerW - 2.0f * gap);
        const float hudW = wAvail * 0.48f;
        const float dimW = wAvail * 0.26f;
        const float setW = std::max(2.0f, wAvail - hudW - dimW);
        out.hudModeButton = Rect{innerX, y, hudW, row1H};
        out.autoDimButton = Rect{innerX + hudW + gap, y, dimW, row1H};
        out.portSettingsButton = Rect{innerX + hudW + gap + dimW + gap, y, setW, row1H};
        y += row1H + gap;
    }

    // --- Row 2: Reset Area | Return to Hub (with inline Confirm / Cancel when pending) ---
    {
        const float halfW = std::max(4.0f, (innerW - gap) * 0.5f);
        out.resetAreaButton = Rect{innerX, y, halfW, row2H};
        out.returnHubButton = Rect{innerX + halfW + gap, y, innerW - halfW - gap, row2H};

        if (hubConfirmPending) {
            layoutInlineConfirmBanner(Rect{innerX, y, innerW, row2H}, pad, gap,
                                      out.hubConfirmBanner, out.hubConfirmYesButton,
                                      out.hubConfirmCancelButton);
        }
        y += row2H + gap;
    }

    // --- Row 3: Unlocked Character Switcher (with inline stage-reload Confirm / Cancel when pending) ---
    {
        out.characterSection = Rect{innerX, y, innerW, row3H};
        const float charW = std::max(4.0f, (innerW - 3.0f * gap) / 4.0f);
        for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
            out.characterButtons[static_cast<size_t>(i)] =
                Rect{innerX + i * (charW + gap), y, charW, row3H};
        }
        if (charSwapConfirmPending) {
            layoutInlineConfirmBanner(out.characterSection, pad, gap,
                                      out.charSwapConfirmBanner, out.charSwapConfirmYesButton,
                                      out.charSwapConfirmCancelButton);
        }
        y += row3H + gap;
    }

    // --- Row 4: 3 Portable Save State Slots ---
    {
        out.saveSlotsSection = Rect{innerX, y, innerW, row4H};
        const float slotW = std::max(8.0f, (innerW - 2.0f * gap) / 3.0f);
        const float sPad = std::max(3.0f, 5.0f * uiScale);
        const float sGap = std::max(2.0f, 4.0f * uiScale);

        for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
            QuickDeckSlotLayout& sl = out.slots[static_cast<size_t>(i)];
            const float sx = innerX + i * (slotW + gap);
            sl.card = Rect{sx, y, slotW, row4H};

            const float ix = sx + sPad;
            const float iw = std::max(4.0f, slotW - 2.0f * sPad);
            const float iy = y + sPad;
            const float ih = std::max(4.0f, row4H - 2.0f * sPad);

            const float btnRowH = experimentalExactStates
                                      ? std::clamp(ih * 0.17f, 16.0f, ih * 0.24f)
                                      : std::clamp(ih * 0.21f, 18.0f, ih * 0.28f);
            const float exactRowH = experimentalExactStates ? btnRowH : 0.0f;
            const float metaH = std::clamp(ih * 0.18f, 14.0f, ih * 0.24f);
            const float bottomRowsH = btnRowH + sGap + metaH + (experimentalExactStates ? (exactRowH + sGap) : 0.0f);
            const float thumbH = std::max(8.0f, ih - bottomRowsH - sGap);

            float cy = iy;
            sl.thumbnailRect = Rect{ix, cy, iw, thumbH};
            cy += thumbH + sGap;

            sl.metaRect = Rect{ix, cy, iw, metaH};
            cy += metaH + sGap;

            const float halfBtnW = std::max(2.0f, (iw - sGap) * 0.5f);
            sl.saveButton = Rect{ix, cy, halfBtnW, btnRowH};
            sl.loadButton = Rect{ix + halfBtnW + sGap, cy, iw - halfBtnW - sGap, btnRowH};

            if (experimentalExactStates) {
                cy += btnRowH + sGap;
                sl.exactSaveButton = Rect{ix, cy, halfBtnW, exactRowH};
                sl.exactLoadButton = Rect{ix + halfBtnW + sGap, cy, iw - halfBtnW - sGap, exactRowH};
            }
        }
        y += row4H + gap;
    }

    // --- Optional Row 5: Experimental Warning Strip (ONLY when opted in via Settings) ---
    if (experimentalExactStates && warnH > 0.0f) {
        out.experimentalWarningBanner = Rect{innerX, y, innerW, warnH};
    }

    return out;
}

SettingsOverlayLayout computeSettingsOverlayLayout(const Rect& contentCard, float uiScale) {
    SettingsOverlayLayout out{};
    out.card = contentCard;

    const float pad = std::max(6.0f, 9.0f * uiScale);
    const float gap = std::max(4.0f, 6.0f * uiScale);
    const float innerX = contentCard.x + pad;
    const float innerW = std::max(16.0f, contentCard.w - 2.0f * pad);
    const float innerY = contentCard.y + pad;
    const float innerH = std::max(16.0f, contentCard.h - 2.0f * pad);

    const float usableH = std::max(12.0f, innerH - 5.0f * gap);
    const float hdrH = usableH * 0.135f;
    const float rowH = usableH * 0.155f;
    const float warnH = std::max(14.0f, usableH - hdrH - 4.0f * rowH);

    float y = innerY;
    out.headerBar = Rect{innerX, y, innerW, hdrH};
    const float closeW = std::clamp(innerW * 0.22f, 58.0f, innerW * 0.30f);
    const float closePadY = std::max(2.0f, hdrH * 0.12f);
    out.closeButton = Rect{
        innerX + innerW - closeW - pad * 0.35f,
        y + closePadY,
        closeW,
        std::max(4.0f, hdrH - 2.0f * closePadY),
    };
    y += hdrH + gap;

    out.hudModeButton = Rect{innerX, y, innerW, rowH};
    y += rowH + gap;

    out.autoDimButton = Rect{innerX, y, innerW, rowH};
    y += rowH + gap;

    out.mapRotationButton = Rect{innerX, y, innerW, rowH};
    y += rowH + gap;

    out.experimentalExactButton = Rect{innerX, y, innerW, rowH};
    y += rowH + gap;

    out.experimentalWarningBanner = Rect{innerX, y, innerW, warnH};
    return out;
}

std::array<QuickDeckCharacterEntry, kQuickDeckCharacterCount> buildQuickDeckCharacters(
    const CompanionSnapshot& snap) {
    std::array<QuickDeckCharacterEntry, kQuickDeckCharacterCount> entries{};
    for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
        const CharacterMeta& sp = kCharacterMetaTable[static_cast<size_t>(i)];
        auto& e = entries[static_cast<size_t>(i)];
        e.id = sp.id;
        e.name = sp.fullName;
        e.shortLabel = sp.shortLabel;
        e.unlocked = (snap.unlockedCharMask & sp.unlockBit) != 0;
        e.active = (snap.activeCharacter == static_cast<uint8_t>(sp.id));
    }
    return entries;
}

QuickDeckLayout QuickDeckController::computeLayout(const Rect& contentCard, float uiScale) const {
    return computeQuickDeckLayout(contentCard, uiScale, hubConfirmPending_,
                                  charSwapConfirmPending_, experimentalExactStates_);
}

SettingsOverlayLayout QuickDeckController::computeSettingsLayout(const Rect& contentCard,
                                                                 float uiScale) const {
    return computeSettingsOverlayLayout(contentCard, uiScale);
}

void QuickDeckController::syncSnapshot(const CompanionSnapshot& snap) {
    if (hubConfirmPending_ && !needsHubReturnConfirmation(snap)) {
        hubConfirmPending_ = false;
    }
    if (charSwapConfirmPending_ && !needsCharacterSwapConfirmation(snap)) {
        charSwapConfirmPending_ = false;
    }
}

void QuickDeckController::tick(float dtSeconds) {
    if (dtSeconds <= 0.0f || statusToastTimer_ <= 0.0f) {
        return;
    }
    statusToastTimer_ = std::max(0.0f, statusToastTimer_ - dtSeconds);
}

void QuickDeckController::openSettings() {
    hubConfirmPending_ = false;
    charSwapConfirmPending_ = false;
    settingsOpen_ = true;
}

void QuickDeckController::closeSettings() {
    settingsOpen_ = false;
}

void QuickDeckController::cancelHubConfirm() {
    hubConfirmPending_ = false;
}

void QuickDeckController::cancelCharSwapConfirm() {
    charSwapConfirmPending_ = false;
}

void QuickDeckController::cancelPendingModals() {
    settingsOpen_ = false;
    hubConfirmPending_ = false;
    charSwapConfirmPending_ = false;
}

void QuickDeckController::setExperimentalExactStates(bool enabled,
                                                     CompanionBridge* bridge,
                                                     HudModeController* hudCfg) {
    experimentalExactStates_ = enabled;
    if (bridge) {
        bridge->setExperimentalExactStates(enabled);
    }
    if (hudCfg) {
        hudCfg->setExperimentalExactStates(enabled, true);
    }
    showStatusToast(enabled ? "EXPERIMENTAL EXACT STATES ENABLED" : "PORTABLE STATES ONLY");
}

float QuickDeckController::statusToastAlpha() const {
    if (statusMessage_.empty() || statusToastTimer_ <= 0.0f) {
        return 0.0f;
    }
    if (statusToastTimer_ >= kStatusToastFadeSec) {
        return 1.0f;
    }
    return std::clamp(statusToastTimer_ / kStatusToastFadeSec, 0.0f, 1.0f);
}

void QuickDeckController::showStatusToast(std::string message) {
    statusMessage_ = std::move(message);
    statusToastTimer_ = kStatusToastDurationSec;
}

bool QuickDeckController::onTap(const Rect& contentCard,
                                float uiScale,
                                float x,
                                float y,
                                const CompanionSnapshot& snap,
                                CompanionBridge& bridge,
                                OledPowerController& powerCtrl,
                                const QuickDeckSlotStore& slots,
                                MapCameraState* mapCam,
                                HudModeController* hudCfg) {
    if (!contentCard.contains(x, y)) {
        return false;
    }

    // 0. If the in-companion Settings overlay is open, route taps exclusively inside Settings.
    if (settingsOpen_) {
        const SettingsOverlayLayout sl = computeSettingsLayout(contentCard, uiScale);
        if (sl.closeButton.contains(x, y)) {
            closeSettings();
            showStatusToast("SETTINGS SAVED");
            return true;
        }
        if (sl.hudModeButton.contains(x, y)) {
            const TopHudMode nextMode = (bridge.requestedTopHudMode() == TopHudMode::CleanTop)
                                            ? TopHudMode::ClassicTop
                                            : TopHudMode::CleanTop;
            bridge.pushCommand({CommandType::SetTopHudMode, static_cast<int32_t>(nextMode)});
            if (hudCfg) {
                hudCfg->setRequestedMode(nextMode, true);
            }
            showStatusToast((nextMode == TopHudMode::CleanTop) ? "TOP HUD: CLEAN TOP" : "TOP HUD: CLASSIC TOP");
            return true;
        }
        if (sl.autoDimButton.contains(x, y)) {
            const AutoDimPreset nextPreset = powerCtrl.cycleAutoDimPreset();
            if (hudCfg) {
                hudCfg->setAutoDimPreset(nextPreset, true);
            }
            showStatusToast(std::string("AUTO-DIM: ") + autoDimPresetLabel(nextPreset));
            return true;
        }
        if (sl.mapRotationButton.contains(x, y)) {
            const MapOrientation cur = mapCam ? mapCam->orientation
                                              : (hudCfg ? hudCfg->mapDefaultOrientation() : MapOrientation::NorthUp);
            const MapOrientation next = (cur == MapOrientation::NorthUp)
                                            ? MapOrientation::HeadingUp
                                            : MapOrientation::NorthUp;
            if (mapCam) {
                mapCam->orientation = next;
            }
            if (hudCfg) {
                hudCfg->setMapDefaultOrientation(next, true);
            }
            showStatusToast(next == MapOrientation::NorthUp ? "MAP ROTATION: NORTH-UP" : "MAP ROTATION: HEADING-UP");
            return true;
        }
        if (sl.experimentalExactButton.contains(x, y)) {
            setExperimentalExactStates(!experimentalExactStates_, &bridge, hudCfg);
            return true;
        }
        // Absorb taps inside the Settings panel so background Quick Deck buttons never misfire.
        return true;
    }

    const QuickDeckLayout layout = computeLayout(contentCard, uiScale);

    // 1. If Return-to-Hub confirmation is active, handle Confirm/Cancel first.
    if (hubConfirmPending_) {
        if (layout.hubConfirmYesButton.contains(x, y)) {
            hubConfirmPending_ = false;
            bridge.pushCommand({CommandType::ReturnToHub, 0});
            showStatusToast("RETURNING TO DELFINO PLAZA");
            return true;
        }
        if (layout.hubConfirmCancelButton.contains(x, y)) {
            hubConfirmPending_ = false;
            showStatusToast("RETURN CANCELLED");
            return true;
        }
        if (!layout.hubConfirmBanner.contains(x, y)) {
            hubConfirmPending_ = false;
        } else {
            return true;
        }
    }

    // 1b. If Character-Swap stage-reload confirmation is active, handle Confirm/Cancel first.
    if (charSwapConfirmPending_) {
        if (layout.charSwapConfirmYesButton.contains(x, y)) {
            const CharacterId target = pendingSwapChar_;
            charSwapConfirmPending_ = false;
            bridge.pushCommand({CommandType::SwapCharacter, static_cast<int32_t>(target)});
            showStatusToast(std::string("RELOADING STAGE AS ") + characterMeta(target).shortLabel);
            return true;
        }
        if (layout.charSwapConfirmCancelButton.contains(x, y)) {
            charSwapConfirmPending_ = false;
            showStatusToast("CHARACTER SWAP CANCELLED");
            return true;
        }
        if (!layout.charSwapConfirmBanner.contains(x, y)) {
            charSwapConfirmPending_ = false;
        } else {
            return true;
        }
    }

    // 2. Top Utility Row: Top HUD Mode | Auto-Dim | Settings
    if (layout.hudModeButton.contains(x, y)) {
        const TopHudMode nextMode = (bridge.requestedTopHudMode() == TopHudMode::CleanTop)
                                        ? TopHudMode::ClassicTop
                                        : TopHudMode::CleanTop;
        bridge.pushCommand({CommandType::SetTopHudMode, static_cast<int32_t>(nextMode)});
        showStatusToast((nextMode == TopHudMode::CleanTop) ? "CLEAN TOP HUD" : "CLASSIC TOP HUD");
        return true;
    }
    if (layout.autoDimButton.contains(x, y)) {
        const AutoDimPreset nextPreset = powerCtrl.cycleAutoDimPreset();
        if (hudCfg) {
            hudCfg->setAutoDimPreset(nextPreset, true);
        }
        showStatusToast(autoDimPresetLabel(nextPreset));
        return true;
    }
    if (layout.portSettingsButton.contains(x, y)) {
        openSettings();
        return true;
    }

    // 3. Stage Actions: Reset Area | Return to Hub / Delfino Plaza
    if (layout.resetAreaButton.contains(x, y)) {
        bridge.pushCommand({CommandType::ResetArea, 0});
        showStatusToast("RESETTING AREA");
        return true;
    }
    if (layout.returnHubButton.contains(x, y)) {
        if (needsHubReturnConfirmation(snap)) {
            hubConfirmPending_ = true;
            showStatusToast("CONFIRM EXIT TO DELFINO PLAZA?");
            return true;
        }
        bridge.pushCommand({CommandType::ReturnToHub, 0});
        showStatusToast("RETURNING TO DELFINO PLAZA");
        return true;
    }

    // 4. Unlocked Character Switcher (strictly filters by unlockedCharMask; confirms mid-stage reload)
    const auto chars = buildQuickDeckCharacters(snap);
    for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
        if (layout.characterButtons[static_cast<size_t>(i)].contains(x, y)) {
            const auto& entry = chars[static_cast<size_t>(i)];
            if (!entry.unlocked) {
                showStatusToast("CHARACTER LOCKED");
                return true;
            }
            if (entry.active) {
                showStatusToast(std::string(entry.shortLabel) + " ACTIVE");
                return true;
            }
            if (needsCharacterSwapConfirmation(snap)) {
                charSwapConfirmPending_ = true;
                pendingSwapChar_ = entry.id;
                showStatusToast(std::string("CONFIRM RELOAD AS ") + entry.shortLabel + "?");
                return true;
            }
            bridge.pushCommand({CommandType::SwapCharacter, static_cast<int32_t>(entry.id)});
            showStatusToast(std::string("SWAPPING TO ") + entry.shortLabel);
            return true;
        }
    }

    // 5. Portable (and opt-in Experimental Exact) Save State Slots
    for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
        const QuickDeckSlotLayout& sl = layout.slots[static_cast<size_t>(i)];
        if (sl.saveButton.contains(x, y)) {
            bridge.pushCommand({CommandType::SavePortableState, i});
            showStatusToast("SAVING PORTABLE SLOT " + std::to_string(i + 1));
            return true;
        }
        if (sl.loadButton.contains(x, y)) {
            QuickDeckSlotInfo info;
            if (!slots.getSlot(i, info)) {
                showStatusToast("SLOT " + std::to_string(i + 1) + " EMPTY");
                return true;
            }
            bridge.pushCommand({CommandType::LoadPortableState, i});
            showStatusToast("LOADING PORTABLE SLOT " + std::to_string(i + 1));
            return true;
        }
        if (experimentalExactStates_) {
            if (sl.exactSaveButton.contains(x, y)) {
                bridge.pushCommand({CommandType::SaveExactState, i});
                showStatusToast("SAVING EXACT SLOT " + std::to_string(i + 1));
                return true;
            }
            if (sl.exactLoadButton.contains(x, y)) {
                QuickDeckSlotInfo info;
                if (!slots.getSlot(i, info) || !info.hasExact) {
                    showStatusToast("EXACT SLOT " + std::to_string(i + 1) + " EMPTY");
                    return true;
                }
                bridge.pushCommand({CommandType::LoadExactState, i});
                showStatusToast("LOADING EXACT SLOT " + std::to_string(i + 1));
                return true;
            }
        }
    }

    return false;
}

}  // namespace eclipse_ds
