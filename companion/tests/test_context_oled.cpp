#include "eclipse_ds/context_state.h"
#include "eclipse_ds/renderer.h"
#include "file_select_export.h"
#include "game_state_helpers.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", file, line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

void testPhaseRouting() {
    eclipse_ds::CompanionSnapshot snap{};

    // Boot -> dedicated Title/Boot companion view, no gameplay HUD or tabs.
    snap.phase = eclipse_ds::GamePhase::Boot;
    auto r = eclipse_ds::routeContextView(snap);
    CHECK(r.view == eclipse_ds::ContextViewKind::TitleBanner);
    CHECK(!r.showHudStrip);
    CHECK(!r.showTabBar);
    CHECK(!r.isTransitionOrCutscene);

    // Title -> dedicated Super Mario Eclipse companion screen, no empty HUD or map.
    snap.phase = eclipse_ds::GamePhase::Title;
    r = eclipse_ds::routeContextView(snap);
    CHECK(r.view == eclipse_ds::ContextViewKind::TitleBanner);
    CHECK(!r.showHudStrip);
    CHECK(!r.showTabBar);
    CHECK(!r.isTransitionOrCutscene);

    // FileSelect -> 3-slot Save Summary view, no gameplay HUD or tabs.
    snap.phase = eclipse_ds::GamePhase::FileSelect;
    r = eclipse_ds::routeContextView(snap);
    CHECK(r.view == eclipse_ds::ContextViewKind::FileSelectSummary);
    CHECK(!r.showHudStrip);
    CHECK(!r.showTabBar);
    CHECK(!r.isTransitionOrCutscene);

    // EpisodeSelect, InStage, Pause -> gameplay HUD strip + tabs.
    for (eclipse_ds::GamePhase gp : {eclipse_ds::GamePhase::EpisodeSelect,
                                     eclipse_ds::GamePhase::InStage,
                                     eclipse_ds::GamePhase::Pause}) {
        snap.phase = gp;
        r = eclipse_ds::routeContextView(snap);
        CHECK(r.view == eclipse_ds::ContextViewKind::GameplayTabs);
        CHECK(r.showHudStrip);
        CHECK(r.showTabBar);
        CHECK(!r.isTransitionOrCutscene);
    }

    // Cutscene and Loading -> gameplay view dimmed in transition/cutscene state.
    for (eclipse_ds::GamePhase tp : {eclipse_ds::GamePhase::Cutscene,
                                     eclipse_ds::GamePhase::Loading}) {
        snap.phase = tp;
        r = eclipse_ds::routeContextView(snap);
        CHECK(r.view == eclipse_ds::ContextViewKind::GameplayTabs);
        CHECK(r.showHudStrip);
        CHECK(r.showTabBar);
        CHECK(r.isTransitionOrCutscene);
    }
}

