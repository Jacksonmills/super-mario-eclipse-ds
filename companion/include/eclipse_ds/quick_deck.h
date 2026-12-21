#ifndef ECLIPSE_DS_QUICK_DECK_H
#define ECLIPSE_DS_QUICK_DECK_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/context_state.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_mode.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/map_tab.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace eclipse_ds {

inline constexpr int kQuickDeckSaveSlots = 3;
inline constexpr int kQuickDeckCharacterCount = 4;
inline constexpr size_t kEclipseExtendedFlagsBytes = 0x90;  // TFlagManager + 0x1F4 (Shines 120..239 + ext flags)

// Hub stage classification & Eclipse Reset Area / Hub destination helpers.
bool isHubStage(uint8_t stageId);
bool needsHubReturnConfirmation(const CompanionSnapshot& snap);
bool needsCharacterSwapConfirmation(const CompanionSnapshot& snap);
bool stageSupportsEpisodeSelect(uint8_t stageId);
uint8_t resolveResetAreaRootStage(uint8_t currentStageId, uint8_t prevStageId);
void resolveHubDestination(uint8_t currentStageId, uint8_t& outAreaId, uint8_t& outEpisodeId);

// Extended Eclipse portable save-state sidecar payload ("ECEX" chunk).
// Captures Eclipse's 0x90-byte extended flag block at TFlagManager + 0x1F4
// AND activeCharacter alongside vanilla PortSaveStatePortable fields.
struct EclipsePortableExtras {
    uint8_t activeCharacter = static_cast<uint8_t>(CharacterId::Mario);
    std::array<uint8_t, kEclipseExtendedFlagsBytes> extendedFlags{};
};

std::vector<uint8_t> serializeEclipsePortableExtras(const EclipsePortableExtras& extras);
bool deserializeEclipsePortableExtras(const uint8_t* data,
                                      size_t size,
                                      EclipsePortableExtras& outExtras);

// Metadata + live screenshot thumbnail for each Quick Deck Portable Save State slot.
struct QuickDeckSlotInfo {
    bool occupied = false;
    int slotIndex = 0;  // 0..2
    uint8_t stageId = 0;
    uint8_t episodeId = 0;
    uint8_t activeCharacter = static_cast<uint8_t>(CharacterId::Mario);
    uint16_t shines = 0;
    uint16_t blueCoins = 0;
    int64_t createdEpoch = 0;
    bool hasExact = false;
    std::string stageName;
    std::string timestampText;
    RgbaImage thumbnail;
};

class QuickDeckSlotStore {
public:
    void setSlot(int slotIndex, const QuickDeckSlotInfo& info);
    bool getSlot(int slotIndex, QuickDeckSlotInfo& outInfo) const;
    void clearSlot(int slotIndex);
    void clearAll();
    uint64_t generation() const;

private:
    mutable std::mutex mutex_;
    std::array<QuickDeckSlotInfo, kQuickDeckSaveSlots> slots_{};
    uint64_t generation_ = 0;
};

QuickDeckSlotStore& globalQuickDeckSlots();

struct QuickDeckSlotLayout {
    Rect card{};
    Rect thumbnailRect{};
    Rect metaRect{};
    Rect saveButton{};
    Rect loadButton{};
    Rect exactSaveButton{};  // Empty (w=0,h=0) unless experimentalExactStates == true
    Rect exactLoadButton{};  // Empty (w=0,h=0) unless experimentalExactStates == true
};

struct QuickDeckLayout {
    Rect card{};

    // Row 1: Display / Utility Controls (Top HUD Mode, Auto-Dim preset, Port Settings)
    Rect hudModeButton{};
    Rect autoDimButton{};
    Rect portSettingsButton{};

    // Row 2: Stage Flow Actions (Reset Area, Return to Hub / Delfino Plaza + inline confirmation)
    Rect resetAreaButton{};
    Rect returnHubButton{};
    Rect hubConfirmBanner{};
    Rect hubConfirmYesButton{};
    Rect hubConfirmCancelButton{};

