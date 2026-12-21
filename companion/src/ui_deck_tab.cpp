#include "eclipse_ds/quick_deck.h"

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

QuickDeckLayout computeQuickDeckLayout(const Rect& contentCard,
                                       float uiScale,
                                       bool hubConfirmPending,
                                       bool experimentalExactStates) {
    QuickDeckLayout out{};
    out.card = contentCard;

    const float pad = std::max(6.0f, 8.0f * uiScale);
    const float gap = std::max(4.0f, 6.0f * uiScale);
    const float innerX = contentCard.x + pad;
    const float innerW = std::max(16.0f, contentCard.w - 2.0f * pad);
    const float innerY = contentCard.y + pad;
    const float innerH = std::max(16.0f, contentCard.h - 2.0f * pad);

    // 5 vertical bands with strict non-overlapping allocation summing to innerH:
    // Band 0 (12%): Row 1 - Top HUD Mode | Auto-Dim | Port Settings
    // Band 1 (14%): Row 2 - Reset Area | Return to Delfino Plaza (or inline Confirm/Cancel)
    // Band 2 (14%): Row 3 - Unlocked Character Switcher (4 entries)
    // Band 3 (49%): Row 4 - 3 Portable Save State slots with screenshot thumbnails
    // Band 4 (11%): Row 5 - Experimental Exact Save States opt-in gate
    const float totalGaps = 4.0f * gap;
    const float usableH = std::max(10.0f, innerH - totalGaps);

    const float row1H = usableH * 0.125f;
    const float row2H = usableH * 0.145f;
    const float row3H = usableH * 0.140f;
    const float row5H = usableH * 0.115f;
    const float row4H = std::max(12.0f, usableH - row1H - row2H - row3H - row5H);

    float y = innerY;

    // --- Row 1: Top HUD Mode (48%) | Auto-Dim (26%) | Port Settings (26%) ---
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
            out.hubConfirmBanner = Rect{innerX, y, innerW, row2H};
            const float btnGap = std::max(4.0f, gap * 0.8f);
            const float btnW = std::clamp(innerW * 0.22f, 44.0f, innerW * 0.30f);
            const float btnPadY = std::max(2.0f, row2H * 0.14f);
            const float btnH = std::max(4.0f, row2H - 2.0f * btnPadY);
            const float cancelX = innerX + innerW - pad * 0.6f - btnW;
            const float yesX = cancelX - btnGap - btnW;
            out.hubConfirmYesButton = Rect{yesX, y + btnPadY, btnW, btnH};
            out.hubConfirmCancelButton = Rect{cancelX, y + btnPadY, btnW, btnH};
        }
        y += row2H + gap;
    }

    // --- Row 3: Unlocked Character Switcher (4 equal columns) ---
    {
        out.characterSection = Rect{innerX, y, innerW, row3H};
        const float charW = std::max(4.0f, (innerW - 3.0f * gap) / 4.0f);
        for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
            out.characterButtons[static_cast<size_t>(i)] =
                Rect{innerX + i * (charW + gap), y, charW, row3H};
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
                                      : std::clamp(ih * 0.22f, 18.0f, ih * 0.30f);
            const float exactRowH = experimentalExactStates ? btnRowH : 0.0f;
            const float metaH = std::clamp(ih * 0.19f, 14.0f, ih * 0.26f);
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

    // --- Row 5: Experimental Exact Save States Opt-In Gate ---
    {
        if (experimentalExactStates) {
            const float toggleW = std::clamp(innerW * 0.34f, 96.0f, innerW * 0.42f);
            out.experimentalToggleButton = Rect{innerX, y, toggleW, row5H};
            out.experimentalWarningBanner = Rect{
                innerX + toggleW + gap,
                y,
                std::max(8.0f, innerW - toggleW - gap),
                row5H,
            };
        } else {
            out.experimentalToggleButton = Rect{innerX, y, innerW, row5H};
            out.experimentalWarningBanner = Rect{};
        }
    }

    return out;
}

