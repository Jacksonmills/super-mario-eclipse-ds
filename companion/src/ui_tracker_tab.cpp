#include "eclipse_ds/tracker_tab.h"

#include <algorithm>
#include <cmath>

namespace eclipse_ds {

namespace {

void computeViewportShell(const Rect& contentCard,
                          float uiScale,
                          Rect& outHeader,
                          Rect& outViewport,
                          Rect& outTrack) {
    const float pad = std::max(6.0f, 8.0f * uiScale);
    const float headerH = std::clamp(46.0f * uiScale, 34.0f, std::max(34.0f, contentCard.h * 0.26f));
    const float scrollbarW = std::max(5.0f, 6.0f * uiScale);
    const float scrollbarGap = std::max(4.0f, 6.0f * uiScale);

    outHeader = Rect{
        contentCard.x + pad,
        contentCard.y + pad * 0.75f,
        std::max(16.0f, contentCard.w - 2.0f * pad),
        headerH,
    };

    const float viewportY = outHeader.y + outHeader.h + pad * 0.75f;
    const float viewportH = std::max(16.0f, contentCard.y + contentCard.h - pad * 0.75f - viewportY);
    const float viewportW = std::max(16.0f, contentCard.w - 2.0f * pad - scrollbarW - scrollbarGap);

    outViewport = Rect{
        contentCard.x + pad,
        viewportY,
        viewportW,
        viewportH,
    };

    outTrack = Rect{
        outViewport.x + outViewport.w + scrollbarGap,
        outViewport.y,
        scrollbarW,
        outViewport.h,
    };
}

uint16_t countStageShineRows(const TrackerStageProgress& stage, uint16_t slotsPerRow) {
    if (stage.shineSlots.empty() || slotsPerRow == 0) {
        return 0;
    }
    uint16_t normalCount = 0;
    uint16_t tradeCount = 0;
    for (const auto& slot : stage.shineSlots) {
        if (slot.isBlueCoinTrade) {
            ++tradeCount;
        } else {
            ++normalCount;
        }
    }
    uint16_t rows = 0;
    if (normalCount > 0) {
        rows = static_cast<uint16_t>(rows + (normalCount + slotsPerRow - 1u) / slotsPerRow);
    }
    if (tradeCount > 0) {
        rows = static_cast<uint16_t>(rows + (tradeCount + slotsPerRow - 1u) / slotsPerRow);
    }
    return rows;
}

}  // namespace

TrackerTabLayout TrackerTabController::computeLayout(const Rect& contentCard,
                                                     float uiScale,
                                                     const TrackerProgressSnapshot& progress) const {
    TrackerTabLayout layout{};
    computeViewportShell(contentCard, uiScale,
                         layout.headerRect, layout.viewportRect, layout.scrollbarTrackRect);

    const float regionHeaderH = std::max(22.0f, 26.0f * uiScale);
    const float rowGap = std::max(4.0f, 6.0f * uiScale);
    const float regionGap = std::max(6.0f, 9.0f * uiScale);
    const float innerPad = std::max(6.0f, 8.0f * uiScale);
    const float stageTopRowH = std::max(18.0f, 22.0f * uiScale);
    const float slotSize = std::max(12.0f, 15.0f * uiScale);
    const float slotGap = std::max(2.0f, 3.0f * uiScale);
    const float slotRowH = slotSize + std::max(4.0f, 5.0f * uiScale);

    const float availSlotW = std::max(slotSize, layout.viewportRect.w - 2.0f * innerPad - 16.0f * uiScale);
    const uint16_t slotsPerRow = static_cast<uint16_t>(
        std::clamp(static_cast<int>((availSlotW + slotGap) / (slotSize + slotGap)), 8, 24));

    float cursorY = 0.0f;
    for (size_t r = 0; r < progress.regions.size(); ++r) {
        const auto& region = progress.regions[r];
        if (r > 0) {
            cursorY += regionGap;
        }

        TrackerRowLayout hdr{};
        hdr.kind = TrackerRowLayout::Kind::RegionHeader;
        hdr.region = region.region;
        hdr.contentY = cursorY;
        hdr.height = regionHeaderH;
        layout.rows.push_back(hdr);
        cursorY += regionHeaderH + rowGap;

        for (size_t s = 0; s < region.stages.size(); ++s) {
            const auto& stage = region.stages[s];
            const uint16_t shineRows = countStageShineRows(stage, slotsPerRow);
            const float cardH = (shineRows > 0)
                ? (innerPad * 1.4f + stageTopRowH + static_cast<float>(shineRows) * slotRowH + innerPad * 0.4f)
                : (innerPad * 1.4f + stageTopRowH);

            TrackerRowLayout row{};
            row.kind = TrackerRowLayout::Kind::StageCard;
            row.region = region.region;
            row.stageCatalogIndex = stage.catalogIndex;
            row.stageIndexInRegion = s;
            row.isCurrentStage = stage.isCurrentStage;
            row.contentY = cursorY;
            row.height = cardH;
            row.shineSlotsPerRow = slotsPerRow;
            row.shineRowCount = shineRows;
            layout.rows.push_back(row);
            cursorY += cardH + rowGap;
        }
    }

    layout.totalContentHeight = std::max(0.0f, cursorY);
    layout.maxScrollY = std::max(0.0f, layout.totalContentHeight - layout.viewportRect.h);

    const float clampedScroll = std::clamp(scrollY_, 0.0f, layout.maxScrollY);
    if (layout.totalContentHeight <= layout.viewportRect.h + 0.5f) {
        layout.scrollbarThumbRect = layout.scrollbarTrackRect;
    } else {
        const float ratio = layout.viewportRect.h / layout.totalContentHeight;
        const float thumbH = std::clamp(layout.scrollbarTrackRect.h * ratio,
                                        std::min(layout.scrollbarTrackRect.h, 18.0f * uiScale),
                                        layout.scrollbarTrackRect.h);
        const float frac = (layout.maxScrollY > 0.0f) ? (clampedScroll / layout.maxScrollY) : 0.0f;
        const float thumbY = layout.scrollbarTrackRect.y + (layout.scrollbarTrackRect.h - thumbH) * frac;
        layout.scrollbarThumbRect = Rect{
            layout.scrollbarTrackRect.x,
            thumbY,
            layout.scrollbarTrackRect.w,
            thumbH,
        };
    }

    return layout;
}

void TrackerTabController::onTabActivated(const CompanionSnapshot& snap,
                                          const Rect& contentCard,
                                          float uiScale) {
    dragging_ = false;
    pendingAutoScroll_ = true;
    syncSnapshot(snap, contentCard, uiScale);
}

void TrackerTabController::syncSnapshot(const CompanionSnapshot& snap,
                                        const Rect& contentCard,
                                        float uiScale) {
    const TrackerProgressSnapshot progress = buildTrackerProgress(snap);
    const TrackerTabLayout layout = computeLayout(contentCard, uiScale, progress);

    const bool stageChanged = (progress.currentStageCatalogIndex >= 0 &&
                               progress.currentStageCatalogIndex != lastAutoScrolledStage_);
    if (!dragging_ && (pendingAutoScroll_ || stageChanged)) {
        if (progress.currentStageCatalogIndex >= 0) {
            scrollToStage(layout, progress.currentStageCatalogIndex);
            lastAutoScrolledStage_ = progress.currentStageCatalogIndex;
        } else {
            setScrollY(scrollY_, layout.maxScrollY);
        }
        pendingAutoScroll_ = false;
    } else {
        setScrollY(scrollY_, layout.maxScrollY);
    }
}

bool TrackerTabController::onPointerDown(const Rect& contentCard, float uiScale, float x, float y) {
    Rect header{};
    Rect viewport{};
    Rect track{};
    computeViewportShell(contentCard, uiScale, header, viewport, track);
    if (!viewport.contains(x, y)) {
        dragging_ = false;
        return false;
    }
    dragging_ = true;
    lastDragY_ = y;
    pendingAutoScroll_ = false;
    return true;
}

bool TrackerTabController::onPointerMove(const Rect& contentCard,
                                         float uiScale,
                                         float x,
                                         float y,
                                         const TrackerProgressSnapshot& progress) {
    (void)x;
    if (!dragging_) {
        return false;
    }
    const float dy = y - lastDragY_;
    lastDragY_ = y;
    const TrackerTabLayout layout = computeLayout(contentCard, uiScale, progress);
    // Natural touch drag: dragging finger up (dy < 0) scrolls down (increases scrollY_).
    setScrollY(scrollY_ - dy, layout.maxScrollY);
    return true;
}

void TrackerTabController::onPointerUp() {
    dragging_ = false;
}

bool TrackerTabController::onScrollWheel(const Rect& contentCard,
                                         float uiScale,
                                         float deltaY,
                                         const TrackerProgressSnapshot& progress) {
    if (std::fabs(deltaY) < 1e-4f) {
        return false;
    }
    const TrackerTabLayout layout = computeLayout(contentCard, uiScale, progress);
    const float step = std::max(28.0f, 44.0f * uiScale);
    pendingAutoScroll_ = false;
    // SDL mouse wheel convention: negative deltaY scrolls down toward later regions.
    setScrollY(scrollY_ - deltaY * step, layout.maxScrollY);
    return true;
}

void TrackerTabController::setScrollY(float y, float maxScrollY) {
    const float upper = std::max(0.0f, maxScrollY);
    scrollY_ = std::clamp(y, 0.0f, upper);
}

bool TrackerTabController::isCurrentStageVisible(const TrackerTabLayout& layout) const {
    for (const auto& row : layout.rows) {
        if (row.kind == TrackerRowLayout::Kind::StageCard && row.isCurrentStage) {
            const float topInView = row.contentY - scrollY_;
            const float bottomInView = topInView + row.height;
            return bottomInView > 0.0f && topInView < layout.viewportRect.h;
        }
    }
    return false;
}

void TrackerTabController::scrollToStage(const TrackerTabLayout& layout, int stageCatalogIndex) {
    for (const auto& row : layout.rows) {
        if (row.kind == TrackerRowLayout::Kind::StageCard &&
            row.stageCatalogIndex == stageCatalogIndex) {
            const float desiredY = row.contentY + row.height * 0.5f - layout.viewportRect.h * 0.5f;
            setScrollY(desiredY, layout.maxScrollY);
            return;
        }
    }
    setScrollY(scrollY_, layout.maxScrollY);
}

}  // namespace eclipse_ds
