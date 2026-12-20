#ifndef ECLIPSE_DS_CONTEXT_STATE_H
#define ECLIPSE_DS_CONTEXT_STATE_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_strip.h"

#include <array>
#include <string>

namespace eclipse_ds {

enum class ContextViewKind : uint8_t {
    TitleBanner = 0,
    FileSelectSummary = 1,
    GameplayTabs = 2,
};

struct ContextRoute {
    ContextViewKind view = ContextViewKind::TitleBanner;
    bool showHudStrip = false;
    bool showTabBar = false;
    bool isTransitionOrCutscene = false;
    std::string phaseLabel;
};

struct TitleViewModel {
    std::string title;
    std::string subtitle;
    std::string versionTag;
    std::string statusLine;
    std::string hintLine;
    bool isBooting = false;
};

struct CharacterBadge {
    CharacterId id = CharacterId::Mario;
    std::string shortCode;
    std::string label;
    bool unlocked = false;
};

struct FileSlotViewModel {
    int slotIndex = 0;  // 0..2
    std::string slotLabel;  // "FILE A", "FILE B", "FILE C"
    bool present = false;
    uint16_t totalShines = 0;
    uint16_t totalBlueCoins = 0;
    uint8_t unlockedCharMask = kCharBitMario;
    std::string shinesText;            // "X / 240"
    std::string blueCoinsText;         // "Y / 420"
    float completionRatio = 0.0f;      // 0.0..1.0
    std::string completionPercentText; // e.g. "50%"
    std::string summaryLine;
    std::array<CharacterBadge, 4> characters{};
};

struct FileSelectViewModel {
    std::string heading;
    std::array<FileSlotViewModel, kSaveSlotCount> slots{};
    int populatedSlotCount = 0;
};

ContextRoute routeContextView(const CompanionSnapshot& snap);
TitleViewModel buildTitleViewModel(const CompanionSnapshot& snap);
FileSelectViewModel buildFileSelectViewModel(const CompanionSnapshot& snap);

// GameCube / Eclipse memory card save file parsing (GMSE04_super_mario_sunshine.dat).
inline constexpr size_t kCardSectorSize = 0x2000;                  // 8 KiB sector
inline constexpr size_t kCardSaveFileSize = 7 * kCardSectorSize;   // 0xE000 (7 sectors: 1 header + 3x2 slots)

// Computes retail GameCube TCardSector checksum over bytes [0..0x1FFC) using big-endian halfwords.
uint32_t computeCardSectorChecksum(const uint8_t* sector8k);

// Parses one 8 KiB big-endian TCardSector into a SaveSlotSummary.
// Returns false if checksum is invalid or magic != 4 (empty/uninitialized slot).
bool parseEclipseSaveSector(const uint8_t* sector8k,
                            SaveSlotSummary& outSummary,
                            uint32_t* outWriteCount = nullptr);

// Parses a full 0xE000-byte Eclipse save file (sectors 1..6 = 3 slots x primary/backup)
// into 3 SaveSlotSummary records. Returns true if the buffer was valid save-file size.
bool parseEclipseSaveFileBytes(const uint8_t* data,
                               size_t size,
                               std::array<SaveSlotSummary, kSaveSlotCount>& outSlots);

// Reads GMSE04_super_mario_sunshine.dat (falling back to super_mario_sunshine.dat) from cardDir.
bool loadEclipseSaveSlotsFromCardDir(const std::string& cardDir,
                                     std::array<SaveSlotSummary, kSaveSlotCount>& outSlots);

enum class AutoDimPreset : uint8_t {
    Off = 0,
    Sec15 = 1,
    Sec30 = 2,
    Sec60 = 3,
};

float autoDimPresetSeconds(AutoDimPreset preset);
const char* autoDimPresetLabel(AutoDimPreset preset);
AutoDimPreset nextAutoDimPreset(AutoDimPreset preset);

struct OledPowerConfig {
    float autoDimSeconds = 0.0f;      // 0 = disabled
    float autoDimLuminance = 0.20f;   // 20% luminance when auto-dimmed
    float cutsceneLuminance = 0.25f;  // 25% luminance during story cutscenes
    float loadingLuminance = 0.30f;   // 30% luminance during stage loading transitions
    float maxFadeDimFraction = 0.92f; // fadeAlpha=1.0 dims luminance down to 0.08
    float dimLerpRate = 6.0f;         // smooth dim transition speed (1/sec)
    float brightenLerpRate = 12.0f;   // smooth recovery speed (1/sec)
};

enum class OledTouchOutcome : uint8_t {
    PassThrough = 0,
    WokeFromOledOff = 1,
    RestoredFromAutoDim = 2,
    ToggledOledOff = 3,
};

struct OledTouchResult {
    OledTouchOutcome outcome = OledTouchOutcome::PassThrough;
    bool consumed = false;
};

class OledPowerController {
public:
    explicit OledPowerController(const OledPowerConfig& config = {});