std::array<QuickDeckCharacterEntry, kQuickDeckCharacterCount> buildQuickDeckCharacters(
    const CompanionSnapshot& snap) {
    struct Spec {
        CharacterId id;
        const char* name;
        const char* shortLabel;
        uint8_t bit;
    };
    static constexpr Spec kSpecs[kQuickDeckCharacterCount] = {
        {CharacterId::Mario, "Mario", "MARIO", kCharBitMario},
        {CharacterId::Luigi, "Luigi", "LUIGI", kCharBitLuigi},
        {CharacterId::Piantissimo, "Il Piantissimo", "PIANTI", kCharBitPiantissimo},
        {CharacterId::ShadowMario, "Shadow Mario", "SHADOW", kCharBitShadowMario},
    };
    std::array<QuickDeckCharacterEntry, kQuickDeckCharacterCount> entries{};
    for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
        const auto& sp = kSpecs[i];
        auto& e = entries[static_cast<size_t>(i)];
        e.id = sp.id;
        e.name = sp.name;
        e.shortLabel = sp.shortLabel;
        e.unlocked = (snap.unlockedCharMask & sp.bit) != 0;
        e.active = (snap.activeCharacter == static_cast<uint8_t>(sp.id));
    }
    return entries;
}

QuickDeckLayout QuickDeckController::computeLayout(const Rect& contentCard, float uiScale) const {
    return computeQuickDeckLayout(contentCard, uiScale, hubConfirmPending_, experimentalExactStates_);
}

void QuickDeckController::syncSnapshot(const CompanionSnapshot& snap) {
    if (hubConfirmPending_ && !needsHubReturnConfirmation(snap)) {
        hubConfirmPending_ = false;
    }
}

void QuickDeckController::cancelHubConfirm() {
    hubConfirmPending_ = false;
}

void QuickDeckController::setExperimentalExactStates(bool enabled, CompanionBridge* bridge) {
    experimentalExactStates_ = enabled;
    if (bridge) {
        bridge->setExperimentalExactStates(enabled);
    }
    if (enabled) {
        statusMessage_ = "EXPERIMENTAL EXACT STATES ENABLED";
    } else {
        statusMessage_ = "PORTABLE STATES ONLY";
    }
}

