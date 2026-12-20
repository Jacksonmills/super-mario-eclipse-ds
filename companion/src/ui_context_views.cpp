#include "eclipse_ds/context_state.h"

#include <algorithm>
#include <cstdio>

namespace eclipse_ds {

namespace {

constexpr ContextColor rgbaHex(uint32_t hex, float a = 1.0f) {
    return {
        static_cast<float>((hex >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((hex >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(hex & 0xFFu) / 255.0f,
        a,
    };
}

constexpr ContextColor kPanelBg = rgbaHex(0x101628, 0.96f);
constexpr ContextColor kPanelCard = rgbaHex(0x161E36, 0.96f);
constexpr ContextColor kPanelBorder = rgbaHex(0x2B3863, 0.95f);
constexpr ContextColor kTwilightTop = rgbaHex(0x131A33, 0.98f);
constexpr ContextColor kTwilightBand = rgbaHex(0x1C254A, 0.72f);
constexpr ContextColor kCoronaOuter = rgbaHex(0xF8C64A, 0.16f);
constexpr ContextColor kCoronaInner = rgbaHex(0xF29F3D, 0.34f);
constexpr ContextColor kEclipseCore = rgbaHex(0x070A16, 1.0f);
constexpr ContextColor kTabBg = rgbaHex(0x0C1020, 0.98f);
constexpr ContextColor kEclipseGold = rgbaHex(0xF8C64A, 1.0f);
constexpr ContextColor kFluddCyan = rgbaHex(0x36D7FF, 1.0f);
constexpr ContextColor kBlueCoinTint = rgbaHex(0x4DA3FF, 1.0f);
constexpr ContextColor kMarioRed = rgbaHex(0xEB4D4B, 1.0f);
constexpr ContextColor kLuigiGreen = rgbaHex(0x4EE085, 1.0f);
constexpr ContextColor kPiantiAmber = rgbaHex(0xF29F3D, 1.0f);
constexpr ContextColor kShadowPurple = rgbaHex(0xA66BFF, 1.0f);
constexpr ContextColor kTextPrimary = rgbaHex(0xF1F5FF, 1.0f);
constexpr ContextColor kTextMuted = rgbaHex(0x9AA9CC, 0.92f);
constexpr ContextColor kTextDim = rgbaHex(0x5E6C8F, 0.75f);
constexpr ContextColor kTrackBg = rgbaHex(0x0A0E1B, 1.0f);

DiscIconId iconForCharacter(CharacterId id) {
    switch (id) {
    case CharacterId::Mario:
        return DiscIconId::CharMario;
    case CharacterId::Luigi:
        return DiscIconId::CharLuigi;
    case CharacterId::Piantissimo:
        return DiscIconId::CharPiantissimo;
    case CharacterId::ShadowMario:
        return DiscIconId::CharShadowMario;
    }
    return DiscIconId::CharMario;
}

ContextColor accentForCharacter(CharacterId id) {
    switch (id) {
    case CharacterId::Mario:
        return kMarioRed;
    case CharacterId::Luigi:
        return kLuigiGreen;
    case CharacterId::Piantissimo:
        return kPiantiAmber;
    case CharacterId::ShadowMario:
        return kShadowPurple;
    }
    return kEclipseGold;
}

void drawPowerFooter(ContextCanvas& canvas,
                     const ContextFooterLayout& layout,
                     AutoDimPreset dimPreset) {
    canvas.fillRect(layout.footerBar, kTabBg);
    canvas.fillRect({layout.footerBar.x, layout.footerBar.y, layout.footerBar.w, 2.0f}, kPanelBorder);

    const float fontH = std::max(10.0f, layout.autoDimButton.h * 0.36f);
    const bool dimActive = (dimPreset != AutoDimPreset::Off);

    // Auto-dim preset cycle button
    canvas.fillRect(layout.autoDimButton, dimActive ? rgbaHex(0x1E2A4A, 1.0f) : kPanelCard);
    canvas.strokeRect(layout.autoDimButton, dimActive ? 1.8f : 1.0f, dimActive ? kFluddCyan : kPanelBorder);
    canvas.drawTextCentered(autoDimPresetLabel(dimPreset), layout.autoDimButton, fontH,
                            dimActive ? kFluddCyan : kTextMuted);

    // One-tap OLED Screen Off button
    canvas.fillRect(layout.oledOffButton, kPanelCard);
    canvas.strokeRect(layout.oledOffButton, 1.5f, kEclipseGold);
    canvas.drawTextCentered("OLED OFF", layout.oledOffButton, fontH, kTextPrimary);
}

}  // namespace

ContextFooterLayout computeContextFooterLayout(int surfaceWidth, int surfaceHeight) {
    ContextFooterLayout layout{};
    const int w = std::max(surfaceWidth, 160);
    const int h = std::max(surfaceHeight, 120);
    layout.surfaceWidth = w;
    layout.surfaceHeight = h;

    const float fw = static_cast<float>(w);
    const float fh = static_cast<float>(h);
    const float minDim = std::min(fw, fh);
    layout.uiScale = std::max(0.5f, minDim / 540.0f);

    const float footerH = std::clamp(fh * 0.13f, 42.0f, fh * 0.20f);
    const float gap = std::clamp(minDim * 0.012f, 3.0f, 12.0f);
    const float padX = std::clamp(minDim * 0.022f, 6.0f, 18.0f);
    const float padY = std::clamp(footerH * 0.14f, 4.0f, 12.0f);

    layout.footerBar = Rect{0.0f, fh - footerH, fw, footerH};
    layout.contentArea = Rect{0.0f, 0.0f, fw, std::max(1.0f, fh - footerH - gap)};

    const float btnH = std::max(4.0f, footerH - 2.0f * padY);
    const float btnY = layout.footerBar.y + padY;
    const float innerW = std::max(8.0f, fw - 2.0f * padX);
    const float btnGap = std::clamp(fw * 0.02f, 6.0f, 18.0f);
    const float btnW = std::max(4.0f, (innerW - btnGap) * 0.5f);

    layout.autoDimButton = Rect{padX, btnY, btnW, btnH};
    layout.oledOffButton = Rect{padX + btnW + btnGap, btnY, std::max(4.0f, innerW - btnW - btnGap), btnH};
    return layout;
}

void renderTitleContextView(ContextCanvas& canvas,
                            const ContextFooterLayout& layout,
                            const TitleViewModel& vm,
                            AutoDimPreset dimPreset) {
    const float pad = std::max(8.0f, 14.0f * layout.uiScale);
    const Rect card{
        layout.contentArea.x + pad,
        layout.contentArea.y + pad,
        std::max(16.0f, layout.contentArea.w - 2.0f * pad),
        std::max(16.0f, layout.contentArea.h - 2.0f * pad),
    };

    // Twilight backdrop with subtle horizon glow bands
    canvas.fillRect(card, kTwilightTop);
    canvas.fillRect({card.x, card.y, card.w, card.h * 0.42f}, kTwilightBand);
    canvas.fillRect({card.x, card.y + card.h * 0.42f, card.w, 2.0f}, rgbaHex(0xF8C64A, 0.25f));
    canvas.strokeRect(card, std::max(1.5f, 2.0f * layout.uiScale), kPanelBorder);

    // Stylized Eclipse Crest (golden corona halo + dark eclipse core + disc Shine icon)
    const float crestSize = std::min(card.w * 0.28f, card.h * 0.30f);
    const float crestCx = card.x + card.w * 0.5f;
    const float crestCy = card.y + card.h * 0.28f;

    const float outerSize = crestSize * 1.24f;
    const float midSize = crestSize * 1.06f;
    const float coreSize = crestSize * 0.84f;

    canvas.fillRect({crestCx - outerSize * 0.5f, crestCy - outerSize * 0.5f, outerSize, outerSize}, kCoronaOuter);
    canvas.fillRect({crestCx - midSize * 0.5f, crestCy - midSize * 0.5f, midSize, midSize}, kCoronaInner);
    canvas.strokeRect({crestCx - midSize * 0.5f, crestCy - midSize * 0.5f, midSize, midSize},
                      std::max(1.5f, 2.0f * layout.uiScale), kEclipseGold);
    canvas.fillRect({crestCx - coreSize * 0.5f, crestCy - coreSize * 0.5f, coreSize, coreSize}, kEclipseCore);

    const float iconSize = coreSize * 0.72f;
    canvas.drawIcon(DiscIconId::Shine,
                    {crestCx - iconSize * 0.5f, crestCy - iconSize * 0.5f, iconSize, iconSize},
                    kTextPrimary, kEclipseGold);

    // Title, version tag, and live status badge
    const float titleH = std::max(16.0f, 24.0f * layout.uiScale);
    const float subH = std::max(12.0f, 15.0f * layout.uiScale);
    const float smallH = std::max(10.0f, 12.0f * layout.uiScale);

    canvas.drawTextCentered(vm.title,
                            {card.x + pad, card.y + card.h * 0.50f, card.w - 2.0f * pad, titleH * 1.4f},
                            titleH, kEclipseGold);
    canvas.drawTextCentered(vm.versionTag,
                            {card.x + pad, card.y + card.h * 0.61f, card.w - 2.0f * pad, subH * 1.3f},
                            subH, kFluddCyan);

    // Phase + dual-screen status pill
    const Rect statusBox{
        card.x + card.w * 0.12f,
        card.y + card.h * 0.72f,
        card.w * 0.76f,
        std::max(28.0f, card.h * 0.12f),
    };
    canvas.fillRect(statusBox, kPanelCard);
    canvas.strokeRect(statusBox, 1.5f, vm.isBooting ? kFluddCyan : kEclipseGold);
    canvas.drawTextCentered(vm.subtitle + "  |  " + vm.statusLine, statusBox, smallH, kTextPrimary);

    canvas.drawTextCentered(vm.hintLine,
                            {card.x + pad, card.y + card.h * 0.88f, card.w - 2.0f * pad, smallH * 1.4f},
                            smallH * 0.92f, kTextMuted);

    drawPowerFooter(canvas, layout, dimPreset);
}

void renderFileSelectContextView(ContextCanvas& canvas,
                                 const ContextFooterLayout& layout,
                                 const FileSelectViewModel& vm,
                                 AutoDimPreset dimPreset) {
    const float pad = std::max(8.0f, 12.0f * layout.uiScale);
    const Rect card{
        layout.contentArea.x + pad,
        layout.contentArea.y + pad,
        std::max(16.0f, layout.contentArea.w - 2.0f * pad),
        std::max(16.0f, layout.contentArea.h - 2.0f * pad),
    };
    canvas.fillRect(card, kPanelBg);
    canvas.strokeRect(card, std::max(1.5f, 1.8f * layout.uiScale), kPanelBorder);

    const float titleH = std::max(14.0f, 20.0f * layout.uiScale);
    const float bodyH = std::max(11.0f, 14.0f * layout.uiScale);
    const float smallH = std::max(9.0f, 11.5f * layout.uiScale);

    // Header bar
    canvas.drawText(vm.heading, card.x + pad, card.y + pad * 0.9f, titleH, kEclipseGold);
    char countBuf[40];
    std::snprintf(countBuf, sizeof(countBuf), "%d / %u FILES ACTIVE",
                  vm.populatedSlotCount, static_cast<unsigned>(kSaveSlotCount));
    const float countW = canvas.measureTextWidth(countBuf, smallH);
    canvas.drawText(countBuf, card.x + card.w - pad - countW,
                    card.y + pad * 0.9f + (titleH - smallH) * 0.5f, smallH, kFluddCyan);

    // 3 evenly spaced File Slot cards (File A, File B, File C)
    const float slotGap = std::max(6.0f, 10.0f * layout.uiScale);
    const float slotsTop = card.y + pad * 1.6f + titleH;
    const float slotsAvailH = std::max(36.0f, card.y + card.h - pad - slotsTop);
    const float slotH = std::max(28.0f, (slotsAvailH - 2.0f * slotGap) / 3.0f);

    for (size_t i = 0; i < kSaveSlotCount; ++i) {
        const FileSlotViewModel& slot = vm.slots[i];
        const Rect slotRect{
            card.x + pad,
            slotsTop + static_cast<float>(i) * (slotH + slotGap),
            std::max(16.0f, card.w - 2.0f * pad),
            slotH,
        };
        canvas.fillRect(slotRect, kPanelCard);
        canvas.strokeRect(slotRect, slot.present ? 1.8f : 1.0f,
                          slot.present ? kEclipseGold : kPanelBorder);

        const float innerPad = std::max(6.0f, 10.0f * layout.uiScale);
        const float row1Y = slotRect.y + innerPad * 0.7f;

        // Left: Slot Label (FILE A / FILE B / FILE C)
        canvas.drawText(slot.slotLabel, slotRect.x + innerPad, row1Y, bodyH,
                        slot.present ? kEclipseGold : kTextMuted);

        if (!slot.present) {
            canvas.drawTextCentered(slot.summaryLine, slotRect, bodyH, kTextMuted);
            continue;
        }

        // Top-right: Completion % badge
        const float pctW = canvas.measureTextWidth(slot.completionPercentText, bodyH);
        canvas.drawText(slot.completionPercentText,
                        slotRect.x + slotRect.w - innerPad - pctW, row1Y,
                        bodyH, kFluddCyan);

        // Middle row: Shines (X / 240) + Blue Coins (Y / 420)
        const float midY = slotRect.y + slotRect.h * 0.38f;
        const float iconSize = std::max(12.0f, bodyH * 1.15f);
        const float halfW = (slotRect.w - 3.0f * innerPad) * 0.5f;

        canvas.drawIcon(DiscIconId::Shine, {slotRect.x + innerPad, midY, iconSize, iconSize},
                        kTextPrimary, kEclipseGold);
        canvas.drawText(slot.shinesText, slotRect.x + innerPad + iconSize + 6.0f,
                        midY + (iconSize - bodyH) * 0.5f, bodyH, kEclipseGold);

        const float blueX = slotRect.x + innerPad + halfW + innerPad;
        canvas.drawIcon(DiscIconId::BlueCoin, {blueX, midY, iconSize, iconSize},
                        kTextPrimary, kBlueCoinTint);
        canvas.drawText(slot.blueCoinsText, blueX + iconSize + 6.0f,
                        midY + (iconSize - bodyH) * 0.5f, bodyH, kBlueCoinTint);

        // Bottom row: progress bar on left + 4 unlocked character badges on right
        const float botH = std::max(14.0f, slotRect.h * 0.24f);
        const float botY = slotRect.y + slotRect.h - innerPad * 0.65f - botH;

        const float badgesTotalW = std::min(slotRect.w * 0.48f, botH * 6.5f);
        const float barW = std::max(24.0f, slotRect.w - 3.0f * innerPad - badgesTotalW);
        const float barH = std::max(6.0f, botH * 0.55f);
        const float barY = botY + (botH - barH) * 0.5f;
        canvas.fillRect({slotRect.x + innerPad, barY, barW, barH}, kTrackBg);
        canvas.fillRect({slotRect.x + innerPad + 1.0f, barY + 1.0f,
                         std::max(0.0f, (barW - 2.0f) * slot.completionRatio),
                         std::max(1.0f, barH - 2.0f)},
                        kEclipseGold);
        canvas.strokeRect({slotRect.x + innerPad, barY, barW, barH}, 1.0f, kPanelBorder);

        const float badgeGap = std::max(3.0f, 5.0f * layout.uiScale);
        const float badgeW = std::max(16.0f, (badgesTotalW - 3.0f * badgeGap) / 4.0f);
        const float badgeStartX = slotRect.x + slotRect.w - innerPad - badgesTotalW;

        for (size_t c = 0; c < slot.characters.size(); ++c) {
            const CharacterBadge& badge = slot.characters[c];
            const Rect bRect{badgeStartX + static_cast<float>(c) * (badgeW + badgeGap), botY, badgeW, botH};
            const ContextColor accent = accentForCharacter(badge.id);
            if (badge.unlocked) {
                canvas.fillRect(bRect, rgbaHex(0x1E2A4D, 1.0f));
                canvas.strokeRect(bRect, 1.4f, accent);
                const float cIcon = std::min(bRect.h * 0.72f, bRect.w * 0.40f);
                canvas.drawIcon(iconForCharacter(badge.id),
                                {bRect.x + 3.0f, bRect.y + (bRect.h - cIcon) * 0.5f, cIcon, cIcon},
                                kTextPrimary, accent);
                canvas.drawText(badge.shortCode,
                                bRect.x + cIcon + 5.0f,
                                bRect.y + (bRect.h - smallH * 0.85f) * 0.5f,
                                smallH * 0.85f, accent);
            } else {
                canvas.fillRect(bRect, kTrackBg);
                canvas.strokeRect(bRect, 1.0f, rgbaHex(0x232E4D, 0.7f));
                canvas.drawTextCentered(badge.shortCode, bRect, smallH * 0.8f, kTextDim);
            }
        }
    }

    drawPowerFooter(canvas, layout, dimPreset);
}

void renderTransitionBadge(ContextCanvas& canvas,
                           const CompanionLayout& layout,
                           const ContextRoute& route) {
    if (!route.isTransitionOrCutscene || route.phaseLabel.empty()) {
        return;
    }
    const float fontH = std::max(10.0f, 12.0f * layout.uiScale);
    const float pillW = std::max(84.0f, canvas.measureTextWidth(route.phaseLabel, fontH) + 24.0f);
    const float pillH = std::max(22.0f, fontH * 1.75f);
    const Rect pill{
        layout.content.x + layout.content.w - pillW - 14.0f * layout.uiScale,
        layout.content.y + 10.0f * layout.uiScale,
        pillW,
        pillH,
    };
    canvas.fillRect(pill, rgbaHex(0x0C1020, 0.90f));
    canvas.strokeRect(pill, 1.2f, kFluddCyan);
    canvas.drawTextCentered(route.phaseLabel, pill, fontH, kFluddCyan);
}

}  // namespace eclipse_ds
