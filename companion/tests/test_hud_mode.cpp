#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/hud_mode.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/renderer.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", file, line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

void testDefaultModeAndSingleScreenFallback() {
    eclipse_ds::HudModeController ctrl;

    // Default user preference is CleanTop, but with no secondary display attached
    // the effective mode MUST fall back to ClassicTop.
    CHECK(ctrl.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
    CHECK(!ctrl.isSecondaryDisplayActive());
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == 0u);

    // When a secondary display becomes active, Clean Top activates by default.
    ctrl.setSecondaryDisplayActive(true);
    CHECK(ctrl.isSecondaryDisplayActive());
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);
    const uint32_t mask = ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage);
    CHECK((mask & eclipse_ds::kHudElemHealth) != 0u);
    CHECK((mask & eclipse_ds::kHudElemWater) != 0u);
    CHECK((mask & eclipse_ds::kHudElemCoins) != 0u);
    CHECK((mask & eclipse_ds::kHudElemRedCoins) != 0u);
    CHECK((mask & eclipse_ds::kHudElemShines) != 0u);
    CHECK((mask & eclipse_ds::kHudElemBlueCoins) != 0u);
    CHECK((mask & eclipse_ds::kHudElemLives) != 0u);
    CHECK(mask == eclipse_ds::kHudElemGameplayAll);

    // Mid-session secondary display disconnect suspends Clean Top automatically
    // while preserving the user's CleanTop preference.
    ctrl.setSecondaryDisplayActive(false);
    CHECK(ctrl.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == 0u);

    // Reconnecting the secondary display restores Clean Top automatically.
    ctrl.setSecondaryDisplayActive(true);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == eclipse_ds::kHudElemGameplayAll);

    // If the user explicitly chooses ClassicTop, disconnect + reconnect keeps ClassicTop.
    CHECK(ctrl.setRequestedMode(eclipse_ds::TopHudMode::ClassicTop, false));
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
    ctrl.setSecondaryDisplayActive(false);
    ctrl.setSecondaryDisplayActive(true);
    CHECK(ctrl.requestedMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == 0u);
}

void testPauseMenuAndNonGameplayOverride() {
    eclipse_ds::HudModeController ctrl;
    ctrl.setSecondaryDisplayActive(true);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);

    // Active gameplay hides gameplay HUD counters/meters.
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == eclipse_ds::kHudElemGameplayAll);

    // Pause menu MUST keep top-screen HUD visible.
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::Pause) == 0u);

    // Non-gameplay phases MUST NOT hide HUD elements.
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::Boot) == 0u);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::Title) == 0u);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::FileSelect) == 0u);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::EpisodeSelect) == 0u);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::Cutscene) == 0u);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::Loading) == 0u);
}