bool QuickDeckController::onTap(const Rect& contentCard,
                                float uiScale,
                                float x,
                                float y,
                                const CompanionSnapshot& snap,
                                CompanionBridge& bridge,
                                OledPowerController& powerCtrl,
                                const QuickDeckSlotStore& slots) {
    if (!contentCard.contains(x, y)) {
        return false;
    }
    const QuickDeckLayout layout = computeLayout(contentCard, uiScale);

    // 1. If Return-to-Hub confirmation is active, handle Confirm/Cancel first.
    if (hubConfirmPending_) {
        if (layout.hubConfirmYesButton.contains(x, y)) {
            hubConfirmPending_ = false;
            bridge.pushCommand({CommandType::ReturnToHub, 0});
            statusMessage_ = "RETURNING TO DELFINO PLAZA";
            return true;
        }
        if (layout.hubConfirmCancelButton.contains(x, y)) {
            hubConfirmPending_ = false;
            statusMessage_ = "RETURN CANCELLED";
            return true;
        }
        // Any tap outside the confirmation bar cancels the pending confirmation cleanly
        // and still allows processing the tapped control.
        if (!layout.hubConfirmBanner.contains(x, y)) {
            hubConfirmPending_ = false;
        } else {
            return true;
        }
    }

    // 2. Top Utility Row: Top HUD Mode | Auto-Dim | Port Settings
    if (layout.hudModeButton.contains(x, y)) {
        const TopHudMode nextMode = (bridge.requestedTopHudMode() == TopHudMode::CleanTop)
                                        ? TopHudMode::ClassicTop
                                        : TopHudMode::CleanTop;
        bridge.pushCommand({CommandType::SetTopHudMode, static_cast<int32_t>(nextMode)});
        statusMessage_ = (nextMode == TopHudMode::CleanTop) ? "CLEAN TOP HUD" : "CLASSIC TOP HUD";
        return true;
    }
    if (layout.autoDimButton.contains(x, y)) {
        const AutoDimPreset nextPreset = powerCtrl.cycleAutoDimPreset();
        statusMessage_ = autoDimPresetLabel(nextPreset);
        return true;
    }
    if (layout.portSettingsButton.contains(x, y)) {
        bridge.pushCommand({CommandType::OpenPortSettings, 0});
        statusMessage_ = "OPENING PORT SETTINGS";
        return true;
    }

    // 3. Stage Actions: Reset Area | Return to Hub / Delfino Plaza
    if (layout.resetAreaButton.contains(x, y)) {
        bridge.pushCommand({CommandType::ResetArea, 0});
        statusMessage_ = "RESETTING AREA";
        return true;
    }
    if (layout.returnHubButton.contains(x, y)) {
        if (needsHubReturnConfirmation(snap)) {
            hubConfirmPending_ = true;
            statusMessage_ = "CONFIRM EXIT TO DELFINO PLAZA?";
            return true;
        }
        bridge.pushCommand({CommandType::ReturnToHub, 0});
        statusMessage_ = "RETURNING TO DELFINO PLAZA";
        return true;
    }

    // 4. Unlocked Character Switcher (strictly filters by unlockedCharMask)
    const auto chars = buildQuickDeckCharacters(snap);
    for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
        if (layout.characterButtons[static_cast<size_t>(i)].contains(x, y)) {
            const auto& entry = chars[static_cast<size_t>(i)];
            if (!entry.unlocked) {
                statusMessage_ = "CHARACTER LOCKED";
                return true;
            }
            if (entry.active) {
                statusMessage_ = std::string(entry.shortLabel) + " ACTIVE";
                return true;
            }
            bridge.pushCommand({CommandType::SwapCharacter, static_cast<int32_t>(entry.id)});
            statusMessage_ = std::string("SWAPPING TO ") + entry.shortLabel;
            return true;
        }
    }

    // 5. Portable (and opt-in Experimental Exact) Save State Slots
    for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
        const QuickDeckSlotLayout& sl = layout.slots[static_cast<size_t>(i)];
        if (sl.saveButton.contains(x, y)) {
            bridge.pushCommand({CommandType::SavePortableState, i});
            statusMessage_ = "SAVING PORTABLE SLOT " + std::to_string(i + 1);
            return true;
        }
        if (sl.loadButton.contains(x, y)) {
            QuickDeckSlotInfo info;
            if (!slots.getSlot(i, info)) {
                statusMessage_ = "SLOT " + std::to_string(i + 1) + " EMPTY";
                return true;
            }
            bridge.pushCommand({CommandType::LoadPortableState, i});
            statusMessage_ = "LOADING PORTABLE SLOT " + std::to_string(i + 1);
            return true;
        }
        if (experimentalExactStates_) {
            if (sl.exactSaveButton.contains(x, y)) {
                bridge.pushCommand({CommandType::SaveExactState, i});
                statusMessage_ = "SAVING EXACT SLOT " + std::to_string(i + 1);
                return true;
            }
            if (sl.exactLoadButton.contains(x, y)) {
                QuickDeckSlotInfo info;
                if (!slots.getSlot(i, info) || !info.hasExact) {
                    statusMessage_ = "EXACT SLOT " + std::to_string(i + 1) + " EMPTY";
                    return true;
                }
                bridge.pushCommand({CommandType::LoadExactState, i});
                statusMessage_ = "LOADING EXACT SLOT " + std::to_string(i + 1);
                return true;
            }
        }
    }

    // 6. Experimental Exact Save States Opt-In Toggle
    if (layout.experimentalToggleButton.contains(x, y)) {
        setExperimentalExactStates(!experimentalExactStates_, &bridge);
        return true;
    }

    return false;
}

}  // namespace eclipse_ds
