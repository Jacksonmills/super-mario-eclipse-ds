#ifndef ECLIPSE_DS_HUD_MODE_H
#define ECLIPSE_DS_HUD_MODE_H

#include "eclipse_ds/bridge.h"

#include <cstdint>
#include <string>

namespace eclipse_ds {

// Bitmask of top-screen TGCConsole2 gameplay HUD elements hidden in Clean Top mode.
inline constexpr uint32_t kHudElemCoins = 1u << 0;
inline constexpr uint32_t kHudElemShines = 1u << 1;
inline constexpr uint32_t kHudElemBlueCoins = 1u << 2;
inline constexpr uint32_t kHudElemHealth = 1u << 3;
inline constexpr uint32_t kHudElemWater = 1u << 4;
inline constexpr uint32_t kHudElemLives = 1u << 5;
inline constexpr uint32_t kHudElemRedCoins = 1u << 6;
inline constexpr uint32_t kHudElemGameplayAll =
    kHudElemCoins | kHudElemShines | kHudElemBlueCoins | kHudElemHealth |
    kHudElemWater | kHudElemLives | kHudElemRedCoins;

// Returns the top-screen HUD element mask to hide for a given effective mode & phase.
// Hides gameplay HUD overlays ONLY during active gameplay (GamePhase::InStage)
// when effectiveMode == TopHudMode::CleanTop. Keeps top HUD visible on Pause menus
// and outside active gameplay.
uint32_t computeTopHudHiddenMask(TopHudMode effectiveMode, GamePhase phase);

const char* topHudModeToConfigValue(TopHudMode mode);
bool parseTopHudModeConfigValue(const std::string& value, TopHudMode& outMode);

// Resolves default companion config path beside app settings / memory card storage.
std::string resolveDefaultConfigPath();

class HudModeController {
public:
    HudModeController() = default;
    explicit HudModeController(std::string configPath);

    void setConfigPath(std::string configPath);
    const std::string& configPath() const { return configPath_; }

    // Loads persisted preference from configPath_. Defaults cleanly to CleanTop if missing/invalid.
    bool loadFromDisk();
    bool loadFromDisk(const std::string& configPath);

    // Persists requestedMode_ to configPath_ (creating parent directories if needed).
    bool saveToDisk() const;

    void setSecondaryDisplayActive(bool active);
    bool isSecondaryDisplayActive() const;

    TopHudMode requestedMode() const;
    bool setRequestedMode(TopHudMode mode, bool persist = true);
    TopHudMode toggleRequestedMode(bool persist = true);
    TopHudMode effectiveMode() const;

    bool applyCommand(const CompanionCommand& cmd, bool persist = true);

    uint32_t hiddenElementMask(GamePhase phase) const;

private:
    std::string configPath_;
    TopHudMode requestedMode_ = TopHudMode::CleanTop;
    bool secondaryDisplayActive_ = false;
};

HudModeController& globalHudModeController();

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_HUD_MODE_H