void testGamePhaseClassification() {
    // Boot / logo states -> Boot
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_WAIT, 0, 0, 0, 0) == ECLIPSE_DS_PHASE_BOOT);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_BOOT, 0, 0, 0, 0) == ECLIPSE_DS_PHASE_BOOT);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_NLOGO, 0, 0, 0, 0) == ECLIPSE_DS_PHASE_BOOT);

    // Sunshine/Eclipse Title Screen runs APP_STATE_GAMEPLAY on STAGE_TITLE (15),
    // even while the flyover demo camera or initial setup runs!
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY,
                                         ECLIPSE_DS_STAGE_TITLE, 1, ECLIPSE_DS_DIR_STATE_ACTIVE, 0)
          == ECLIPSE_DS_PHASE_TITLE);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY,
                                         ECLIPSE_DS_STAGE_TITLE, 1, ECLIPSE_DS_DIR_STATE_ACTIVE, 1)
          == ECLIPSE_DS_PHASE_TITLE);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY,
                                         ECLIPSE_DS_STAGE_TITLE, 0, ECLIPSE_DS_DIR_STATE_LOAD0, 0)
          == ECLIPSE_DS_PHASE_TITLE);

    // File Select runs APP_STATE_MENU -> FileSelect
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_MENU, 1, 0, 0, 0) == ECLIPSE_DS_PHASE_FILE_SELECT);

    // Episode Select runs APP_STATE_TITLE (TSelectDir) -> EpisodeSelect (NOT Title!)
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_TITLE, 2, 0, 0, 0) == ECLIPSE_DS_PHASE_EPISODE_SELECT);

    // BetterSunshineEngine first-boot / title Mod Settings (Context 10) -> Title banner (not dimmed Loading)
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_MOD_SETTINGS, 80, 0, 0, 0) == ECLIPSE_DS_PHASE_TITLE);

    // Movie -> Cutscene
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_MOVIE, 1, 0, 0, 0) == ECLIPSE_DS_PHASE_CUTSCENE);

    // Gameplay on normal stages (e.g. Delfino Plaza=1, Bianco=2)
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 1, 0, 0, 0) == ECLIPSE_DS_PHASE_LOADING);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 1, 1, ECLIPSE_DS_DIR_STATE_LOAD0, 0)
          == ECLIPSE_DS_PHASE_LOADING);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 1, 1, ECLIPSE_DS_DIR_STATE_LOAD1, 0)
          == ECLIPSE_DS_PHASE_LOADING);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 2, 1, ECLIPSE_DS_DIR_STATE_PAUSE, 0)
          == ECLIPSE_DS_PHASE_PAUSE);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 2, 1, ECLIPSE_DS_DIR_STATE_ACTIVE, 1)
          == ECLIPSE_DS_PHASE_CUTSCENE);
    CHECK(eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, 2, 1, ECLIPSE_DS_DIR_STATE_ACTIVE, 0)
          == ECLIPSE_DS_PHASE_IN_STAGE);

    // Verify end-to-end routing: Title -> TitleBanner, FileSelect -> FileSelectSummary,
    // EpisodeSelect & InStage -> GameplayTabs.
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = static_cast<eclipse_ds::GamePhase>(
        eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_GAMEPLAY, ECLIPSE_DS_STAGE_TITLE, 1, 4, 0));
    CHECK(eclipse_ds::routeContextView(snap).view == eclipse_ds::ContextViewKind::TitleBanner);
    snap.phase = static_cast<eclipse_ds::GamePhase>(
        eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_MENU, 1, 0, 0, 0));
    CHECK(eclipse_ds::routeContextView(snap).view == eclipse_ds::ContextViewKind::FileSelectSummary);
    snap.phase = static_cast<eclipse_ds::GamePhase>(
        eclipse_ds_classify_game_phase(ECLIPSE_DS_APP_STATE_TITLE, 2, 0, 0, 0));
    CHECK(eclipse_ds::routeContextView(snap).view == eclipse_ds::ContextViewKind::GameplayTabs);
    CHECK(std::strcmp(eclipse_ds_phase_name(ECLIPSE_DS_PHASE_TITLE), "Title") == 0);
    CHECK(std::strcmp(eclipse_ds_phase_name(ECLIPSE_DS_PHASE_EPISODE_SELECT), "EpisodeSelect") == 0);
}

void testTitleAndFileSelectViewModels() {
    // 1. Boot & Title view models.
    eclipse_ds::CompanionSnapshot bootSnap{};
    bootSnap.phase = eclipse_ds::GamePhase::Boot;
    bootSnap.secondaryDisplayActive = true;
    const auto bootVm = eclipse_ds::buildTitleViewModel(bootSnap);
    CHECK(bootVm.title == "SUPER MARIO ECLIPSE DS");
    CHECK(bootVm.isBooting);
    CHECK(!bootVm.subtitle.empty());
    CHECK(!bootVm.versionTag.empty());

    eclipse_ds::CompanionSnapshot titleSnap{};
    titleSnap.phase = eclipse_ds::GamePhase::Title;
    titleSnap.secondaryDisplayActive = true;
    titleSnap.effectiveTopHud = eclipse_ds::TopHudMode::CleanTop;
    const auto titleVm = eclipse_ds::buildTitleViewModel(titleSnap);
    CHECK(titleVm.title == "SUPER MARIO ECLIPSE DS");
    CHECK(!titleVm.isBooting);
    CHECK(titleVm.subtitle == "TITLE SCREEN");
    CHECK(titleVm.statusLine.find("DUAL") != std::string::npos);

    // 2. File Select 3-slot save summary formatting & unlocked character badges.
    eclipse_ds::CompanionSnapshot fsSnap{};
    fsSnap.phase = eclipse_ds::GamePhase::FileSelect;
    // File A: mid-game with Mario + Luigi
    fsSnap.saveSlots[0].present = true;
    fsSnap.saveSlots[0].totalShines = 120;
    fsSnap.saveSlots[0].totalBlueCoins = 210;
    fsSnap.saveSlots[0].unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;
    // File B: empty slot
    fsSnap.saveSlots[1].present = false;
    // File C: 100% completion with all 4 characters unlocked (clamped bounds check too)
    fsSnap.saveSlots[2].present = true;
    fsSnap.saveSlots[2].totalShines = 240;
    fsSnap.saveSlots[2].totalBlueCoins = 420;
    fsSnap.saveSlots[2].unlockedCharMask =
        eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi |
        eclipse_ds::kCharBitPiantissimo | eclipse_ds::kCharBitShadowMario;

    const auto fsVm = eclipse_ds::buildFileSelectViewModel(fsSnap);
    CHECK(fsVm.heading == "SAVE FILE SUMMARY");
    CHECK(fsVm.populatedSlotCount == 2);

    // Slot A
    CHECK(fsVm.slots[0].slotIndex == 0);
    CHECK(fsVm.slots[0].slotLabel == "FILE A");
    CHECK(fsVm.slots[0].present);
    CHECK(fsVm.slots[0].shinesText == "120 / 240");
    CHECK(fsVm.slots[0].blueCoinsText == "210 / 420");
    CHECK(std::fabs(fsVm.slots[0].completionRatio - 0.5f) < 1e-4f);
    CHECK(fsVm.slots[0].completionPercentText == "50%");
    CHECK(fsVm.slots[0].characters[0].id == eclipse_ds::CharacterId::Mario && fsVm.slots[0].characters[0].unlocked);
    CHECK(fsVm.slots[0].characters[1].id == eclipse_ds::CharacterId::Luigi && fsVm.slots[0].characters[1].unlocked);
    CHECK(fsVm.slots[0].characters[2].id == eclipse_ds::CharacterId::Piantissimo && !fsVm.slots[0].characters[2].unlocked);
    CHECK(fsVm.slots[0].characters[3].id == eclipse_ds::CharacterId::ShadowMario && !fsVm.slots[0].characters[3].unlocked);

    // Slot B (empty)
    CHECK(fsVm.slots[1].slotLabel == "FILE B");
    CHECK(!fsVm.slots[1].present);
    CHECK(fsVm.slots[1].summaryLine == "NEW ADVENTURE");
    CHECK(fsVm.slots[1].shinesText == "0 / 240");
    CHECK(fsVm.slots[1].blueCoinsText == "0 / 420");

    // Slot C (100% + all 4 characters)
    CHECK(fsVm.slots[2].slotLabel == "FILE C");
    CHECK(fsVm.slots[2].present);
    CHECK(fsVm.slots[2].shinesText == "240 / 240");
    CHECK(fsVm.slots[2].blueCoinsText == "420 / 420");
    CHECK(fsVm.slots[2].completionPercentText == "100%");
    for (int c = 0; c < 4; ++c) {
        CHECK(fsVm.slots[2].characters[c].unlocked);
    }
}

