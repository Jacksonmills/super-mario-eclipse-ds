#ifndef ECLIPSE_DS_HUD_STRIP_H
#define ECLIPSE_DS_HUD_STRIP_H

#include "eclipse_ds/bridge.h"
#include "eclipse_ds/disc_assets.h"

#include <string>

namespace eclipse_ds {

struct Rect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

struct HudStripModel {
    int health = 0;
    int maxHealth = 8;
    int lives = 0;
    std::string livesText;
    CharacterId character = CharacterId::Mario;
    std::string characterName;
    bool usingFludd = false;
    NozzleKind nozzle = NozzleKind::None;
    DiscIconId abilityIcon = DiscIconId::NozzleHover;
    std::string abilityLabel;
    float abilityRatio = 0.0f;
    uint8_t abilityCount = 0;
    int coins = 0;
    std::string coinsText;
    bool showRedCoins = false;
    int redCoins = 0;
    std::string redCoinsText;
    uint16_t stageShineGot = 0;
    uint16_t stageShineTotal = 0;
    std::string stageShinesText;
    uint16_t stageBlueGot = 0;
    uint16_t stageBlueTotal = 0;
    std::string stageBlueCoinsText;
    uint16_t totalShines = 0;
    uint16_t totalBlueCoins = 0;
    std::string totalShinesText;
    std::string totalBlueCoinsText;
    float fadeAlpha = 0.0f;
};

struct CompanionLayout {
    int surfaceWidth = 0;
    int surfaceHeight = 0;
    float uiScale = 1.0f;

    Rect hudStrip{};
    Rect content{};
    Rect tabBar{};

    // Persistent HUD strip sub-clusters (non-overlapping, inside hudStrip)
    Rect hudHealthLives{};
    Rect hudAbility{};
    Rect hudCoins{};
    Rect hudTotals{};

    // Bottom tab bar buttons (non-overlapping, inside tabBar)
    Rect tabMap{};
    Rect tabTracker{};
    Rect tabQuickDeck{};
    Rect tabOledOff{};

    // Interactive Quick Deck controls (inside content)
    Rect quickDeckHudToggle{};
};

struct CompanionUiState {
    CompanionTab activeTab = CompanionTab::Map;
    bool oledOff = false;

    // Handles a pointer/touch tap in surface pixel coordinates.
    // Returns true if the tap was consumed by the shell (wake / tab switch / OLED off).
    bool handleTap(const CompanionLayout& layout, float x, float y);
};

HudStripModel buildHudStripModel(const CompanionSnapshot& snap);
CompanionLayout computeCompanionLayout(int surfaceWidth, int surfaceHeight);

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_HUD_STRIP_H
