package dev.eclipseds.android;

import java.util.ArrayList;
import java.util.List;

/**
 * Pure-Java display selection resolver for dual-screen Android handhelds.
 * Auto-detects the AYN Thor's secondary display by default, pairs with the
 * opposite panel on bottom-primary devices (Retroid Dual Screen / AYANEO
 * Pocket DS), and degrades gracefully to single-screen mode.
 */
public final class DisplayResolver {
    public static final int NO_DISPLAY = -1;
    public static final int DEFAULT_DISPLAY_ID = 0;

    public static final class DisplayInfo {
        public final int displayId;
        public final String name;
        public final int width;
        public final int height;
        public final boolean isDefault;
        public final boolean isPresentation;
        public final boolean valid;

        public DisplayInfo(int displayId, String name, int width, int height,
                           boolean isDefault, boolean isPresentation, boolean valid) {
            this.displayId = displayId;
            this.name = name == null ? "" : name;
            this.width = width;
            this.height = height;
            this.isDefault = isDefault;
            this.isPresentation = isPresentation;
            this.valid = valid;
        }
    }

    public static final class Resolution {
        public final int gameDisplayId;
        public final int companionDisplayId;
        public final boolean dualScreenActive;
        public final boolean swapped;
        public final String reason;

        public Resolution(int gameDisplayId, int companionDisplayId,
                          boolean dualScreenActive, boolean swapped, String reason) {
            this.gameDisplayId = gameDisplayId;
            this.companionDisplayId = companionDisplayId;
            this.dualScreenActive = dualScreenActive;
            this.swapped = swapped;
            this.reason = reason == null ? "" : reason;
        }
    }

    private DisplayResolver() {}

    public static Resolution resolveForLaunch(List<DisplayInfo> displays, ScreenSetupStore.Config config) {
        ScreenSetupStore.Config effective = config == null ? ScreenSetupStore.Config.defaults() : config;
        List<DisplayInfo> valid = filterValid(displays);
        if (valid.isEmpty()) {
            return new Resolution(DEFAULT_DISPLAY_ID, NO_DISPLAY, false, false, "no-displays");
        }
        DisplayInfo primary = pickDefault(valid);
        if (valid.size() < 2) {
            return new Resolution(primary.displayId, NO_DISPLAY, false, false, "single-screen");
        }
        DisplayInfo secondary = pickSecondary(valid, primary.displayId);
        if (secondary == null) {
            return new Resolution(primary.displayId, NO_DISPLAY, false, false, "single-screen");
        }
        if (effective.mode == ScreenSetupStore.Mode.EXPLICIT) {
            DisplayInfo game = effective.explicitGameDisplayId >= 0
                ? findById(valid, effective.explicitGameDisplayId) : primary;
            if (game == null) game = primary;
            DisplayInfo companion = effective.explicitCompanionDisplayId >= 0
                ? findById(valid, effective.explicitCompanionDisplayId) : null;
            if (companion == null || companion.displayId == game.displayId) {
                return new Resolution(game.displayId, NO_DISPLAY, false, false, "explicit-single-screen");
            }
            return new Resolution(game.displayId, companion.displayId, true, false, "explicit");
        }
        if (effective.mode == ScreenSetupStore.Mode.SWAP) {
            return new Resolution(secondary.displayId, primary.displayId, true, true, "swap");
        }
        return new Resolution(primary.displayId, secondary.displayId, true, false, "auto");
    }

    public static Resolution resolveForRunningHost(List<DisplayInfo> displays,
                                                   ScreenSetupStore.Config config,
                                                   int hostDisplayId) {
        ScreenSetupStore.Config effective = config == null ? ScreenSetupStore.Config.defaults() : config;
        List<DisplayInfo> valid = filterValid(displays);
        if (valid.isEmpty()) {
            int fallbackHost = hostDisplayId >= 0 ? hostDisplayId : DEFAULT_DISPLAY_ID;
            return new Resolution(fallbackHost, NO_DISPLAY, false, false, "no-displays");
        }
        DisplayInfo host = findById(valid, hostDisplayId);
        if (host == null) host = pickDefault(valid);
        if (valid.size() < 2) {
            return new Resolution(host.displayId, NO_DISPLAY, false, false, "single-screen");
        }
        if (effective.mode == ScreenSetupStore.Mode.EXPLICIT) {
            DisplayInfo companion = effective.explicitCompanionDisplayId >= 0
                ? findById(valid, effective.explicitCompanionDisplayId) : null;
            if (companion == null || companion.displayId == host.displayId) {
                return new Resolution(host.displayId, NO_DISPLAY, false, false, "explicit-single-screen");
            }
            return new Resolution(host.displayId, companion.displayId, true, false, "explicit");
        }
        DisplayInfo companion = pickSecondary(valid, host.displayId);
        if (companion == null) {
            return new Resolution(host.displayId, NO_DISPLAY, false, false, "single-screen");
        }
        if (effective.mode == ScreenSetupStore.Mode.SWAP) {
            DisplayInfo autoPrimary = pickDefault(valid);
            boolean swapped = host.displayId != autoPrimary.displayId;
            return new Resolution(host.displayId, companion.displayId, true, swapped, swapped ? "swap" : "swap-host-fallback");
        }
        return new Resolution(host.displayId, companion.displayId, true, false, "auto");
    }

    private static List<DisplayInfo> filterValid(List<DisplayInfo> displays) {
        List<DisplayInfo> out = new ArrayList<>();
        if (displays != null) {
            for (DisplayInfo d : displays) {
                if (d != null && d.valid) out.add(d);
            }
        }
        return out;
    }

    private static DisplayInfo findById(List<DisplayInfo> displays, int id) {
        for (DisplayInfo d : displays) {
            if (d.displayId == id) return d;
        }
        return null;
    }

    private static DisplayInfo pickDefault(List<DisplayInfo> valid) {
        for (DisplayInfo d : valid) {
            if (d.isDefault || d.displayId == DEFAULT_DISPLAY_ID) return d;
        }
        return valid.get(0);
    }

    private static DisplayInfo pickSecondary(List<DisplayInfo> valid, int excludeDisplayId) {
        DisplayInfo bestPresentation = null;
        DisplayInfo bestOther = null;
        for (DisplayInfo d : valid) {
            if (d.displayId == excludeDisplayId) continue;
            if (d.isPresentation) {
                if (bestPresentation == null || d.displayId < bestPresentation.displayId) {
                    bestPresentation = d;
                }
            } else {
                if (bestOther == null || d.displayId < bestOther.displayId) {
                    bestOther = d;
                }
            }
        }
        return bestPresentation != null ? bestPresentation : bestOther;
    }
}