void writeBe32(uint8_t* dst, uint32_t v) {
    dst[0] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    dst[1] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    dst[2] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    dst[3] = static_cast<uint8_t>(v & 0xFFu);
}

void finalizeGcSector(uint8_t* sector, uint32_t writeCount) {
    writeBe32(sector + 0x0000, writeCount);
    uint32_t top = 0;
    uint32_t bottom = 0;
    for (size_t off = 0; off < 0x1FFC; off += 2) {
        const uint16_t v = static_cast<uint16_t>((static_cast<uint16_t>(sector[off]) << 8) | sector[off + 1]);
        top += v;
        bottom += static_cast<uint16_t>(~v);
    }
    const uint32_t csum = (top << 16) | (bottom & 0xFFFFu);
    writeBe32(sector + 0x1FFC, csum);
}

void setBit(uint8_t* bytes, uint32_t bit) {
    bytes[bit >> 3] |= static_cast<uint8_t>(1u << (bit & 7u));
}

void testMemoryCardThreeSlotSaveExtraction() {
    // Build a full 0xE000-byte big-endian Eclipse memory card file (7 sectors x 8 KiB).
    // Layout verified against CardManager.cpp, FlagManager.cpp, and BSE extendcount.cpp:
    //   sector + 0x0000: writeCount (BE u32)
    //   sector + 0x0004: magic == 4 (BE u32)
    //   sector + 0x0060: mCardBools[119] (0x10000..0x103B3)
    //   sector + 0x0260: mCardInts[21]
    //   sector + 0x02B4: Eclipse persistent Type 6 bitfield[0x90] (Shines 120..239)
    //   sector + 0x1FFC: checksum (BE u32)
    std::vector<uint8_t> cardFile(eclipse_ds::kCardSaveFileSize, 0u);

    // Slot 0 (File A): Sector 1 (writeCount=5, stale) vs Sector 2 (writeCount=9, newer).
    // Newer Sector 2 has:
    //   - 3 vanilla Shines (0, 10, 119 -> unlocks Luigi!) + 2 Eclipse Shines (120, 135) = 5 Shines
    //   - Piantissimo race flags: 0x10018, 0x10041, 0x10036 + Shine 135 -> unlocks Piantissimo too!
    //   - Wait: 0x10018 (Shine 24), 0x10041 (Shine 65), 0x10036 (Shine 54) are also Shines!
    //     Let's set exact distinct Shines: {0, 24 (0x18), 54 (0x36), 65 (0x41), 119 (0x77)} = 5 vanilla
    //     + {120, 135} = 2 Eclipse -> Total = 7 Shines!
    //   - Blue Coins: 3 vanilla (Plaza c=0, Bianco c=5, Corona c=9) + 2 Eclipse (Erto c=0, Spettro c=9) = 5 Blue Coins.
    {
        // Stale primary (sector 1, writeCount = 5): only 1 shine
        uint8_t* s1 = cardFile.data() + 1 * eclipse_ds::kCardSectorSize;
        writeBe32(s1 + 0x0004, 4u);
        setBit(s1 + 0x0060, 0);
        finalizeGcSector(s1, 5u);

        // Newer backup (sector 2, writeCount = 9)
        uint8_t* s2 = cardFile.data() + 2 * eclipse_ds::kCardSectorSize;
        writeBe32(s2 + 0x0004, 4u);
        uint8_t* cardBools = s2 + 0x0060;
        uint8_t* type6 = s2 + 0x02B4;
        setBit(cardBools, 0);
        setBit(cardBools, 0x18);  // Piantissimo race 1
        setBit(cardBools, 0x36);  // Piantissimo race 2
        setBit(cardBools, 0x41);  // Piantissimo race 3
        setBit(cardBools, 0x77);  // Corona Bowser -> Luigi
        setBit(type6, 120 - 120);
        setBit(type6, 135 - 120);  // Piantissimo race 4

        // Blue coins:
        // Plaza (s=1): 0x78 + 0
        // Bianco (s=2): 0x78 + 50 + 5
        // Corona (s=9): 0x78 + 8*50 + 9
        // Erto (idx=0): 0x23A + 0
        // Spettro Casino (idx=12): 0x23A + 12*20 + 9
        setBit(cardBools, 0x78 + 0);
        setBit(cardBools, 0x78 + 50 + 5);
        setBit(cardBools, 0x78 + 8 * 50 + 9);
        setBit(cardBools, 0x23A + 0);
        setBit(cardBools, 0x23A + 12 * 20 + 9);
        finalizeGcSector(s2, 9u);
    }

    // Slot 1 (File B): Empty (sectors 3 & 4 have magic == 0, valid checksums).
    {
        finalizeGcSector(cardFile.data() + 3 * eclipse_ds::kCardSectorSize, 0u);
        finalizeGcSector(cardFile.data() + 4 * eclipse_ds::kCardSectorSize, 0u);
    }

    // Slot 2 (File C): Sector 5 has CORRUPT checksum, Sector 6 is intact with ALL 240 Shines & ALL 420 Blue Coins!
    {
        uint8_t* s5 = cardFile.data() + 5 * eclipse_ds::kCardSectorSize;
        writeBe32(s5 + 0x0004, 4u);
        finalizeGcSector(s5, 99u);
        s5[0x0060] ^= 0xFFu;  // corrupt payload so checksum fails

        uint8_t* s6 = cardFile.data() + 6 * eclipse_ds::kCardSectorSize;
        writeBe32(s6 + 0x0004, 4u);
        uint8_t* cardBools = s6 + 0x0060;
        uint8_t* type6 = s6 + 0x02B4;
        for (uint32_t id = 0; id < 120; ++id) setBit(cardBools, id);
        for (uint32_t id = 120; id < 240; ++id) setBit(type6, id - 120);
        static const uint8_t kVanillaBlue[9] = {20, 30, 30, 30, 30, 30, 30, 30, 10};
        for (int s = 1; s <= 9; ++s) {
            for (int c = 0; c < kVanillaBlue[s - 1]; ++c) {
                setBit(cardBools, 0x78u + static_cast<uint32_t>((s - 1) * 50 + c));
            }
        }
        static const uint8_t kEclipseBlue[13] = {20, 20, 20, 20, 20, 10, 10, 10, 10, 10, 10, 10, 10};
        for (int idx = 0; idx < 13; ++idx) {
            for (int c = 0; c < kEclipseBlue[idx]; ++c) {
                setBit(cardBools, 0x23Au + static_cast<uint32_t>(idx * 20 + c));
            }
        }
        finalizeGcSector(s6, 42u);
    }

    std::array<eclipse_ds::SaveSlotSummary, eclipse_ds::kSaveSlotCount> slots{};
    CHECK(eclipse_ds::parseEclipseSaveFileBytes(cardFile.data(), cardFile.size(), slots));

    // Verify File A picked newer Sector 2 (7 Shines, 5 Blue Coins, Mario + Luigi + Piantissimo).
    CHECK(slots[0].present);
    CHECK(slots[0].totalShines == 7);
    CHECK(slots[0].totalBlueCoins == 5);
    CHECK((slots[0].unlockedCharMask & eclipse_ds::kCharBitMario) != 0);
    CHECK((slots[0].unlockedCharMask & eclipse_ds::kCharBitLuigi) != 0);
    CHECK((slots[0].unlockedCharMask & eclipse_ds::kCharBitPiantissimo) != 0);
    CHECK((slots[0].unlockedCharMask & eclipse_ds::kCharBitShadowMario) == 0);

    // Verify File B is empty.
    CHECK(!slots[1].present);

    // Verify File C recovered from Sector 6 despite corrupt Sector 5 (240/240, 420/420, all 4 chars).
    CHECK(slots[2].present);
    CHECK(slots[2].totalShines == 240);
    CHECK(slots[2].totalBlueCoins == 420);
    CHECK(slots[2].unlockedCharMask ==
          (eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi |
           eclipse_ds::kCharBitPiantissimo | eclipse_ds::kCharBitShadowMario));

    // Truncated file is cleanly rejected.
    CHECK(!eclipse_ds::parseEclipseSaveFileBytes(cardFile.data(), 1024, slots));

    // Test file_select_export C hook via temporary SMS_SAVE_DIR.
    char tmpl[] = "/tmp/eclipse_ds_card_test_XXXXXX";
    char* tmpDir = mkdtemp(tmpl);
    CHECK(tmpDir != nullptr);
    if (tmpDir) {
        const std::string datPath = std::string(tmpDir) + "/GMSE04_super_mario_sunshine.dat";
        FILE* fp = std::fopen(datPath.c_str(), "wb");
        CHECK(fp != nullptr);
        if (fp) {
            CHECK(std::fwrite(cardFile.data(), 1, cardFile.size(), fp) == cardFile.size());
            std::fclose(fp);
        }

        setenv("SMS_SAVE_DIR", tmpDir, 1);
        eclipse_ds_reset_file_select_cache();

        EclipseDsSaveSlotRaw rawSlots[ECLIPSE_DS_SAVE_SLOTS];
        std::memset(rawSlots, 0, sizeof(rawSlots));
        CHECK(eclipse_ds_export_file_select_slots(rawSlots, ECLIPSE_DS_SAVE_SLOTS) == 1);
        CHECK(rawSlots[0].present == 1);
        CHECK(rawSlots[0].totalShines == 7);
        CHECK(rawSlots[0].totalBlueCoins == 5);
        CHECK(rawSlots[1].present == 0);
        CHECK(rawSlots[2].present == 1);
        CHECK(rawSlots[2].totalShines == 240);
        CHECK(rawSlots[2].totalBlueCoins == 420);

        unsetenv("SMS_SAVE_DIR");
        eclipse_ds_reset_file_select_cache();
        std::remove(datPath.c_str());
        rmdir(tmpDir);
    }
}