void testLiveCommandToggleAndQuickDeckTap() {
    eclipse_ds::HudModeController ctrl;
    ctrl.setSecondaryDisplayActive(true);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);

    // Non-HUD commands are ignored.
    CHECK(!ctrl.applyCommand({eclipse_ds::CommandType::ResetArea, 0}, false));
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);

    // Invalid TopHudMode values are rejected without mutating state.
    CHECK(!ctrl.applyCommand({eclipse_ds::CommandType::SetTopHudMode, 42}, false));
    CHECK(!ctrl.applyCommand({eclipse_ds::CommandType::SetTopHudMode, -1}, false));
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);

    // Valid SetTopHudMode switches live between CleanTop and ClassicTop.
    CHECK(ctrl.applyCommand({eclipse_ds::CommandType::SetTopHudMode,
                             static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop)},
                            false));
    CHECK(ctrl.requestedMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == 0u);

    CHECK(ctrl.applyCommand({eclipse_ds::CommandType::SetTopHudMode,
                             static_cast<int32_t>(eclipse_ds::TopHudMode::CleanTop)},
                            false));
    CHECK(ctrl.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
    CHECK(ctrl.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);
    CHECK(ctrl.hiddenElementMask(eclipse_ds::GamePhase::InStage) == eclipse_ds::kHudElemGameplayAll);

    // Quick Deck touch toggle button emits SetTopHudMode onto CompanionBridge during gameplay.
    eclipse_ds::CompanionBridge bridge;
    bridge.setSecondaryDisplayActive(true);
    bridge.setRequestedTopHudMode(eclipse_ds::TopHudMode::CleanTop);
    eclipse_ds::CompanionSnapshot inStageSnap{};
    inStageSnap.phase = eclipse_ds::GamePhase::InStage;
    inStageSnap.secondaryDisplayActive = true;
    inStageSnap.effectiveTopHud = eclipse_ds::TopHudMode::CleanTop;
    bridge.publishSnapshot(inStageSnap);

    const eclipse_ds::CompanionLayout layout = eclipse_ds::computeCompanionLayout(620, 540);
    CHECK(layout.quickDeckHudToggle.w > 0.0f && layout.quickDeckHudToggle.h > 0.0f);

    eclipse_ds::CompanionRenderer renderer;
    // Switch to Quick Deck tab first.
    CHECK(renderer.onTap(620, 540,
                         layout.tabQuickDeck.x + layout.tabQuickDeck.w * 0.5f,
                         layout.tabQuickDeck.y + layout.tabQuickDeck.h * 0.5f,
                         bridge));
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::QuickDeck);

    // Tap the Top HUD toggle button -> requests ClassicTop.
    CHECK(renderer.onTap(620, 540,
                         layout.quickDeckHudToggle.x + layout.quickDeckHudToggle.w * 0.5f,
                         layout.quickDeckHudToggle.y + layout.quickDeckHudToggle.h * 0.5f,
                         bridge));
    eclipse_ds::CompanionCommand cmd{};
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SetTopHudMode);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));

    // Apply to bridge and tap again -> requests CleanTop.
    bridge.setRequestedTopHudMode(eclipse_ds::TopHudMode::ClassicTop);
    CHECK(renderer.onTap(620, 540,
                         layout.quickDeckHudToggle.x + layout.quickDeckHudToggle.w * 0.5f,
                         layout.quickDeckHudToggle.y + layout.quickDeckHudToggle.h * 0.5f,
                         bridge));
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SetTopHudMode);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::TopHudMode::CleanTop));
}

