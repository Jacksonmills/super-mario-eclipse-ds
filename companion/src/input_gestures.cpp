#include "eclipse_ds/map_tab.h"

#include <algorithm>
#include <cmath>

namespace eclipse_ds {

void MapGestureTracker::reset() {
    for (auto& s : slots_) {
        s = PointerSlot{};
    }
    dragged_ = false;
    pinched_ = false;
    lastPinchDist_ = 0.0f;
    lastPinchMidX_ = 0.0f;
    lastPinchMidY_ = 0.0f;
}

int MapGestureTracker::activePointerCount() const {
    int n = 0;
    for (const auto& s : slots_) {
        if (s.active) ++n;
    }
    return n;
}

MapGestureOutput MapGestureTracker::onPointer(int32_t pointerId,
                                              PointerAction action,
                                              float x,
                                              float y) {
    MapGestureOutput out{};

    auto findSlot = [&](int32_t id) -> int {
        for (int i = 0; i < 2; ++i) {
            if (slots_[static_cast<size_t>(i)].active && slots_[static_cast<size_t>(i)].id == id) {
                return i;
            }
        }
        return -1;
    };

    if (action == PointerAction::Cancel) {
        reset();
        out.consumed = true;
        return out;
    }

    if (action == PointerAction::Down) {
        int idx = findSlot(pointerId);
        if (idx < 0) {
            for (int i = 0; i < 2; ++i) {
                if (!slots_[static_cast<size_t>(i)].active) {
                    idx = i;
                    break;
                }
            }
        }
        if (idx < 0) {
            return out;
        }

        const int prevActive = activePointerCount();
        PointerSlot& s = slots_[static_cast<size_t>(idx)];
        s.active = true;
        s.id = pointerId;
        s.startX = x;
        s.startY = y;
        s.x = x;
        s.y = y;

        if (prevActive == 0) {
            dragged_ = false;
            pinched_ = false;
        }
        if (activePointerCount() == 2) {
            pinched_ = true;
            dragged_ = true;
            lastPinchDist_ = std::hypot(slots_[1].x - slots_[0].x, slots_[1].y - slots_[0].y);
            lastPinchMidX_ = 0.5f * (slots_[0].x + slots_[1].x);
            lastPinchMidY_ = 0.5f * (slots_[0].y + slots_[1].y);
        }
        out.consumed = true;
        return out;
    }

    if (action == PointerAction::Move) {
        const int idx = findSlot(pointerId);
        if (idx < 0) {
            return out;
        }

        PointerSlot& s = slots_[static_cast<size_t>(idx)];
        const float prevX = s.x;
        const float prevY = s.y;
        s.x = x;
        s.y = y;

        if (activePointerCount() == 2) {
            const float newDist = std::hypot(slots_[1].x - slots_[0].x, slots_[1].y - slots_[0].y);
            const float newMidX = 0.5f * (slots_[0].x + slots_[1].x);
            const float newMidY = 0.5f * (slots_[0].y + slots_[1].y);
            if (lastPinchDist_ > 4.0f && newDist > 4.0f) {
                out.isPinch = true;
                out.pinchScale = std::clamp(newDist / lastPinchDist_, 0.5f, 2.0f);
                out.pinchCenterX = newMidX;
                out.pinchCenterY = newMidY;
            }
            const float midDx = newMidX - lastPinchMidX_;
            const float midDy = newMidY - lastPinchMidY_;
            if (std::hypot(midDx, midDy) > 0.01f) {
                out.isPan = true;
                out.panDx = midDx;
                out.panDy = midDy;
            }
            lastPinchDist_ = newDist;
            lastPinchMidX_ = newMidX;
            lastPinchMidY_ = newMidY;
            pinched_ = true;
            dragged_ = true;
            out.consumed = true;
            return out;
        }

        // Single active pointer: check slop before initiating drag-pan.
        if (!dragged_) {
            const float totalDist = std::hypot(s.x - s.startX, s.y - s.startY);
            if (totalDist >= kTapSlopPx) {
                dragged_ = true;
                out.isPan = true;
                out.panDx = s.x - s.startX;
                out.panDy = s.y - s.startY;
                out.consumed = true;
            }
        } else {
            out.isPan = true;
            out.panDx = s.x - prevX;
            out.panDy = s.y - prevY;
            out.consumed = true;
        }
        return out;
    }

    if (action == PointerAction::Up) {
        const int idx = findSlot(pointerId);
        if (idx < 0) {
            return out;
        }

        const int beforeCount = activePointerCount();
        slots_[static_cast<size_t>(idx)] = PointerSlot{};

        if (beforeCount == 1) {
            if (!dragged_ && !pinched_) {
                out.isTap = true;
                out.tapX = x;
                out.tapY = y;
            }
            dragged_ = false;
            pinched_ = false;
            lastPinchDist_ = 0.0f;
        } else if (activePointerCount() == 1) {
            // Transitioning from 2 fingers back to 1: keep dragged_ true so lifting
            // the remaining finger does not trigger an accidental tap.
            for (auto& remaining : slots_) {
                if (remaining.active) {
                    remaining.startX = remaining.x;
                    remaining.startY = remaining.y;
                }
            }
            lastPinchDist_ = 0.0f;
        }
        out.consumed = true;
        return out;
    }

    return out;
}

MapGestureOutput MapGestureTracker::onWheel(float x, float y, float wheelDeltaY) {
    MapGestureOutput out{};
    if (!std::isfinite(wheelDeltaY) || std::fabs(wheelDeltaY) < 1e-4f) {
        return out;
    }
    // Smooth exponential zoom per scroll notch (~1.18x per notch).
    const float clamped = std::clamp(wheelDeltaY, -5.0f, 5.0f);
    out.consumed = true;
    out.isPinch = true;
    out.pinchScale = std::pow(1.18f, clamped);
    out.pinchCenterX = x;
    out.pinchCenterY = y;
    return out;
}

}  // namespace eclipse_ds