void testFadeAlphaAndCutsceneDimmingCurves() {
    eclipse_ds::OledPowerController ctrl;
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.fadeAlpha = 0.0f;

    // Bright baseline during active gameplay.
    ctrl.update(snap, 1.0f / 60.0f);
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 1e-4f);
    CHECK(std::fabs(ctrl.dimOverlayAlpha() - 0.0f) < 1e-4f);

    // Top-screen fade to black (fadeAlpha = 1.0) dims smoothly without snapping on frame 1.
    snap.fadeAlpha = 1.0f;
    ctrl.update(snap, 1.0f / 60.0f);
    const float afterOneFrame = ctrl.currentLuminance();
    CHECK(afterOneFrame < 0.99f);
    CHECK(afterOneFrame > 0.50f);  // Smooth curve, not instant snap

    // Monotonic decrease as frames advance toward ~0.08 target luminance.
    float prev = afterOneFrame;
    for (int i = 0; i < 90; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
        CHECK(ctrl.currentLuminance() <= prev + 1e-5f);
        prev = ctrl.currentLuminance();
    }
    CHECK(std::fabs(ctrl.currentLuminance() - 0.08f) < 0.02f);

    // Fade back in -> smoothly recovers toward 1.0.
    snap.fadeAlpha = 0.0f;
    ctrl.update(snap, 1.0f / 60.0f);
    CHECK(ctrl.currentLuminance() > prev);
    CHECK(ctrl.currentLuminance() < 0.95f);  // Smooth rise
    for (int i = 0; i < 60; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 0.01f);

    // Story Cutscene with fadeAlpha=0 dims smoothly to cutsceneLuminance (~0.25).
    snap.phase = eclipse_ds::GamePhase::Cutscene;
    snap.fadeAlpha = 0.0f;
    for (int i = 0; i < 90; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - ctrl.config().cutsceneLuminance) < 0.02f);

    // Loading transition dims smoothly to loadingLuminance (~0.30).
    snap.phase = eclipse_ds::GamePhase::Loading;
    for (int i = 0; i < 90; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - ctrl.config().loadingLuminance) < 0.02f);

    // Combined Loading + full top-screen fade takes the darker of the two (0.08).
    snap.fadeAlpha = 1.0f;
    for (int i = 0; i < 90; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - 0.08f) < 0.02f);
}

