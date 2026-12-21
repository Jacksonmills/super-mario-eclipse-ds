package dev.eclipseds.android;

import java.io.File;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/** Pure-host unit tests for DisplayResolver and ScreenSetupStore (no Android SDK). */
public final class ScreenSetupTest {
    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    private static void checkEquals(int expected, int actual, String message) {
        if (expected != actual) {
            throw new AssertionError(message + " (expected " + expected + ", got " + actual + ")");
        }
    }

    private static void checkEquals(Object expected, Object actual, String message) {
        if (expected == null ? actual != null : !expected.equals(actual)) {
            throw new AssertionError(message + " (expected " + expected + ", got " + actual + ")");
        }
    }

    public static void main(String[] args) throws Exception {
        testAynThorAutoDetection();
        testRetroidAyaneoBottomPrimaryAutoDetection();
        testSwapScreensOverride();
        testExplicitDisplayAssignment();
        testMissingDisplaySingleScreenFallback();
        testHotUnplugAndReconnectFallback();
        testPersistenceRoundTripsAndResilience();
        System.out.println("PASS: ScreenSetupTest");
    }

    private static void testAynThorAutoDetection() {
        List<DisplayResolver.DisplayInfo> thorDisplays = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Built-in Top AMOLED", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "AYN Thor Bottom 3.92", 1240, 1080, false, true, true)
        );
        ScreenSetupStore.Config config = ScreenSetupStore.Config.defaults();

        DisplayResolver.Resolution launch = DisplayResolver.resolveForLaunch(thorDisplays, config);
        check(launch.dualScreenActive, "AYN Thor should resolve to dual-screen mode");
        checkEquals(0, launch.gameDisplayId, "AYN Thor primary game display should be top display 0");
        checkEquals(1, launch.companionDisplayId, "AYN Thor companion display should be bottom display 1");
        check(!launch.swapped, "AYN Thor AUTO mode should not be flagged as swapped");