    // Row 3: Unlocked Character Switcher (Mario, Luigi, Il Piantissimo, Shadow Mario + inline reload confirmation)
    Rect characterSection{};
    std::array<Rect, kQuickDeckCharacterCount> characterButtons{};
    Rect charSwapConfirmBanner{};
    Rect charSwapConfirmYesButton{};
    Rect charSwapConfirmCancelButton{};

    // Row 4: Portable Save State Slots (3 slots with screenshot thumbnails & metadata)
    Rect saveSlotsSection{};
    std::array<QuickDeckSlotLayout, kQuickDeckSaveSlots> slots{};

    // Compact warning strip shown ONLY when Experimental Exact Save States have been opted in via Settings.
    Rect experimentalWarningBanner{};
};

struct SettingsOverlayLayout {
    Rect card{};
    Rect headerBar{};
    Rect closeButton{};
    Rect hudModeButton{};
    Rect autoDimButton{};
    Rect mapRotationButton{};
    Rect experimentalExactButton{};
    Rect experimentalWarningBanner{};
};

QuickDeckLayout computeQuickDeckLayout(const Rect& contentCard,
                                       float uiScale,
                                       bool hubConfirmPending,
                                       bool charSwapConfirmPending,
                                       bool experimentalExactStates);

SettingsOverlayLayout computeSettingsOverlayLayout(const Rect& contentCard, float uiScale);

struct QuickDeckCharacterEntry {
    CharacterId id = CharacterId::Mario;
    const char* name = "MARIO";
    const char* shortLabel = "MARIO";
    bool unlocked = false;
    bool active = false;
};

std::array<QuickDeckCharacterEntry, kQuickDeckCharacterCount> buildQuickDeckCharacters(
    const CompanionSnapshot& snap);

class QuickDeckController {
public:
    QuickDeckLayout computeLayout(const Rect& contentCard, float uiScale) const;
    SettingsOverlayLayout computeSettingsLayout(const Rect& contentCard, float uiScale) const;

    void syncSnapshot(const CompanionSnapshot& snap);
    void tick(float dtSeconds);

    bool isSettingsOpen() const { return settingsOpen_; }
    void openSettings();
    void closeSettings();

    bool isHubConfirmPending() const { return hubConfirmPending_; }
    void cancelHubConfirm();

    bool isCharSwapConfirmPending() const { return charSwapConfirmPending_; }
    CharacterId pendingSwapCharacter() const { return pendingSwapChar_; }
    void cancelCharSwapConfirm();
    void cancelPendingModals();

    bool isExperimentalExactStatesEnabled() const { return experimentalExactStates_; }
    void setExperimentalExactStates(bool enabled,
                                    CompanionBridge* bridge = nullptr,
                                    HudModeController* hudCfg = nullptr);

    const std::string& statusMessage() const { return statusMessage_; }
    float statusToastAlpha() const;

    // Handles a pointer/touch tap inside the Quick Deck content card (or open Settings overlay).
    // Returns true if the tap hit any control.
    bool onTap(const Rect& contentCard,
               float uiScale,
               float x,
               float y,
               const CompanionSnapshot& snap,
               CompanionBridge& bridge,
               OledPowerController& powerCtrl,
               const QuickDeckSlotStore& slots,
               MapCameraState* mapCam = nullptr,
               HudModeController* hudCfg = nullptr);

private:
    void showStatusToast(std::string message);

    bool settingsOpen_ = false;
    bool hubConfirmPending_ = false;
    bool charSwapConfirmPending_ = false;
    CharacterId pendingSwapChar_ = CharacterId::Mario;
    bool experimentalExactStates_ = false;
    std::string statusMessage_;
    float statusToastTimer_ = 0.0f;
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_QUICK_DECK_H