void testAutoDimTimerExpirationAndTouchReset() {
    eclipse_ds::OledPowerController ctrl;
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.fadeAlpha = 0.0f;

    // Preset cycle: Off -> 15s -> 30s -> 60s -> Off.
    CHECK(ctrl.autoDimPreset() == eclipse_ds::AutoDimPreset::Off);
    CHECK(eclipse_ds::autoDimPresetSeconds(eclipse_ds::AutoDimPreset::Off) == 0.0f);
    CHECK(ctrl.cycleAutoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);
    CHECK(std::fabs(ctrl.config().autoDimSeconds - 15.0f) < 1e-4f);
    CHECK(std::string(eclipse_ds::autoDimPresetLabel(eclipse_ds::AutoDimPreset::Sec15)) == "DIM: 15S");
    CHECK(ctrl.cycleAutoDimPreset() == eclipse_ds::AutoDimPreset::Sec30);
    CHECK(std::fabs(ctrl.config().autoDimSeconds - 30.0f) < 1e-4f);
    CHECK(ctrl.cycleAutoDimPreset() == eclipse_ds::AutoDimPreset::Sec60);
    CHECK(std::fabs(ctrl.config().autoDimSeconds - 60.0f) < 1e-4f);
    CHECK(ctrl.cycleAutoDimPreset() == eclipse_ds::AutoDimPreset::Off);
    CHECK(ctrl.config().autoDimSeconds == 0.0f);

    // When Off, 120 seconds of inactivity must NOT dim.
    for (int i = 0; i < 120; ++i) {
        ctrl.update(snap, 1.0f);
    }
    CHECK(!ctrl.isAutoDimmed());
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 1e-4f);

    // Enable 15s auto-dim preset.
    ctrl.setAutoDimPreset(eclipse_ds::AutoDimPreset::Sec15);
    for (int i = 0; i < 10; ++i) {
        ctrl.update(snap, 1.0f);
    }
    CHECK(!ctrl.isAutoDimmed());
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 1e-4f);

    // Touch at 10s resets idle timer -> another 10s still must NOT dim.
    auto t0 = ctrl.handleTouch(false);
    CHECK(t0.outcome == eclipse_ds::OledTouchOutcome::PassThrough);
    CHECK(!t0.consumed);
    CHECK(ctrl.idleSeconds() == 0.0f);

    for (int i = 0; i < 10; ++i) {
        ctrl.update(snap, 1.0f);
    }
    CHECK(!ctrl.isAutoDimmed());

    // Advance past 15s total idle (6 more seconds + smoothing ticks) -> dims to autoDimLuminance.
    for (int i = 0; i < 6; ++i) {
        ctrl.update(snap, 1.0f);
    }
    CHECK(ctrl.isAutoDimmed());
    for (int i = 0; i < 60; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - ctrl.config().autoDimLuminance) < 0.02f);

    // Any touch immediately restores brightness and resets idle timer.
    auto t1 = ctrl.handleTouch(false);
    CHECK(t1.outcome == eclipse_ds::OledTouchOutcome::RestoredFromAutoDim);
    CHECK(!t1.consumed);
    CHECK(!ctrl.isAutoDimmed());
    CHECK(ctrl.idleSeconds() == 0.0f);
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 1e-4f);
}