void testPreferencePersistenceAcrossSessions() {
    namespace fs = std::filesystem;
    const fs::path tempRoot = fs::temp_directory_path() /
        ("eclipse_ds_hud_mode_test_" + std::to_string(static_cast<long>(::getpid())));
    std::error_code ec;
    fs::remove_all(tempRoot, ec);

    const std::string cfgPath = (tempRoot / "nested" / "eclipse_ds.cfg").string();

    // 1. Fresh config path (not yet created) defaults cleanly to CleanTop.
    {
        eclipse_ds::HudModeController session1(cfgPath);
        session1.loadFromDisk();
        session1.setSecondaryDisplayActive(true);
        CHECK(session1.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
        CHECK(session1.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);

        // Toggle to ClassicTop and persist across sessions.
        CHECK(session1.applyCommand({eclipse_ds::CommandType::SetTopHudMode,
                                     static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop)},
                                    true));
        CHECK(fs::exists(cfgPath));
    }

    // 2. New session restores ClassicTop from disk even with secondary display active.
    {
        eclipse_ds::HudModeController session2(cfgPath);
        CHECK(session2.loadFromDisk());
        session2.setSecondaryDisplayActive(true);
        CHECK(session2.requestedMode() == eclipse_ds::TopHudMode::ClassicTop);
        CHECK(session2.effectiveMode() == eclipse_ds::TopHudMode::ClassicTop);
        CHECK(session2.hiddenElementMask(eclipse_ds::GamePhase::InStage) == 0u);

        // Switch back to CleanTop and persist.
        CHECK(session2.applyCommand({eclipse_ds::CommandType::SetTopHudMode,
                                     static_cast<int32_t>(eclipse_ds::TopHudMode::CleanTop)},
                                    true));
    }

    // 3. Third session restores CleanTop from disk.
    {
        eclipse_ds::HudModeController session3(cfgPath);
        CHECK(session3.loadFromDisk());
        session3.setSecondaryDisplayActive(true);
        CHECK(session3.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
        CHECK(session3.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);
        CHECK(session3.hiddenElementMask(eclipse_ds::GamePhase::InStage) == eclipse_ds::kHudElemGameplayAll);
    }

    // 4. Corrupt / unrecognized config falls back safely to CleanTop.
    {
        std::ofstream out(cfgPath, std::ios::trunc);
        out << "# comment\ntop_hud_mode = bogus_value\n";
    }
    {
        eclipse_ds::HudModeController session4(cfgPath);
        session4.loadFromDisk();
        session4.setSecondaryDisplayActive(true);
        CHECK(session4.requestedMode() == eclipse_ds::TopHudMode::CleanTop);
        CHECK(session4.effectiveMode() == eclipse_ds::TopHudMode::CleanTop);
    }

    // 5. Companion settings keys (experimental_exact_states, auto_dim_preset, map_default_orientation)
    //    default safely and persist cleanly across sessions alongside top_hud_mode.
    {
        const std::string settingsCfg = (tempRoot / "settings_roundtrip.cfg").string();
        {
            eclipse_ds::HudModeController s1(settingsCfg);
            s1.loadFromDisk();
            CHECK(!s1.experimentalExactStates());
            CHECK(s1.autoDimPreset() == eclipse_ds::AutoDimPreset::Off);
            CHECK(s1.mapDefaultOrientation() == eclipse_ds::MapOrientation::NorthUp);

            CHECK(s1.setExperimentalExactStates(true, true));
            CHECK(s1.setAutoDimPreset(eclipse_ds::AutoDimPreset::Sec30, true));
            CHECK(s1.setMapDefaultOrientation(eclipse_ds::MapOrientation::HeadingUp, true));
            CHECK(s1.setRequestedMode(eclipse_ds::TopHudMode::ClassicTop, true));
        }
        {
            eclipse_ds::HudModeController s2(settingsCfg);
            CHECK(s2.loadFromDisk());
            CHECK(s2.experimentalExactStates());
            CHECK(s2.autoDimPreset() == eclipse_ds::AutoDimPreset::Sec30);
            CHECK(s2.mapDefaultOrientation() == eclipse_ds::MapOrientation::HeadingUp);
            CHECK(s2.requestedMode() == eclipse_ds::TopHudMode::ClassicTop);

            CHECK(s2.setExperimentalExactStates(false, true));
        }
        {
            eclipse_ds::HudModeController s3(settingsCfg);
            CHECK(s3.loadFromDisk());
            CHECK(!s3.experimentalExactStates());
            CHECK(s3.autoDimPreset() == eclipse_ds::AutoDimPreset::Sec30);
            CHECK(s3.mapDefaultOrientation() == eclipse_ds::MapOrientation::HeadingUp);
        }
    }

    // 6. Default config path resolution prefers SMS_ECLIPSE_DS_CONFIG, then SMS_SETTINGS sibling,
    //    then SMS_SAVE_DIR sibling.
    {
        const std::string explicitPath = (tempRoot / "custom.cfg").string();
        ::setenv("SMS_ECLIPSE_DS_CONFIG", explicitPath.c_str(), 1);
        CHECK(eclipse_ds::resolveDefaultConfigPath() == explicitPath);
        ::unsetenv("SMS_ECLIPSE_DS_CONFIG");

        const std::string settingsPath = (tempRoot / "game" / "settings.txt").string();
        ::setenv("SMS_SETTINGS", settingsPath.c_str(), 1);
        CHECK(eclipse_ds::resolveDefaultConfigPath() == (tempRoot / "game" / "eclipse_ds.cfg").string());
        ::unsetenv("SMS_SETTINGS");

        const std::string saveDir = (tempRoot / "saves" / "card-a").string();
        ::setenv("SMS_SAVE_DIR", saveDir.c_str(), 1);
        CHECK(eclipse_ds::resolveDefaultConfigPath() == (tempRoot / "saves" / "eclipse_ds.cfg").string());
        ::unsetenv("SMS_SAVE_DIR");
    }

    fs::remove_all(tempRoot, ec);
}

void testCAbiHudBridgeIntegration() {
    namespace fs = std::filesystem;
    const fs::path tempRoot = fs::temp_directory_path() /
        ("eclipse_ds_hud_cabi_test_" + std::to_string(static_cast<long>(::getpid())));
    std::error_code ec;
    fs::remove_all(tempRoot, ec);
    const std::string cfgPath = (tempRoot / "eclipse_ds.cfg").string();

    eclipse_ds::CompanionBridge& bridge = eclipse_ds::globalBridge();
    bridge.setSecondaryDisplayActive(false);

    // Init against fresh path: default CleanTop, but single-screen => ClassicTop effective, mask == 0.
    eclipse_ds_hud_init_with_path(cfgPath.c_str());
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == 0u);

    // Activate secondary display -> CleanTop active immediately during InStage, visible on Pause.
    bridge.setSecondaryDisplayActive(true);
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::CleanTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == ECLIPSE_DS_HUD_GAMEPLAY_ALL);
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_PAUSE) == 0u);

    // Apply live SetTopHudMode(ClassicTop) command -> hides nothing and persists to cfgPath.
    CHECK(eclipse_ds_apply_hud_command_raw(
              static_cast<uint8_t>(eclipse_ds::CommandType::SetTopHudMode),
              static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop)) == 1);
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == 0u);

    // Re-init from same cfgPath (simulating next launch) -> ClassicTop persists.
    bridge.setRequestedTopHudMode(eclipse_ds::TopHudMode::CleanTop);
    eclipse_ds_hud_init_with_path(cfgPath.c_str());
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == 0u);

    // Toggle back to CleanTop, then simulate mid-session secondary display disconnect/reconnect.
    CHECK(eclipse_ds_apply_hud_command_raw(
              static_cast<uint8_t>(eclipse_ds::CommandType::SetTopHudMode),
              static_cast<int32_t>(eclipse_ds::TopHudMode::CleanTop)) == 1);
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == ECLIPSE_DS_HUD_GAMEPLAY_ALL);

    bridge.setSecondaryDisplayActive(false);
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == 0u);

    bridge.setSecondaryDisplayActive(true);
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::CleanTop));
    CHECK(eclipse_ds_get_top_hud_hidden_mask(ECLIPSE_DS_PHASE_IN_STAGE) == ECLIPSE_DS_HUD_GAMEPLAY_ALL);

    // Simulate Android GameActivity.onCreate() seeding a fresh eclipse_ds.cfg with ClassicTop
    // followed by game-thread frame 1 calling bare eclipse_ds_hud_init(): ClassicTop must NOT be overwritten.
    const std::string freshSeedCfg = (tempRoot / "seeded_eclipse_ds.cfg").string();
    eclipse_ds_hud_init_with_default(freshSeedCfg.c_str(),
                                     static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));
    eclipse_ds_hud_init();
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::ClassicTop));

    // If the user then toggles back to CleanTop in-game, a subsequent launch with default=ClassicTop
    // must honor the persisted eclipse_ds.cfg value (CleanTop).
    CHECK(eclipse_ds_apply_hud_command_raw(
              static_cast<uint8_t>(eclipse_ds::CommandType::SetTopHudMode),
              static_cast<int32_t>(eclipse_ds::TopHudMode::CleanTop)) == 1);
    eclipse_ds_hud_init_with_default(freshSeedCfg.c_str(),
                                     static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));
    CHECK(eclipse_ds_get_effective_top_hud() == static_cast<uint8_t>(eclipse_ds::TopHudMode::CleanTop));

    // Experimental Exact Save States persists via eclipse_ds.cfg and syncs into CompanionBridge on init.
    CHECK(eclipse_ds_is_experimental_exact_states_enabled() == 0);
    eclipse_ds_set_experimental_exact_states_enabled(1);
    CHECK(eclipse_ds_is_experimental_exact_states_enabled() == 1);
    bridge.setExperimentalExactStates(false);
    eclipse_ds_hud_init_with_path(freshSeedCfg.c_str());
    CHECK(eclipse_ds_is_experimental_exact_states_enabled() == 1);
    eclipse_ds_set_experimental_exact_states_enabled(0);
    CHECK(eclipse_ds_is_experimental_exact_states_enabled() == 0);

    fs::remove_all(tempRoot, ec);
}

}  // namespace

int main() {
    testDefaultModeAndSingleScreenFallback();
    testPauseMenuAndNonGameplayOverride();
    testLiveCommandToggleAndQuickDeckTap();
    testPreferencePersistenceAcrossSessions();
    testCAbiHudBridgeIntegration();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d HUD mode assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: HUD mode unit tests (0 failures)\n");
    return 0;
}
