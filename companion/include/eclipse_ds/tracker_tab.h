#ifndef ECLIPSE_DS_TRACKER_TAB_H
#define ECLIPSE_DS_TRACKER_TAB_H

#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/tracker_data.h"

#include <cstdint>
#include <vector>

namespace eclipse_ds {

struct TrackerRowLayout {
    enum class Kind : uint8_t {
        RegionHeader = 0,
        StageCard = 1,
    };

    Kind kind = Kind::RegionHeader;
    TrackerRegionId region = TrackerRegionId::IsleDelfino;
    int stageCatalogIndex = -1;
    size_t stageIndexInRegion = 0;
    bool isCurrentStage = false;
    float contentY = 0.0f;  // Offset in virtual content coordinates starting at 0
    float height = 0.0f;
    uint16_t shineSlotsPerRow = 11;
    uint16_t shineRowCount = 0;
};

struct TrackerTabLayout {
    Rect headerRect{};
    Rect viewportRect{};
    Rect scrollbarTrackRect{};
    Rect scrollbarThumbRect{};
    float totalContentHeight = 0.0f;
    float maxScrollY = 0.0f;
    std::vector<TrackerRowLayout> rows;
};

class TrackerTabController {
public:
    // Computes deterministic non-overlapping layout for the Tracker tab inside contentCard.
    TrackerTabLayout computeLayout(const Rect& contentCard,
                                   float uiScale,
                                   const TrackerProgressSnapshot& progress) const;

    // Call whenever the user switches to the Tracker tab; highlights & scrolls to current stage.
    void onTabActivated(const CompanionSnapshot& snap, const Rect& contentCard, float uiScale);

    // Call each frame while on the Tracker tab; auto-scrolls when pending or stage changes,
    // while preserving the player's manual scroll position during normal viewing.
    void syncSnapshot(const CompanionSnapshot& snap, const Rect& contentCard, float uiScale);

    // Touch / pointer drag scrolling inside viewportRect.
    bool onPointerDown(const Rect& contentCard, float uiScale, float x, float y);
    bool onPointerMove(const Rect& contentCard,
                       float uiScale,
                       float x,
                       float y,
                       const TrackerProgressSnapshot& progress);
    void onPointerUp();

    // Desktop scroll wheel support (SDL convention: negative deltaY scrolls down).
    bool onScrollWheel(const Rect& contentCard,
                       float uiScale,
                       float deltaY,
                       const TrackerProgressSnapshot& progress);

    void setScrollY(float y, float maxScrollY);
    float scrollY() const { return scrollY_; }
    bool isDragging() const { return dragging_; }

    // Returns true if the highlighted current stage row is visible within viewportRect.
    bool isCurrentStageVisible(const TrackerTabLayout& layout) const;

private:
    void scrollToStage(const TrackerTabLayout& layout, int stageCatalogIndex);

    float scrollY_ = 0.0f;
    bool dragging_ = false;
    float lastDragY_ = 0.0f;
    bool pendingAutoScroll_ = true;
    int lastAutoScrolledStage_ = -1;
};

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_TRACKER_TAB_H
