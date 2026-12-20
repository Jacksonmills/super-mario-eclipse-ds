#include "eclipse_ds/hud_strip.h"

#include <algorithm>
#include <cstdio>

namespace eclipse_ds {

namespace {

float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

const char* characterDisplayName(CharacterId id) {
    switch (id) {
    case CharacterId::Mario:
        return "Mario";
    case CharacterId::Luigi:
        return "Luigi";
    case CharacterId::Piantissimo:
        return "Piantissimo";
    case CharacterId::ShadowMario:
        return "Shadow Mario";
    }
    return "Mario";
}

const char* nozzleDisplayLabel(NozzleKind nozzle) {
    switch (nozzle) {
    case NozzleKind::Spray:
        return "SPRAY";
    case NozzleKind::Hover:
        return "HOVER";
    case NozzleKind::Rocket:
        return "ROCKET";
    case NozzleKind::Turbo:
        return "TURBO";
    case NozzleKind::Underwater:
        return "DIVE";
    case NozzleKind::Yoshi:
        return "JUICE";
    case NozzleKind::None:
        return "NO FLUDD";
    }
    return "FLUDD";
}

std::string formatInt(int value) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d", value);
    return buf;
}

std::string formatFraction(int num, int den) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%d/%d", num, den);
    return buf;
}

}  // namespace

HudStripModel buildHudStripModel(const CompanionSnapshot& snap) {
    HudStripModel out{};
    out.maxHealth = 8;
    out.health = std::clamp<int>(snap.health, 0, out.maxHealth);
    out.lives = std::clamp<int>(snap.lives, 0, 99);
    {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "x%d", out.lives);
        out.livesText = buf;
    }

    if (snap.activeCharacter <= static_cast<uint8_t>(CharacterId::ShadowMario)) {
        out.character = static_cast<CharacterId>(snap.activeCharacter);
    } else {
        out.character = CharacterId::Mario;
    }
    out.characterName = characterDisplayName(out.character);

    out.usingFludd = snap.hasFludd;
    if (out.character == CharacterId::Piantissimo && !snap.hasFludd) {
        out.nozzle = NozzleKind::None;
        out.abilityLabel = "BALLOONS";
        out.abilityRatio = clamp01(snap.abilityChargeRatio);
    } else if (out.character == CharacterId::ShadowMario && !snap.hasFludd) {
        out.nozzle = NozzleKind::None;
        out.abilityLabel = "BRUSH";
        out.abilityRatio = clamp01(snap.abilityChargeRatio);
    } else if (snap.hasFludd) {
        out.nozzle = static_cast<NozzleKind>(snap.secondaryNozzle);
        out.abilityLabel = nozzleDisplayLabel(out.nozzle);
        out.abilityRatio = clamp01(snap.fluddWaterRatio);
    } else {
        out.nozzle = NozzleKind::None;
        out.abilityLabel = "NO FLUDD";
        out.abilityRatio = 0.0f;
    }

    out.coins = std::clamp<int>(snap.coins, 0, 999);
    out.coinsText = formatInt(out.coins);

    out.showRedCoins = snap.redCoinsActive;
    out.redCoins = std::clamp<int>(snap.redCoins, 0, 8);
    out.redCoinsText = formatFraction(out.redCoins, 8);

    out.stageShineGot = std::min<uint16_t>(snap.stageShineGot, kEclipseTotalShines);
    out.stageShineTotal = std::min<uint16_t>(snap.stageShineTotal, kEclipseTotalShines);
    out.stageShinesText = formatFraction(out.stageShineGot, out.stageShineTotal);

    out.stageBlueGot = std::min<uint16_t>(snap.stageBlueGot, kEclipseTotalBlueCoins);
    out.stageBlueTotal = std::min<uint16_t>(snap.stageBlueTotal, kEclipseTotalBlueCoins);
    out.stageBlueCoinsText = formatFraction(out.stageBlueGot, out.stageBlueTotal);

    out.totalShines = std::min<uint16_t>(snap.totalShines, kEclipseTotalShines);
    out.totalBlueCoins = std::min<uint16_t>(snap.totalBlueCoins, kEclipseTotalBlueCoins);
    out.totalShinesText = formatFraction(out.totalShines, kEclipseTotalShines);
    out.totalBlueCoinsText = formatFraction(out.totalBlueCoins, kEclipseTotalBlueCoins);

    out.fadeAlpha = clamp01(snap.fadeAlpha);
    return out;
}