void testOledOffPureBlackAndTapToWakeAbsorption() {
    eclipse_ds::OledPowerController ctrl;
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    ctrl.update(snap, 1.0f / 60.0f);

    // One-tap OLED Screen Off button blanks display immediately to pure black (#000000).
    auto offRes = ctrl.handleTouch(true);
    CHECK(offRes.outcome == eclipse_ds::OledTouchOutcome::ToggledOledOff);
    CHECK(offRes.consumed);
    CHECK(ctrl.isOledOff());
    CHECK(ctrl.isPureBlack());
    CHECK(ctrl.currentLuminance() == 0.0f);
    CHECK(ctrl.dimOverlayAlpha() == 1.0f);

    // Remains pure black across frame updates regardless of top-screen gameplay state.
    ctrl.update(snap, 1.0f);
    CHECK(ctrl.isOledOff());
    CHECK(ctrl.isPureBlack());
    CHECK(ctrl.currentLuminance() == 0.0f);

    // Tapping ANYWHERE (even directly over the OLED Off button!) wakes and CONSUMES the tap.
    auto wakeRes = ctrl.handleTouch(true);
    CHECK(wakeRes.outcome == eclipse_ds::OledTouchOutcome::WokeFromOledOff);
    CHECK(wakeRes.consumed);
    CHECK(!ctrl.isOledOff());
    CHECK(!ctrl.isPureBlack());
    CHECK(ctrl.idleSeconds() == 0.0f);

    // Smoothly brightens back to 1.0 on subsequent updates.
    for (int i = 0; i < 60; ++i) {
        ctrl.update(snap, 1.0f / 60.0f);
    }
    CHECK(std::fabs(ctrl.currentLuminance() - 1.0f) < 0.01f);
}

struct RecordingCanvas final : eclipse_ds::ContextCanvas {
    std::vector<std::string> texts;
    std::vector<eclipse_ds::DiscIconId> icons;
    int rectCount = 0;