    void setConfig(const OledPowerConfig& config);
    const OledPowerConfig& config() const { return config_; }

    void setAutoDimPreset(AutoDimPreset preset);
    AutoDimPreset autoDimPreset() const { return preset_; }
    AutoDimPreset cycleAutoDimPreset();

    void setOledOff(bool off);
    bool isOledOff() const { return oledOff_; }
    bool isPureBlack() const { return oledOff_; }
    bool isAutoDimmed() const { return autoDimmed_; }
    float idleSeconds() const { return idleSeconds_; }

    float targetLuminance() const { return targetLuminance_; }
    float currentLuminance() const { return currentLuminance_; }
    float dimOverlayAlpha() const { return 1.0f - currentLuminance_; }

    // Advances fade/cutscene smoothing and inactivity timer by dtSeconds.
    void update(const CompanionSnapshot& snap, float dtSeconds);

    // Processes any touch event on the companion screen.
    // oledOffButtonHit should be true iff the tap landed on the OLED Off control.
    OledTouchResult handleTouch(bool oledOffButtonHit);

private:
    OledPowerConfig config_{};
    AutoDimPreset preset_ = AutoDimPreset::Off;
    bool oledOff_ = false;
    bool autoDimmed_ = false;
    float idleSeconds_ = 0.0f;
    float nonIdleTargetLuminance_ = 1.0f;
    float targetLuminance_ = 1.0f;
    float currentLuminance_ = 1.0f;
};

struct ContextFooterLayout {
    int surfaceWidth = 0;
    int surfaceHeight = 0;
    float uiScale = 1.0f;
    Rect contentArea{};
    Rect footerBar{};
    Rect autoDimButton{};
    Rect oledOffButton{};
};

ContextFooterLayout computeContextFooterLayout(int surfaceWidth, int surfaceHeight);

struct ContextColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

class ContextCanvas {
public:
    virtual ~ContextCanvas() = default;
    virtual void fillRect(const Rect& r, ContextColor c) = 0;
    virtual void strokeRect(const Rect& r, float thickness, ContextColor c) = 0;
    virtual void drawIcon(DiscIconId id, const Rect& r, ContextColor tint, ContextColor fallbackColor) = 0;
    virtual float measureTextWidth(const std::string& text, float height) const = 0;
    virtual void drawText(const std::string& text, float x, float y, float height, ContextColor c) = 0;
    virtual void drawTextCentered(const std::string& text, const Rect& box, float height, ContextColor c) = 0;
};

void renderTitleContextView(ContextCanvas& canvas,
                            const ContextFooterLayout& layout,
                            const TitleViewModel& vm,
                            AutoDimPreset dimPreset);

void renderFileSelectContextView(ContextCanvas& canvas,
                                 const ContextFooterLayout& layout,
                                 const FileSelectViewModel& vm,
                                 AutoDimPreset dimPreset);

void renderTransitionBadge(ContextCanvas& canvas,
                           const CompanionLayout& layout,
                           const ContextRoute& route);

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_CONTEXT_STATE_H