        DisplayResolver.Resolution host = DisplayResolver.resolveForRunningHost(thorDisplays, config, 0);
        check(host.dualScreenActive, "Running on Thor host 0 should keep dual-screen active");
        checkEquals(0, host.gameDisplayId, "Host display 0 should remain game display");
        checkEquals(1, host.companionDisplayId, "Host display 0 should open companion on display 1");
    }

    private static void testRetroidAyaneoBottomPrimaryAutoDetection() {
        // Bottom-primary handheld where display 0 is the built-in lower panel and display 1 is top.
        List<DisplayResolver.DisplayInfo> pocketDsDisplays = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Built-in Lower 4:3", 1024, 768, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Upper 16:9 Panel", 1920, 1080, false, true, true)
        );
        ScreenSetupStore.Config config = ScreenSetupStore.Config.defaults();

        // In AUTO mode when launching from default display, display 0 is primary and display 1 is secondary.
        DisplayResolver.Resolution launch = DisplayResolver.resolveForLaunch(pocketDsDisplays, config);
        check(launch.dualScreenActive, "Bottom-primary handheld should still detect both displays");
        checkEquals(0, launch.gameDisplayId, "AUTO launch defaults to default display 0");
        checkEquals(1, launch.companionDisplayId, "AUTO launch pairs secondary display 1");

        // When the user launches the game directly on upper display 1, AUTO pairs lower display 0
        // even though Android omits DEFAULT_DISPLAY (0) from DISPLAY_CATEGORY_PRESENTATION.
        DisplayResolver.Resolution hostedOnTop = DisplayResolver.resolveForRunningHost(pocketDsDisplays, config, 1);
        check(hostedOnTop.dualScreenActive, "Hosting game on display 1 should detect lower display 0 as companion");
        checkEquals(1, hostedOnTop.gameDisplayId, "Game display should match host display 1");
        checkEquals(0, hostedOnTop.companionDisplayId, "Companion display should pair with default display 0");
    }

    private static void testSwapScreensOverride() {
        List<DisplayResolver.DisplayInfo> retroidDisplays = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Retroid Built-in Bottom", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Retroid Dual Screen Top", 1920, 1080, false, true, true)
        );
        ScreenSetupStore.Config swapped = new ScreenSetupStore.Config(
            ScreenSetupStore.Mode.SWAP, DisplayResolver.NO_DISPLAY, DisplayResolver.NO_DISPLAY, true);

        DisplayResolver.Resolution launch = DisplayResolver.resolveForLaunch(retroidDisplays, swapped);
        check(launch.dualScreenActive, "SWAP mode with 2 displays should remain dual-screen");
        check(launch.swapped, "SWAP mode should report swapped=true");
        checkEquals(1, launch.gameDisplayId, "SWAP launch should assign game to top display 1");
        checkEquals(0, launch.companionDisplayId, "SWAP launch should assign companion to bottom display 0");

        // When ActivityOptions.setLaunchDisplayId(1) succeeds:
        DisplayResolver.Resolution hostOn1 = DisplayResolver.resolveForRunningHost(retroidDisplays, swapped, 1);
        check(hostOn1.dualScreenActive, "SWAP running on display 1 should enable dual-screen");
        checkEquals(1, hostOn1.gameDisplayId, "SWAP host on 1 keeps game on 1");
        checkEquals(0, hostOn1.companionDisplayId, "SWAP host on 1 opens companion on 0");
        check(hostOn1.swapped, "SWAP host on 1 should report swapped=true");

        // If an OEM window manager keeps GameActivity on display 0, companion must NEVER overlap display 0:
        DisplayResolver.Resolution hostStuckOn0 = DisplayResolver.resolveForRunningHost(retroidDisplays, swapped, 0);
        check(hostStuckOn0.dualScreenActive, "OEM fallback on display 0 should still use other display");
        checkEquals(0, hostStuckOn0.gameDisplayId, "Actual host display 0 stays game display");
        checkEquals(1, hostStuckOn0.companionDisplayId, "Companion must never overlap host display 0");
    }

    private static void testExplicitDisplayAssignment() {
        List<DisplayResolver.DisplayInfo> threeDisplays = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Internal Primary", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Built-in Bottom", 1240, 1080, false, true, true),
            new DisplayResolver.DisplayInfo(2, "External HDMI TV", 3840, 2160, false, true, true)
        );

        // AUTO should still prefer the lowest presentation display (built-in bottom #1).
        DisplayResolver.Resolution autoRes = DisplayResolver.resolveForLaunch(
            threeDisplays, ScreenSetupStore.Config.defaults());
        check(autoRes.dualScreenActive, "AUTO with 3 displays should be dual-screen");
        checkEquals(0, autoRes.gameDisplayId, "AUTO should keep display 0 for game");
        checkEquals(1, autoRes.companionDisplayId, "AUTO should pick display 1 before external display 2");

        // EXPLICIT: Game on HDMI #2, Companion on built-in bottom #1.
        ScreenSetupStore.Config explicit = new ScreenSetupStore.Config(
            ScreenSetupStore.Mode.EXPLICIT, 2, 1, true);
        DisplayResolver.Resolution launch = DisplayResolver.resolveForLaunch(threeDisplays, explicit);
        check(launch.dualScreenActive, "EXPLICIT with valid distinct displays should be dual-screen");
        checkEquals(2, launch.gameDisplayId, "EXPLICIT launch should use assigned game display 2");
        checkEquals(1, launch.companionDisplayId, "EXPLICIT launch should use assigned companion display 1");

        DisplayResolver.Resolution hostOn2 = DisplayResolver.resolveForRunningHost(threeDisplays, explicit, 2);
        check(hostOn2.dualScreenActive, "EXPLICIT running on display 2 should open companion on 1");
        checkEquals(2, hostOn2.gameDisplayId, "Host display 2 stays game display");
        checkEquals(1, hostOn2.companionDisplayId, "Explicit companion display 1 should be chosen");

        // EXPLICIT with same ID for both must NEVER overlap: falls back cleanly to single-screen.
        ScreenSetupStore.Config overlapping = new ScreenSetupStore.Config(
            ScreenSetupStore.Mode.EXPLICIT, 1, 1, true);
        DisplayResolver.Resolution noOverlap = DisplayResolver.resolveForLaunch(threeDisplays, overlapping);
        check(!noOverlap.dualScreenActive, "Overlapping explicit IDs must fall back to single-screen");
        checkEquals(1, noOverlap.gameDisplayId, "Overlapping explicit keeps game display 1");
        checkEquals(DisplayResolver.NO_DISPLAY, noOverlap.companionDisplayId, "Overlapping companion disabled");

        // EXPLICIT with NO_DISPLAY for companion intentionally runs single-screen.
        ScreenSetupStore.Config singleExplicit = new ScreenSetupStore.Config(
            ScreenSetupStore.Mode.EXPLICIT, 0, DisplayResolver.NO_DISPLAY, false);
        DisplayResolver.Resolution singleRes = DisplayResolver.resolveForRunningHost(threeDisplays, singleExplicit, 0);
        check(!singleRes.dualScreenActive, "EXPLICIT companion=NO_DISPLAY should disable companion");
        checkEquals(DisplayResolver.NO_DISPLAY, singleRes.companionDisplayId, "Companion should be NO_DISPLAY");
    }

    private static void testMissingDisplaySingleScreenFallback() {
        List<DisplayResolver.DisplayInfo> singleDisplay = Collections.singletonList(
            new DisplayResolver.DisplayInfo(0, "Phone OLED", 2400, 1080, true, false, true)
        );
        for (ScreenSetupStore.Mode mode : ScreenSetupStore.Mode.values()) {
            ScreenSetupStore.Config cfg = new ScreenSetupStore.Config(mode, 0, 1, true);
            DisplayResolver.Resolution launch = DisplayResolver.resolveForLaunch(singleDisplay, cfg);
            check(!launch.dualScreenActive, "Single display (" + mode + ") launch must be single-screen");
            checkEquals(0, launch.gameDisplayId, "Single display (" + mode + ") keeps display 0");
            checkEquals(DisplayResolver.NO_DISPLAY, launch.companionDisplayId, "Single display (" + mode + ") has no companion");

            DisplayResolver.Resolution host = DisplayResolver.resolveForRunningHost(singleDisplay, cfg, 0);
            check(!host.dualScreenActive, "Single display (" + mode + ") host must be single-screen");
            checkEquals(DisplayResolver.NO_DISPLAY, host.companionDisplayId, "Single display (" + mode + ") host has no companion");
        }

        // Secondary display powered off / invalid (valid = false):
        List<DisplayResolver.DisplayInfo> secondOff = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Thor Top", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Thor Bottom (OFF)", 1240, 1080, false, true, false)
        );
        DisplayResolver.Resolution offRes = DisplayResolver.resolveForRunningHost(
            secondOff, ScreenSetupStore.Config.defaults(), 0);
        check(!offRes.dualScreenActive, "Disabled/invalid secondary display must trigger single-screen fallback");
        checkEquals(DisplayResolver.NO_DISPLAY, offRes.companionDisplayId, "No companion when secondary display is invalid");

        // Explicit companion ID disconnected (display 2 unplugged, only 0 and 1 remain):
        List<DisplayResolver.DisplayInfo> twoDisplays = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Internal", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Bottom", 1240, 1080, false, true, true)
        );
        ScreenSetupStore.Config explicitMissing = new ScreenSetupStore.Config(
            ScreenSetupStore.Mode.EXPLICIT, 0, 2, true);
        DisplayResolver.Resolution missingRes = DisplayResolver.resolveForRunningHost(twoDisplays, explicitMissing, 0);
        check(!missingRes.dualScreenActive, "Disconnected explicit companion display must fall back to single-screen");
        checkEquals(DisplayResolver.NO_DISPLAY, missingRes.companionDisplayId, "Missing explicit companion must be NO_DISPLAY");

        // Empty display list must never throw:
        DisplayResolver.Resolution emptyRes = DisplayResolver.resolveForLaunch(
            Collections.emptyList(), ScreenSetupStore.Config.defaults());
        check(!emptyRes.dualScreenActive, "Empty display list must resolve to single-screen");
        checkEquals(DisplayResolver.DEFAULT_DISPLAY_ID, emptyRes.gameDisplayId, "Empty list defaults to display 0");
        checkEquals(DisplayResolver.NO_DISPLAY, emptyRes.companionDisplayId, "Empty list has no companion");
    }

    private static void testHotUnplugAndReconnectFallback() {
        ScreenSetupStore.Config autoCfg = ScreenSetupStore.Config.defaults();

        // 1. Dual-screen active on AYN Thor (display 0 + display 1).
        List<DisplayResolver.DisplayInfo> initial = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Thor Top", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(1, "Thor Bottom", 1240, 1080, false, true, true)
        );
        DisplayResolver.Resolution before = DisplayResolver.resolveForRunningHost(initial, autoCfg, 0);
        check(before.dualScreenActive, "Dual-screen should start active");
        checkEquals(1, before.companionDisplayId, "Initial companion should be display 1");

        // 2. Secondary display disconnects mid-session -> single-screen fallback.
        List<DisplayResolver.DisplayInfo> disconnected = Collections.singletonList(
            new DisplayResolver.DisplayInfo(0, "Thor Top", 1920, 1080, true, false, true)
        );
        DisplayResolver.Resolution duringDisconnect = DisplayResolver.resolveForRunningHost(disconnected, autoCfg, 0);
        check(!duringDisconnect.dualScreenActive, "Mid-session disconnect must fall back to single-screen");
        checkEquals(DisplayResolver.NO_DISPLAY, duringDisconnect.companionDisplayId, "Companion disabled on disconnect");

        // 3. Secondary display reconnects with a newly allocated Android display ID (#3).
        List<DisplayResolver.DisplayInfo> reconnected = Arrays.asList(
            new DisplayResolver.DisplayInfo(0, "Thor Top", 1920, 1080, true, false, true),
            new DisplayResolver.DisplayInfo(3, "Thor Bottom", 1240, 1080, false, true, true)
        );
        DisplayResolver.Resolution after = DisplayResolver.resolveForRunningHost(reconnected, autoCfg, 0);
        check(after.dualScreenActive, "Reconnected secondary display should re-enable dual-screen");
        checkEquals(3, after.companionDisplayId, "AUTO mode should pick newly allocated display ID #3");
    }

    private static void testPersistenceRoundTripsAndResilience() throws Exception {
        File tmpDir = Files.createTempDirectory("screen-setup-test").toFile();
        File cfgFile = new File(tmpDir, ScreenSetupStore.FILE_NAME);
        try {
            // Missing file returns clean defaults.
            ScreenSetupStore.Config missing = ScreenSetupStore.load(cfgFile);
            checkEquals(ScreenSetupStore.Mode.AUTO, missing.mode, "Missing file defaults to AUTO");
            checkEquals(DisplayResolver.NO_DISPLAY, missing.explicitGameDisplayId, "Missing file game ID unset");
            checkEquals(DisplayResolver.NO_DISPLAY, missing.explicitCompanionDisplayId, "Missing file companion ID unset");
            check(missing.cleanTopHud, "Missing file defaults to Clean Top HUD enabled");

            // SWAP round-trip on disk.
            ScreenSetupStore.Config swap = new ScreenSetupStore.Config(
                ScreenSetupStore.Mode.SWAP, DisplayResolver.NO_DISPLAY, DisplayResolver.NO_DISPLAY, true);
            ScreenSetupStore.save(cfgFile, swap);
            ScreenSetupStore.Config loadedSwap = ScreenSetupStore.load(cfgFile);
            checkEquals(ScreenSetupStore.Mode.SWAP, loadedSwap.mode, "Saved SWAP mode should persist");
            check(loadedSwap.cleanTopHud, "Saved cleanTopHud=true should persist");

            // Atomic overwrite with EXPLICIT config & cleanTopHud=false.
            ScreenSetupStore.Config explicit = new ScreenSetupStore.Config(
                ScreenSetupStore.Mode.EXPLICIT, 1, 0, false);
            ScreenSetupStore.save(cfgFile, explicit);
            ScreenSetupStore.Config loadedExplicit = ScreenSetupStore.load(cfgFile);
            checkEquals(ScreenSetupStore.Mode.EXPLICIT, loadedExplicit.mode, "Overwritten EXPLICIT mode should persist");
            checkEquals(1, loadedExplicit.explicitGameDisplayId, "Saved explicit game ID should persist");
            checkEquals(0, loadedExplicit.explicitCompanionDisplayId, "Saved explicit companion ID should persist");
            check(!loadedExplicit.cleanTopHud, "Saved cleanTopHud=false should persist");

            // Corrupt/unknown file content falls back safely to defaults without throwing.
            ScreenSetupStore.Config corrupt = ScreenSetupStore.parse(
                "mode=bogus_mode\nexplicit_game=notanint\nexplicit_companion=-999\nclean_top_hud=maybe\n# comment\n");
            checkEquals(ScreenSetupStore.Mode.AUTO, corrupt.mode, "Unknown mode falls back to AUTO");
            checkEquals(DisplayResolver.NO_DISPLAY, corrupt.explicitGameDisplayId, "Corrupt game ID falls back to NO_DISPLAY");
            checkEquals(DisplayResolver.NO_DISPLAY, corrupt.explicitCompanionDisplayId, "Negative companion ID normalizes to NO_DISPLAY");
            check(corrupt.cleanTopHud, "Unrecognized boolean falls back to default true");

            // Null/empty text also parses cleanly to defaults.
            ScreenSetupStore.Config emptyParsed = ScreenSetupStore.parse("");
            checkEquals(ScreenSetupStore.Mode.AUTO, emptyParsed.mode, "Empty string parses to AUTO");

            // Companion eclipse_ds.cfg top_hud_mode bidirectional sync preserves unrelated keys.
            File companionCfg = new File(tmpDir, "eclipse_ds.cfg");
            check(ScreenSetupStore.readCompanionTopHudClean(companionCfg) == null,
                "Missing companion config returns null top_hud_mode");
            Files.write(companionCfg.toPath(),
                ("# header\nother_key = 42\ntop_hud_mode = classic\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
            checkEquals(Boolean.FALSE, ScreenSetupStore.readCompanionTopHudClean(companionCfg),
                "Reads classic top_hud_mode from eclipse_ds.cfg");
            ScreenSetupStore.writeCompanionTopHudClean(companionCfg, true);
            checkEquals(Boolean.TRUE, ScreenSetupStore.readCompanionTopHudClean(companionCfg),
                "Writes clean top_hud_mode to eclipse_ds.cfg");
            String updatedText = new String(Files.readAllBytes(companionCfg.toPath()), java.nio.charset.StandardCharsets.UTF_8);
            check(updatedText.contains("other_key = 42"), "Updating top_hud_mode preserves unrelated keys");

            // Experimental Exact Save States opt-in sync in eclipse_ds.cfg
            check(ScreenSetupStore.readCompanionExperimentalExactStates(companionCfg) == null,
                "Absent experimental_exact_states returns null");
            ScreenSetupStore.writeCompanionExperimentalExactStates(companionCfg, true);
            checkEquals(Boolean.TRUE, ScreenSetupStore.readCompanionExperimentalExactStates(companionCfg),
                "Reads experimental_exact_states=1 back as true");
            checkEquals(Boolean.TRUE, ScreenSetupStore.readCompanionTopHudClean(companionCfg),
                "Writing experimental_exact_states preserves top_hud_mode");
            ScreenSetupStore.writeCompanionExperimentalExactStates(companionCfg, false);
            checkEquals(Boolean.FALSE, ScreenSetupStore.readCompanionExperimentalExactStates(companionCfg),
                "Reads experimental_exact_states=0 back as false");
            String afterExact = new String(Files.readAllBytes(companionCfg.toPath()), java.nio.charset.StandardCharsets.UTF_8);
            check(afterExact.contains("other_key = 42"), "Updating experimental_exact_states preserves unrelated keys");
            companionCfg.delete();
        } finally {
            if (cfgFile.exists()) cfgFile.delete();
            tmpDir.delete();
        }
    }
}