    void fillRect(const eclipse_ds::Rect&, eclipse_ds::ContextColor) override { ++rectCount; }
    void strokeRect(const eclipse_ds::Rect&, float, eclipse_ds::ContextColor) override { ++rectCount; }
    void drawIcon(eclipse_ds::DiscIconId id, const eclipse_ds::Rect&,
                  eclipse_ds::ContextColor, eclipse_ds::ContextColor) override {
        icons.push_back(id);
    }
    float measureTextWidth(const std::string& text, float height) const override {
        return static_cast<float>(text.size()) * height * 0.6f;
    }
    void drawText(const std::string& text, float, float, float, eclipse_ds::ContextColor) override {
        texts.push_back(text);
    }
    void drawTextCentered(const std::string& text, const eclipse_ds::Rect&, float, eclipse_ds::ContextColor) override {
        texts.push_back(text);
    }

    bool hasTextContaining(const std::string& needle) const {
        for (const auto& t : texts) {
            if (t.find(needle) != std::string::npos) return true;
        }
        return false;
    }
};

bool rectInside(const eclipse_ds::Rect& inner, const eclipse_ds::Rect& outer) {
    return inner.w > 0.0f && inner.h > 0.0f &&
           inner.x >= outer.x - 0.5f &&
           inner.y >= outer.y - 0.5f &&
           inner.x + inner.w <= outer.x + outer.w + 0.5f &&
           inner.y + inner.h <= outer.y + outer.h + 0.5f;
}

bool rectsOverlap(const eclipse_ds::Rect& a, const eclipse_ds::Rect& b) {
    return a.x < b.x + b.w - 0.5f && a.x + a.w > b.x + 0.5f &&
           a.y < b.y + b.h - 0.5f && a.y + a.h > b.y + 0.5f;
}

void testContextViewsLayoutAndRendering() {
    // Verify non-overlapping layout across Thor 1240x1080, preview 620x540, 16:9, and 1:1.
    const struct {
        int w;
        int h;
    } cases[] = {
        {1240, 1080},
        {620, 540},
        {1920, 1080},
        {512, 512},
    };
    for (const auto& c : cases) {
        const eclipse_ds::Rect screen{0.0f, 0.0f, static_cast<float>(c.w), static_cast<float>(c.h)};
        const auto layout = eclipse_ds::computeContextFooterLayout(c.w, c.h);
        CHECK(rectInside(layout.contentArea, screen));
        CHECK(rectInside(layout.footerBar, screen));
        CHECK(!rectsOverlap(layout.contentArea, layout.footerBar));
        CHECK(rectInside(layout.autoDimButton, layout.footerBar));
        CHECK(rectInside(layout.oledOffButton, layout.footerBar));
        CHECK(!rectsOverlap(layout.autoDimButton, layout.oledOffButton));
    }

    const auto layout = eclipse_ds::computeContextFooterLayout(620, 540);

    // Title view emits Eclipse title banner, crest icon, and OLED/Auto-Dim controls.
    eclipse_ds::CompanionSnapshot titleSnap{};
    titleSnap.phase = eclipse_ds::GamePhase::Title;
    titleSnap.secondaryDisplayActive = true;
    RecordingCanvas titleCanvas;
    eclipse_ds::renderTitleContextView(titleCanvas, layout,
                                       eclipse_ds::buildTitleViewModel(titleSnap),
                                       eclipse_ds::AutoDimPreset::Sec30);
    CHECK(titleCanvas.hasTextContaining("SUPER MARIO ECLIPSE DS"));
    CHECK(titleCanvas.hasTextContaining("TITLE SCREEN"));
    CHECK(titleCanvas.hasTextContaining("DIM: 30S"));
    CHECK(titleCanvas.hasTextContaining("OLED OFF"));
    CHECK(titleCanvas.rectCount > 4);

    // File Select view renders FILE A, FILE B, FILE C with Shines/240, Blue Coins/420, and character badges.
    eclipse_ds::CompanionSnapshot fsSnap{};
    fsSnap.phase = eclipse_ds::GamePhase::FileSelect;
    fsSnap.saveSlots[0].present = true;
    fsSnap.saveSlots[0].totalShines = 145;
    fsSnap.saveSlots[0].totalBlueCoins = 285;
    fsSnap.saveSlots[0].unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;
    fsSnap.saveSlots[1].present = false;
    fsSnap.saveSlots[2].present = true;
    fsSnap.saveSlots[2].totalShines = 240;
    fsSnap.saveSlots[2].totalBlueCoins = 420;
    fsSnap.saveSlots[2].unlockedCharMask = 0x0Fu;

    RecordingCanvas fsCanvas;
    eclipse_ds::renderFileSelectContextView(fsCanvas, layout,
                                            eclipse_ds::buildFileSelectViewModel(fsSnap),
                                            eclipse_ds::AutoDimPreset::Off);
    CHECK(fsCanvas.hasTextContaining("SAVE FILE SUMMARY"));
    CHECK(fsCanvas.hasTextContaining("FILE A"));
    CHECK(fsCanvas.hasTextContaining("FILE B"));
    CHECK(fsCanvas.hasTextContaining("FILE C"));
    CHECK(fsCanvas.hasTextContaining("145 / 240"));
    CHECK(fsCanvas.hasTextContaining("285 / 420"));
    CHECK(fsCanvas.hasTextContaining("NEW ADVENTURE"));
    CHECK(fsCanvas.hasTextContaining("240 / 240"));
    CHECK(fsCanvas.hasTextContaining("420 / 420"));
    CHECK(fsCanvas.hasTextContaining("OLED OFF"));
}