CompanionLayout computeCompanionLayout(int surfaceWidth, int surfaceHeight) {
    CompanionLayout layout{};
    const int w = std::max(surfaceWidth, 160);
    const int h = std::max(surfaceHeight, 120);
    layout.surfaceWidth = w;
    layout.surfaceHeight = h;

    const float fw = static_cast<float>(w);
    const float fh = static_cast<float>(h);
    const float minDim = std::min(fw, fh);
    layout.uiScale = std::max(0.5f, minDim / 540.0f);

    // Proportions tuned for AYN Thor ~8:7 (1240x1080 / 620x540), scaling smoothly across 16:9..1:1.
    const float hudH = std::clamp(fh * 0.165f, 56.0f, fh * 0.24f);
    const float tabH = std::clamp(fh * 0.135f, 44.0f, fh * 0.20f);
    const float gap = std::clamp(minDim * 0.012f, 3.0f, 12.0f);
    const float pad = std::clamp(minDim * 0.016f, 4.0f, 16.0f);

    layout.hudStrip = Rect{0.0f, 0.0f, fw, hudH};
    layout.tabBar = Rect{0.0f, fh - tabH, fw, tabH};
    layout.content = Rect{0.0f, hudH + gap, fw, std::max(1.0f, fh - hudH - tabH - 2.0f * gap)};

    // Split persistent HUD strip into 4 non-overlapping horizontal clusters:
    // [Health + Lives (24%)] [FLUDD / Ability (25%)] [Coins + Red Coins (20%)] [Stage + 240/420 Totals (31%)]
    const float innerX = pad;
    const float innerY = pad * 0.65f;
    const float innerW = std::max(4.0f, fw - 2.0f * pad);
    const float innerH = std::max(4.0f, hudH - 2.0f * innerY);
    const float colGap = std::clamp(fw * 0.012f, 4.0f, 14.0f);
    const float availW = std::max(4.0f, innerW - 3.0f * colGap);

    const float w0 = availW * 0.24f;
    const float w1 = availW * 0.25f;
    const float w2 = availW * 0.20f;
    const float w3 = std::max(1.0f, availW - w0 - w1 - w2);

    float cx = innerX;
    layout.hudHealthLives = Rect{cx, innerY, w0, innerH};
    cx += w0 + colGap;
    layout.hudAbility = Rect{cx, innerY, w1, innerH};
    cx += w1 + colGap;
    layout.hudCoins = Rect{cx, innerY, w2, innerH};
    cx += w2 + colGap;
    layout.hudTotals = Rect{cx, innerY, w3, innerH};

    // Split bottom tab bar into 3 large thumb targets (Map, Tracker, Quick Deck) + compact OLED Off button.
    const float tabPadY = std::clamp(tabH * 0.14f, 4.0f, 14.0f);
    const float btnH = std::max(4.0f, tabH - 2.0f * tabPadY);
    const float btnY = layout.tabBar.y + tabPadY;
    const float tabAvailW = std::max(4.0f, innerW - 3.0f * colGap);

    const float oledW = std::clamp(tabAvailW * 0.16f, 48.0f, tabAvailW * 0.22f);
    const float mainTabW = std::max(1.0f, (tabAvailW - oledW) / 3.0f);

    float tx = innerX;
    layout.tabMap = Rect{tx, btnY, mainTabW, btnH};
    tx += mainTabW + colGap;
    layout.tabTracker = Rect{tx, btnY, mainTabW, btnH};
    tx += mainTabW + colGap;
    layout.tabQuickDeck = Rect{tx, btnY, mainTabW, btnH};
    tx += mainTabW + colGap;
    layout.tabOledOff = Rect{tx, btnY, std::max(1.0f, innerX + innerW - tx), btnH};

    // Quick Deck interactive Top HUD Mode toggle button inside the content card.
    const float cardPad = std::max(8.0f, 12.0f * layout.uiScale);
    const float cardX = layout.content.x + cardPad;
    const float cardY = layout.content.y + cardPad * 0.5f;
    const float cardW = std::max(16.0f, layout.content.w - 2.0f * cardPad);
    const float cardH = std::max(16.0f, layout.content.h - cardPad);
    const float toggleY = cardY + cardPad + std::max(14.0f, 20.0f * layout.uiScale) +
                          std::max(11.0f, 14.0f * layout.uiScale) * 2.1f;
    const float toggleH = std::clamp(cardH * 0.22f, 36.0f, 64.0f);
    layout.quickDeckHudToggle = Rect{
        cardX + cardPad,
        std::min(toggleY, cardY + cardH - cardPad - toggleH),
        std::max(16.0f, cardW - 2.0f * cardPad),
        toggleH,
    };

    return layout;
}

bool CompanionUiState::handleTap(const CompanionLayout& layout, float x, float y) {
    if (oledOff) {
        oledOff = false;
        return true;
    }
    if (layout.tabOledOff.contains(x, y)) {
        oledOff = true;
        return true;
    }
    if (layout.tabMap.contains(x, y)) {
        activeTab = CompanionTab::Map;
        return true;
    }
    if (layout.tabTracker.contains(x, y)) {
        activeTab = CompanionTab::Tracker;
        return true;
    }
    if (layout.tabQuickDeck.contains(x, y)) {
        activeTab = CompanionTab::QuickDeck;
        return true;
    }
    return false;
}

}  // namespace eclipse_ds