void testRendererTouchRoutingAcrossContextAndGameplayViews() {
    eclipse_ds::CompanionRenderer renderer;
    eclipse_ds::CompanionBridge bridge;
    constexpr int kW = 620;
    constexpr int kH = 540;

    auto cx = [](const eclipse_ds::Rect& r) { return r.x + r.w * 0.5f; };
    auto cy = [](const eclipse_ds::Rect& r) { return r.y + r.h * 0.5f; };

    // 1. On File Select, Auto-Dim button cycles presets and OLED Off enters pure black.
    eclipse_ds::CompanionSnapshot fsSnap{};
    fsSnap.phase = eclipse_ds::GamePhase::FileSelect;
    renderer.syncSnapshotState(fsSnap, 1.0f / 60.0f);

    const auto footer = eclipse_ds::computeContextFooterLayout(kW, kH);
    CHECK(renderer.powerController().autoDimPreset() == eclipse_ds::AutoDimPreset::Off);
    CHECK(renderer.onTap(kW, kH, cx(footer.autoDimButton), cy(footer.autoDimButton), bridge));
    CHECK(renderer.powerController().autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);

    // Tap OLED Off on File Select -> pure black.
    CHECK(renderer.onTap(kW, kH, cx(footer.oledOffButton), cy(footer.oledOffButton), bridge));
    CHECK(renderer.powerController().isPureBlack());
    CHECK(renderer.uiState().oledOff);

    // Wake tap right over the Auto-Dim button wakes screen WITHOUT cycling Auto-Dim!
    CHECK(renderer.onTap(kW, kH, cx(footer.autoDimButton), cy(footer.autoDimButton), bridge));
    CHECK(!renderer.powerController().isPureBlack());
    CHECK(!renderer.uiState().oledOff);
    CHECK(renderer.powerController().autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);

    // 2. On InStage gameplay view, OLED Off tap blanks screen and wake tap over Tracker tab is absorbed.
    eclipse_ds::CompanionSnapshot gameSnap{};
    gameSnap.phase = eclipse_ds::GamePhase::InStage;
    renderer.syncSnapshotState(gameSnap, 1.0f / 60.0f);
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::Map);

    const auto layout = eclipse_ds::computeCompanionLayout(kW, kH);
    CHECK(renderer.onTap(kW, kH, cx(layout.tabOledOff), cy(layout.tabOledOff), bridge));
    CHECK(renderer.powerController().isPureBlack());

    // Tap over Tracker tab while OLED Off -> wakes without switching tab from Map!
    CHECK(renderer.onTap(kW, kH, cx(layout.tabTracker), cy(layout.tabTracker), bridge));
    CHECK(!renderer.powerController().isPureBlack());
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::Map);

    // Next tap on Tracker switches cleanly.
    CHECK(renderer.onTap(kW, kH, cx(layout.tabTracker), cy(layout.tabTracker), bridge));
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::Tracker);

    // Auto-dim triggers after 15s idle, and tapping OLED Off button while auto-dimmed
    // restores brightness first rather than unexpectedly shutting the display off!
    for (int i = 0; i < 16; ++i) {
        renderer.syncSnapshotState(gameSnap, 1.0f);
    }
    CHECK(renderer.powerController().isAutoDimmed());
    CHECK(renderer.onTap(kW, kH, cx(layout.tabOledOff), cy(layout.tabOledOff), bridge));
    CHECK(!renderer.powerController().isAutoDimmed());
    CHECK(!renderer.powerController().isPureBlack());
    CHECK(std::fabs(renderer.powerController().currentLuminance() - 1.0f) < 1e-4f);
}

}  // namespace

int main() {
    testPhaseRouting();
    testGamePhaseClassification();
    testTitleAndFileSelectViewModels();
    testMemoryCardThreeSlotSaveExtraction();
    testFadeAlphaAndCutsceneDimmingCurves();
    testAutoDimTimerExpirationAndTouchReset();
    testOledOffPureBlackAndTapToWakeAbsorption();
    testContextViewsLayoutAndRendering();
    testRendererTouchRoutingAcrossContextAndGameplayViews();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d context/OLED assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: Context states & OLED power unit tests (0 failures)\n");
    return 0;
}
