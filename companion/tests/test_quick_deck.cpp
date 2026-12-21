#include "command_exec.h"
#include "eclipse_ds/bridge.h"
#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/context_state.h"
#include "eclipse_ds/hud_mode.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/map_tab.h"
#include "eclipse_ds/quick_deck.h"
#include "eclipse_ds/renderer.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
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

float midX(const eclipse_ds::Rect& r) { return r.x + r.w * 0.5f; }
float midY(const eclipse_ds::Rect& r) { return r.y + r.h * 0.5f; }

bool rectsOverlap(const eclipse_ds::Rect& a, const eclipse_ds::Rect& b) {
    if (a.w <= 0.0f || a.h <= 0.0f || b.w <= 0.0f || b.h <= 0.0f) return false;
    return a.x < b.x + b.w - 0.5f && a.x + a.w > b.x + 0.5f &&
           a.y < b.y + b.h - 0.5f && a.y + a.h > b.y + 0.5f;
}

bool rectInside(const eclipse_ds::Rect& inner, const eclipse_ds::Rect& outer) {
    return inner.x >= outer.x - 0.5f &&
           inner.y >= outer.y - 0.5f &&
           inner.x + inner.w <= outer.x + outer.w + 0.5f &&
           inner.y + inner.h <= outer.y + outer.h + 0.5f;
}

// --- Test Harness for Game-Thread Command Executor (command_exec.cpp) ---

struct FakeGameBackend {
    int hudModeSetCalls = 0;
    int lastHudModeArg = -1;

    int setFlagBoolCalls = 0;
    uint32_t lastFlagBoolId = 0;
    int lastFlagBoolVal = 0;

    int stageTransitionCalls = 0;
    uint8_t lastTargetArea = 0;
    uint8_t lastTargetEpisode = 0;

    int setCharCalls = 0;
    uint8_t activeChar = 0;

    int savePortableCalls = 0;
    int loadPortableCalls = 0;
    int saveExactCalls = 0;
    int loadExactCalls = 0;
    int lastSlot = -1;

    int openSettingsCalls = 0;

    // Live Eclipse extended flags (TFlagManager + 0x1F4, 0x90 bytes)
    std::array<uint8_t, eclipse_ds::kEclipseExtendedFlagsBytes> liveExtFlags{};
    // Saved portable sidecar per slot for round-trip verification
    std::array<std::vector<uint8_t>, eclipse_ds::kQuickDeckSaveSlots> slotExtras{};
};

int cbApplyHud(void* ud, int32_t mode) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->hudModeSetCalls;
    b->lastHudModeArg = mode;
    return 1;
}

void cbSetFlagBool(void* ud, uint32_t flagId, int val) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->setFlagBoolCalls;
    b->lastFlagBoolId = flagId;
    b->lastFlagBoolVal = val;
}

int cbTransitionStage(void* ud, uint8_t areaId, uint8_t episodeId) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->stageTransitionCalls;
    b->lastTargetArea = areaId;
    b->lastTargetEpisode = episodeId;
    return 1;
}

void cbSetActiveChar(void* ud, uint8_t charId) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->setCharCalls;
    b->activeChar = charId;
}

int cbSavePortable(void* ud, int slot, const uint8_t* extras, uint32_t extrasLen) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    if (slot < 0 || slot >= eclipse_ds::kQuickDeckSaveSlots) return 0;
    ++b->savePortableCalls;
    b->lastSlot = slot;
    if (extras && extrasLen > 0) {
        b->slotExtras[static_cast<size_t>(slot)].assign(extras, extras + extrasLen);
    }
    return 1;
}

int cbLoadPortable(void* ud, int slot, uint8_t* outExtras, uint32_t outCap, uint32_t* outLen) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    if (slot < 0 || slot >= eclipse_ds::kQuickDeckSaveSlots) return 0;
    const auto& saved = b->slotExtras[static_cast<size_t>(slot)];
    if (saved.empty() || saved.size() > outCap) return 0;
    ++b->loadPortableCalls;
    b->lastSlot = slot;
    std::memcpy(outExtras, saved.data(), saved.size());
    *outLen = static_cast<uint32_t>(saved.size());
    return 1;
}

int cbSaveExact(void* ud, int slot) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->saveExactCalls;
    b->lastSlot = slot;
    return 1;
}

int cbLoadExact(void* ud, int slot) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->loadExactCalls;
    b->lastSlot = slot;
    return 1;
}

void cbReadExtFlags(void* ud, uint8_t* outFlags90) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    std::memcpy(outFlags90, b->liveExtFlags.data(), eclipse_ds::kEclipseExtendedFlagsBytes);
}

void cbWriteExtFlags(void* ud, const uint8_t* flags90) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    std::memcpy(b->liveExtFlags.data(), flags90, eclipse_ds::kEclipseExtendedFlagsBytes);
}

void cbOpenSettings(void* ud) {
    auto* b = static_cast<FakeGameBackend*>(ud);
    ++b->openSettingsCalls;
}

EclipseDsCommandCallbacks makeCallbacks(FakeGameBackend& b) {
    EclipseDsCommandCallbacks cb{};
    cb.userData = &b;
    cb.applyTopHudMode = cbApplyHud;
    cb.setFlagBool = cbSetFlagBool;
    cb.transitionStage = cbTransitionStage;
    cb.setActiveCharacter = cbSetActiveChar;
    cb.savePortableSlot = cbSavePortable;
    cb.loadPortableSlot = cbLoadPortable;
    cb.saveExactSlot = cbSaveExact;
    cb.loadExactSlot = cbLoadExact;
    cb.readExtendedFlags90 = cbReadExtFlags;
    cb.writeExtendedFlags90 = cbWriteExtFlags;
    cb.openPortSettings = cbOpenSettings;
    return cb;
}

void testResetAreaAndHubReturnConfirmation() {
    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::OledPowerController powerCtrl;
    eclipse_ds::QuickDeckSlotStore slots;
    eclipse_ds::QuickDeckController deck;

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 2;  // Bianco Hills (non-hub)
    snap.episodeId = 3;
    snap.unlockedCharMask = eclipse_ds::kCharBitMario;

    const eclipse_ds::Rect card{12.0f, 100.0f, 596.0f, 360.0f};
    const float uiScale = 1.0f;

    // 1. Tapping Reset Area dispatches CommandType::ResetArea immediately.
    const auto layout0 = deck.computeLayout(card, uiScale);
    CHECK(layout0.resetAreaButton.w > 0.0f && layout0.resetAreaButton.h > 0.0f);
    CHECK(deck.onTap(card, uiScale, midX(layout0.resetAreaButton), midY(layout0.resetAreaButton),
                     snap, bridge, powerCtrl, slots));
    eclipse_ds::CompanionCommand cmd{};
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::ResetArea);

    // 2. Tapping Return to Hub while InStage outside hub requires confirmation first.
    CHECK(eclipse_ds::needsHubReturnConfirmation(snap));
    CHECK(!deck.isHubConfirmPending());
    CHECK(deck.onTap(card, uiScale, midX(layout0.returnHubButton), midY(layout0.returnHubButton),
                     snap, bridge, powerCtrl, slots));
    CHECK(deck.isHubConfirmPending());
    CHECK(!bridge.popCommand(cmd));

    // 3. Tapping Cancel clears confirmation without dispatching ReturnToHub.
    const auto layoutConfirm = deck.computeLayout(card, uiScale);
    CHECK(layoutConfirm.hubConfirmYesButton.w > 0.0f);
    CHECK(layoutConfirm.hubConfirmCancelButton.w > 0.0f);
    CHECK(deck.onTap(card, uiScale,
                     midX(layoutConfirm.hubConfirmCancelButton),
                     midY(layoutConfirm.hubConfirmCancelButton),
                     snap, bridge, powerCtrl, slots));
    CHECK(!deck.isHubConfirmPending());
    CHECK(!bridge.popCommand(cmd));

    // 4. Tapping Return to Hub again and then Confirm dispatches ReturnToHub.
    CHECK(deck.onTap(card, uiScale, midX(layout0.returnHubButton), midY(layout0.returnHubButton),
                     snap, bridge, powerCtrl, slots));
    CHECK(deck.isHubConfirmPending());
    CHECK(deck.onTap(card, uiScale,
                     midX(layoutConfirm.hubConfirmYesButton),
                     midY(layoutConfirm.hubConfirmYesButton),
                     snap, bridge, powerCtrl, slots));
    CHECK(!deck.isHubConfirmPending());
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::ReturnToHub);

    // 5. Hub stages (Delfino Plaza=1, Daisy Cruiser=68, Peach's Castle=77) do not need confirmation.
    CHECK(eclipse_ds::isHubStage(1));
    CHECK(eclipse_ds::isHubStage(68));
    CHECK(eclipse_ds::isHubStage(77));
    CHECK(!eclipse_ds::isHubStage(2));
    CHECK(!eclipse_ds::isHubStage(61));

    snap.stageId = 68;
    CHECK(!eclipse_ds::needsHubReturnConfirmation(snap));
    CHECK(deck.onTap(card, uiScale, midX(layout0.returnHubButton), midY(layout0.returnHubButton),
                     snap, bridge, powerCtrl, slots));
    CHECK(!deck.isHubConfirmPending());
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::ReturnToHub);

    // 6. Reset Area root world resolution matches Eclipse sub-stages/bosses/ex-stages.
    CHECK(eclipse_ds::resolveResetAreaRootStage(55, 2) == 2);
    CHECK(eclipse_ds::resolveResetAreaRootStage(46, 2) == 2);
    CHECK(eclipse_ds::resolveResetAreaRootStage(65, 64) == 64);
    CHECK(eclipse_ds::resolveResetAreaRootStage(84, 64) == 64);
    CHECK(eclipse_ds::resolveResetAreaRootStage(81, 61) == 61);
    CHECK(eclipse_ds::resolveResetAreaRootStage(79, 62) == 62);
    CHECK(eclipse_ds::resolveResetAreaRootStage(67, 8) == 8);
    CHECK(eclipse_ds::resolveResetAreaRootStage(13, 5) == 5);
    CHECK(eclipse_ds::resolveResetAreaRootStage(7, 6) == 6);
    CHECK(eclipse_ds::resolveResetAreaRootStage(16, 9) == 9);
}

void testPortableSaveSlotsAndExtendedFlagsSerialization() {
    // 1. Round-trip EclipsePortableExtras (0x90 bytes at TFlagManager + 0x1F4 + activeCharacter).
    eclipse_ds::EclipsePortableExtras original{};
    original.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Piantissimo);
    for (size_t i = 0; i < original.extendedFlags.size(); ++i) {
        original.extendedFlags[i] = static_cast<uint8_t>((i * 37u + 0xA5u) & 0xFFu);
    }

    const std::vector<uint8_t> bytes = eclipse_ds::serializeEclipsePortableExtras(original);
    CHECK(bytes.size() == 160u);

    eclipse_ds::EclipsePortableExtras decoded{};
    CHECK(eclipse_ds::deserializeEclipsePortableExtras(bytes.data(), bytes.size(), decoded));
    CHECK(decoded.activeCharacter == original.activeCharacter);
    CHECK(decoded.extendedFlags == original.extendedFlags);

    // Corruption, truncation, bad magic, and invalid character ID are rejected.
    std::vector<uint8_t> badCrc = bytes;
    badCrc[40] ^= 0x01u;
    CHECK(!eclipse_ds::deserializeEclipsePortableExtras(badCrc.data(), badCrc.size(), decoded));
    CHECK(!eclipse_ds::deserializeEclipsePortableExtras(bytes.data(), bytes.size() - 1u, decoded));

    std::vector<uint8_t> badMagic = bytes;
    badMagic[0] = 'X';
    CHECK(!eclipse_ds::deserializeEclipsePortableExtras(badMagic.data(), badMagic.size(), decoded));

    // C ABI wrapper round-trip.
    uint8_t cBuf[256] = {};
    uint32_t cLen = 0;
    CHECK(eclipse_ds_serialize_eclipse_extras_raw(
              static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi),
              original.extendedFlags.data(),
              cBuf, sizeof(cBuf), &cLen) == 1);
    CHECK(cLen == 160u);
    uint8_t outChar = 0;
    std::array<uint8_t, eclipse_ds::kEclipseExtendedFlagsBytes> outFlags{};
    CHECK(eclipse_ds_deserialize_eclipse_extras_raw(cBuf, cLen, &outChar, outFlags.data()) == 1);
    CHECK(outChar == static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi));
    CHECK(outFlags == original.extendedFlags);

    // 2. QuickDeckSlotStore metadata + thumbnail storage and UI Save/Load dispatch.
    eclipse_ds::QuickDeckSlotStore store;
    CHECK(store.generation() == 0u);
    eclipse_ds::QuickDeckSlotInfo slot0{};
    slot0.occupied = true;
    slot0.stageId = 61;
    slot0.episodeId = 2;
    slot0.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi);
    slot0.shines = 152;
    slot0.blueCoins = 244;
    slot0.stageName = "Erto Rock";
    slot0.timestampText = "Today 8:15 PM";
    slot0.thumbnail.width = 4;
    slot0.thumbnail.height = 4;
    slot0.thumbnail.rgba.assign(4 * 4 * 4, 0xCCu);
    store.setSlot(0, slot0);
    CHECK(store.generation() == 1u);

    eclipse_ds::QuickDeckSlotInfo readBack{};
    CHECK(store.getSlot(0, readBack));
    CHECK(readBack.stageName == "Erto Rock");
    CHECK(readBack.thumbnail.width == 4 && readBack.thumbnail.height == 4);
    CHECK(!store.getSlot(1, readBack));

    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::OledPowerController powerCtrl;
    eclipse_ds::QuickDeckController deck;
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 61;
    const eclipse_ds::Rect card{12.0f, 100.0f, 596.0f, 360.0f};
    const auto layout = deck.computeLayout(card, 1.0f);

    // Save on slot 1 dispatches SavePortableState(1).
    CHECK(deck.onTap(card, 1.0f, midX(layout.slots[1].saveButton), midY(layout.slots[1].saveButton),
                     snap, bridge, powerCtrl, store));
    eclipse_ds::CompanionCommand cmd{};
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SavePortableState);
    CHECK(cmd.arg0 == 1);

    // Load on empty slot 1 does NOT dispatch LoadPortableState.
    CHECK(deck.onTap(card, 1.0f, midX(layout.slots[1].loadButton), midY(layout.slots[1].loadButton),
                     snap, bridge, powerCtrl, store));
    CHECK(!bridge.popCommand(cmd));

    // Load on occupied slot 0 dispatches LoadPortableState(0).
    CHECK(deck.onTap(card, 1.0f, midX(layout.slots[0].loadButton), midY(layout.slots[0].loadButton),
                     snap, bridge, powerCtrl, store));
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::LoadPortableState);
    CHECK(cmd.arg0 == 0);
}

void testExperimentalExactStatesInSettingsOverlayAndGameRejection() {
    namespace fs = std::filesystem;
    const fs::path tempRoot = fs::temp_directory_path() /
        ("eclipse_ds_qd_settings_test_" + std::to_string(static_cast<long>(::getpid())));
    std::error_code ec;
    fs::remove_all(tempRoot, ec);
    const std::string cfgPath = (tempRoot / "eclipse_ds.cfg").string();

    eclipse_ds::HudModeController hudCfg(cfgPath);
    hudCfg.loadFromDisk();

    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::OledPowerController powerCtrl;
    eclipse_ds::MapCameraState mapCam{};
    eclipse_ds::QuickDeckSlotStore store;
    eclipse_ds::QuickDeckController deck;

    // Hidden by default on Quick Deck, Settings, and CompanionBridge.
    CHECK(!deck.isExperimentalExactStatesEnabled());
    CHECK(!deck.isSettingsOpen());
    CHECK(!bridge.isExperimentalExactStatesEnabled());

    const eclipse_ds::Rect card{12.0f, 100.0f, 596.0f, 360.0f};
    const auto hiddenLayout = deck.computeLayout(card, 1.0f);
    CHECK(hiddenLayout.experimentalWarningBanner.w == 0.0f);
    for (int i = 0; i < eclipse_ds::kQuickDeckSaveSlots; ++i) {
        CHECK(hiddenLayout.slots[static_cast<size_t>(i)].exactSaveButton.w == 0.0f);
        CHECK(hiddenLayout.slots[static_cast<size_t>(i)].exactLoadButton.w == 0.0f);
    }

    // Populate slot 0 with an exact state so we can test LoadExactState once opted in via Settings.
    eclipse_ds::QuickDeckSlotInfo slot0{};
    slot0.occupied = true;
    slot0.hasExact = true;
    slot0.stageName = "Bianco Hills";
    store.setSlot(0, slot0);

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 2;

    // 1. Tapping SETTINGS on Quick Deck opens the live in-companion Settings overlay (does NOT leave game).
    CHECK(deck.onTap(card, 1.0f,
                     midX(hiddenLayout.portSettingsButton),
                     midY(hiddenLayout.portSettingsButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(deck.isSettingsOpen());
    eclipse_ds::CompanionCommand cmd{};
    CHECK(!bridge.popCommand(cmd));

    // 2. Inside Settings overlay: test Top HUD Mode, Auto-Dim, Map Default Rotation, and Experimental Exact toggle.
    const auto settingsLayout = deck.computeSettingsLayout(card, 1.0f);
    CHECK(settingsLayout.experimentalWarningBanner.w > 0.0f);
    CHECK(settingsLayout.hudModeButton.w > 0.0f);
    CHECK(settingsLayout.autoDimButton.w > 0.0f);
    CHECK(settingsLayout.mapRotationButton.w > 0.0f);
    CHECK(settingsLayout.experimentalExactButton.w > 0.0f);
    CHECK(settingsLayout.closeButton.w > 0.0f);

    // Toggle Top HUD Mode -> emits SetTopHudMode(ClassicTop)
    bridge.setRequestedTopHudMode(eclipse_ds::TopHudMode::CleanTop);
    CHECK(deck.onTap(card, 1.0f, midX(settingsLayout.hudModeButton), midY(settingsLayout.hudModeButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SetTopHudMode);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));

    // Cycle Auto-Dim -> Off -> 15s and persists to eclipse_ds.cfg
    CHECK(powerCtrl.autoDimPreset() == eclipse_ds::AutoDimPreset::Off);
    CHECK(deck.onTap(card, 1.0f, midX(settingsLayout.autoDimButton), midY(settingsLayout.autoDimButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(powerCtrl.autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);
    CHECK(hudCfg.autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);

    // Toggle Map Default Rotation -> NorthUp -> HeadingUp and persists to eclipse_ds.cfg
    CHECK(mapCam.orientation == eclipse_ds::MapOrientation::NorthUp);
    CHECK(deck.onTap(card, 1.0f, midX(settingsLayout.mapRotationButton), midY(settingsLayout.mapRotationButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(mapCam.orientation == eclipse_ds::MapOrientation::HeadingUp);
    CHECK(hudCfg.mapDefaultOrientation() == eclipse_ds::MapOrientation::HeadingUp);

    // Opt in to Experimental Exact Save States inside Settings -> updates bridge & persists to eclipse_ds.cfg!
    CHECK(deck.onTap(card, 1.0f,
                     midX(settingsLayout.experimentalExactButton),
                     midY(settingsLayout.experimentalExactButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(deck.isExperimentalExactStatesEnabled());
    CHECK(bridge.isExperimentalExactStatesEnabled());
    CHECK(hudCfg.experimentalExactStates());

    // Verify all persisted Settings survive reload from disk!
    {
        eclipse_ds::HudModeController reloaded(cfgPath);
        CHECK(reloaded.loadFromDisk());
        CHECK(reloaded.experimentalExactStates());
        CHECK(reloaded.autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);
        CHECK(reloaded.mapDefaultOrientation() == eclipse_ds::MapOrientation::HeadingUp);
    }

    // Close Settings overlay -> returns to Quick Deck where EX SAVE / EX LOAD & warning are now visible.
    CHECK(deck.onTap(card, 1.0f, midX(settingsLayout.closeButton), midY(settingsLayout.closeButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(!deck.isSettingsOpen());

    const auto shownLayout = deck.computeLayout(card, 1.0f);
    CHECK(shownLayout.experimentalWarningBanner.w > 0.0f);
    CHECK(shownLayout.slots[0].exactSaveButton.w > 0.0f);
    CHECK(shownLayout.slots[0].exactLoadButton.w > 0.0f);

    CHECK(deck.onTap(card, 1.0f,
                     midX(shownLayout.slots[0].exactSaveButton),
                     midY(shownLayout.slots[0].exactSaveButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SaveExactState);
    CHECK(cmd.arg0 == 0);

    CHECK(deck.onTap(card, 1.0f,
                     midX(shownLayout.slots[0].exactLoadButton),
                     midY(shownLayout.slots[0].exactLoadButton),
                     snap, bridge, powerCtrl, store, &mapCam, &hudCfg));
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::LoadExactState);
    CHECK(cmd.arg0 == 0);

    // Game-thread executor MUST REJECT SaveExactState / LoadExactState whenever experimental == 0!
    FakeGameBackend backend{};
    EclipseDsCommandCallbacks cb = makeCallbacks(backend);
    EclipseDsLiveGameState live{};
    live.inStageReady = 1;
    live.stageId = 2;
    live.episodeId = 1;
    live.unlockedCharMask = eclipse_ds::kCharBitMario;
    live.experimentalExactStates = 0;

    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SaveExactState), 0, &live, &cb) == 0);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::LoadExactState), 0, &live, &cb) == 0);
    CHECK(backend.saveExactCalls == 0);
    CHECK(backend.loadExactCalls == 0);

    // When experimentalExactStates == 1 on the game thread, exact commands execute.
    live.experimentalExactStates = 1;
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SaveExactState), 2, &live, &cb) == 1);
    CHECK(backend.saveExactCalls == 1 && backend.lastSlot == 2);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::LoadExactState), 2, &live, &cb) == 1);
    CHECK(backend.loadExactCalls == 1 && backend.lastSlot == 2);

    fs::remove_all(tempRoot, ec);
}

void testCharacterSwitcherFilteringAndGameThreadValidation() {
    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::OledPowerController powerCtrl;
    eclipse_ds::QuickDeckSlotStore store;
    eclipse_ds::QuickDeckController deck;

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 1;  // Delfino Plaza
    snap.episodeId = 2;
    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Mario);
    snap.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;  // Piantissimo & Shadow locked

    const auto chars = eclipse_ds::buildQuickDeckCharacters(snap);
    CHECK(chars[0].unlocked && chars[0].active);
    CHECK(chars[1].unlocked && !chars[1].active);
    CHECK(!chars[2].unlocked && !chars[2].active);
    CHECK(!chars[3].unlocked && !chars[3].active);

    const eclipse_ds::Rect card{12.0f, 100.0f, 596.0f, 360.0f};
    const auto layout = deck.computeLayout(card, 1.0f);
    eclipse_ds::CompanionCommand cmd{};

    // Tapping locked Piantissimo (2) or Shadow Mario (3) MUST NOT emit SwapCharacter.
    CHECK(deck.onTap(card, 1.0f, midX(layout.characterButtons[2]), midY(layout.characterButtons[2]),
                     snap, bridge, powerCtrl, store));
    CHECK(!bridge.popCommand(cmd));
    CHECK(deck.onTap(card, 1.0f, midX(layout.characterButtons[3]), midY(layout.characterButtons[3]),
                     snap, bridge, powerCtrl, store));
    CHECK(!bridge.popCommand(cmd));

    // Tapping already-active Mario (0) does not emit redundant swap reload.
    CHECK(deck.onTap(card, 1.0f, midX(layout.characterButtons[0]), midY(layout.characterButtons[0]),
                     snap, bridge, powerCtrl, store));
    CHECK(!bridge.popCommand(cmd));

    // Tapping unlocked Luigi (1) mid-stage shows inline stage-reload confirmation first!
    CHECK(deck.onTap(card, 1.0f, midX(layout.characterButtons[1]), midY(layout.characterButtons[1]),
                     snap, bridge, powerCtrl, store));
    CHECK(deck.isCharSwapConfirmPending());
    CHECK(deck.pendingSwapCharacter() == eclipse_ds::CharacterId::Luigi);
    CHECK(!bridge.popCommand(cmd));

    // Tapping Cancel dismisses confirmation without emitting SwapCharacter.
    const auto swapConfirmLayout = deck.computeLayout(card, 1.0f);
    CHECK(swapConfirmLayout.charSwapConfirmBanner.w > 0.0f);
    CHECK(swapConfirmLayout.charSwapConfirmYesButton.w > 0.0f);
    CHECK(swapConfirmLayout.charSwapConfirmCancelButton.w > 0.0f);
    CHECK(deck.onTap(card, 1.0f,
                     midX(swapConfirmLayout.charSwapConfirmCancelButton),
                     midY(swapConfirmLayout.charSwapConfirmCancelButton),
                     snap, bridge, powerCtrl, store));
    CHECK(!deck.isCharSwapConfirmPending());
    CHECK(!bridge.popCommand(cmd));

    // Tapping Luigi again and confirming dispatches SwapCharacter(1) and shows visible status toast!
    CHECK(deck.onTap(card, 1.0f, midX(layout.characterButtons[1]), midY(layout.characterButtons[1]),
                     snap, bridge, powerCtrl, store));
    CHECK(deck.isCharSwapConfirmPending());
    CHECK(deck.onTap(card, 1.0f,
                     midX(swapConfirmLayout.charSwapConfirmYesButton),
                     midY(swapConfirmLayout.charSwapConfirmYesButton),
                     snap, bridge, powerCtrl, store));
    CHECK(!deck.isCharSwapConfirmPending());
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SwapCharacter);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::CharacterId::Luigi));
    CHECK(deck.statusToastAlpha() > 0.9f);
    CHECK(!deck.statusMessage().empty());
    deck.tick(4.0f);
    CHECK(deck.statusToastAlpha() == 0.0f);

    // Game-thread executor strictly enforces LIVE save unlock flags (even if UI were bypassed!).
    FakeGameBackend backend{};
    EclipseDsCommandCallbacks cb = makeCallbacks(backend);
    EclipseDsLiveGameState live{};
    live.inStageReady = 1;
    live.stageId = 61;   // Erto Rock
    live.episodeId = 4;
    live.activeCharacter = 0;
    live.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;

    // Reject locked Piantissimo (2), Shadow Mario (3), and out-of-range (99, -1).
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SwapCharacter), 2, &live, &cb) == 0);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SwapCharacter), 3, &live, &cb) == 0);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SwapCharacter), 99, &live, &cb) == 0);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SwapCharacter), -1, &live, &cb) == 0);
    CHECK(backend.setCharCalls == 0);
    CHECK(backend.stageTransitionCalls == 0);

    // Valid unlocked Luigi (1) sets active character AND triggers clean reload of current stage/ep.
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SwapCharacter), 1, &live, &cb) == 1);
    CHECK(backend.setCharCalls == 1 && backend.activeChar == 1);
    CHECK(backend.stageTransitionCalls == 1);
    CHECK(backend.lastTargetArea == 61 && backend.lastTargetEpisode == 4);
}

void testGameThreadActionsAndPortableStateRoundTrip() {
    FakeGameBackend backend{};
    EclipseDsCommandCallbacks cb = makeCallbacks(backend);
    EclipseDsLiveGameState live{};
    live.inStageReady = 1;
    live.stageId = 65;   // Hotel Lacrima Inside
    live.prevStageId = 64;
    live.episodeId = 3;
    live.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Piantissimo);
    live.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitPiantissimo;

    // 1. Reset Area: sets flag 0x50010 = true and transitions to root world (64 = Lacrima) with ep=0xFF.
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::ResetArea), 0, &live, &cb) == 1);
    CHECK(backend.setFlagBoolCalls == 1);
    CHECK(backend.lastFlagBoolId == 0x50010u && backend.lastFlagBoolVal == 1);
    CHECK(backend.stageTransitionCalls == 1);
    CHECK(backend.lastTargetArea == 64 && backend.lastTargetEpisode == 0xFF);

    // 2. Return to Hub: transitions safely to Delfino Plaza (area=1, ep=0xFF).
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::ReturnToHub), 0, &live, &cb) == 1);
    CHECK(backend.stageTransitionCalls == 2);
    CHECK(backend.lastTargetArea == 1 && backend.lastTargetEpisode == 0xFF);

    // 3. Portable Save & Load preserves 0x90-byte extended Eclipse flags (+0x1F4) + activeCharacter.
    for (size_t i = 0; i < backend.liveExtFlags.size(); ++i) {
        backend.liveExtFlags[i] = static_cast<uint8_t>((i ^ 0x5Au) & 0xFFu);
    }
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SavePortableState), 1, &live, &cb) == 1);
    CHECK(backend.savePortableCalls == 1 && backend.lastSlot == 1);

    // Mutate live flags & character, then load slot 1 -> restores BOTH!
    const auto expectedFlags = backend.liveExtFlags;
    backend.liveExtFlags.fill(0u);
    backend.activeChar = 0;
    live.activeCharacter = 0;
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::LoadPortableState), 1, &live, &cb) == 1);
    CHECK(backend.loadPortableCalls == 1 && backend.lastSlot == 1);
    CHECK(backend.liveExtFlags == expectedFlags);
    CHECK(backend.activeChar == static_cast<uint8_t>(eclipse_ds::CharacterId::Piantissimo));

    // 4. OpenPortSettings invokes openPortSettings callback.
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::OpenPortSettings), 0, &live, &cb) == 1);
    CHECK(backend.openSettingsCalls == 1);

    // 5. SetTopHudMode forwards valid modes and rejects invalid ones.
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SetTopHudMode), 1, &live, &cb) == 1);
    CHECK(backend.hudModeSetCalls == 1 && backend.lastHudModeArg == 1);
    CHECK(eclipse_ds_exec_command_with_callbacks(
              static_cast<uint8_t>(eclipse_ds::CommandType::SetTopHudMode), 7, &live, &cb) == 0);
}

void testUtilityControlsRendererWiringAndLayoutInvariants() {
    eclipse_ds::CompanionBridge bridge;
    bridge.setSecondaryDisplayActive(true);
    bridge.setRequestedTopHudMode(eclipse_ds::TopHudMode::CleanTop);

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 2;
    snap.episodeId = 1;
    snap.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;
    snap.secondaryDisplayActive = true;
    snap.effectiveTopHud = eclipse_ds::TopHudMode::CleanTop;
    bridge.publishSnapshot(snap);

    eclipse_ds::CompanionRenderer renderer;
    const auto compLayout = eclipse_ds::computeCompanionLayout(620, 540);
    // Switch to Quick Deck tab via renderer.onTap
    CHECK(renderer.onTap(620, 540, midX(compLayout.tabQuickDeck), midY(compLayout.tabQuickDeck), bridge));
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::QuickDeck);

    // Compute Quick Deck layout for the content card & confirm HUD toggle matches layout.quickDeckHudToggle.
    const float pad = 12.0f * compLayout.uiScale;
    const eclipse_ds::Rect card{
        compLayout.content.x + pad,
        compLayout.content.y + pad * 0.5f,
        compLayout.content.w - 2.0f * pad,
        compLayout.content.h - pad,
    };
    const auto deckLayout = renderer.quickDeck().computeLayout(card, compLayout.uiScale);
    CHECK(compLayout.quickDeckHudToggle.x == deckLayout.hudModeButton.x);
    CHECK(compLayout.quickDeckHudToggle.y == deckLayout.hudModeButton.y);
    CHECK(compLayout.quickDeckHudToggle.w == deckLayout.hudModeButton.w);
    CHECK(compLayout.quickDeckHudToggle.h == deckLayout.hudModeButton.h);

    // Tap Top HUD toggle -> SetTopHudMode(ClassicTop)
    CHECK(renderer.onTap(620, 540, midX(deckLayout.hudModeButton), midY(deckLayout.hudModeButton), bridge));
    eclipse_ds::CompanionCommand cmd{};
    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SetTopHudMode);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));

    // Tap Auto-Dim -> cycles Off -> Sec15
    CHECK(renderer.powerController().autoDimPreset() == eclipse_ds::AutoDimPreset::Off);
    CHECK(renderer.onTap(620, 540, midX(deckLayout.autoDimButton), midY(deckLayout.autoDimButton), bridge));
    CHECK(renderer.powerController().autoDimPreset() == eclipse_ds::AutoDimPreset::Sec15);

    // Tap SETTINGS -> opens live in-companion Settings overlay (does NOT leave game).
    CHECK(!renderer.quickDeck().isSettingsOpen());
    CHECK(renderer.onTap(620, 540, midX(deckLayout.portSettingsButton), midY(deckLayout.portSettingsButton), bridge));
    CHECK(renderer.quickDeck().isSettingsOpen());
    CHECK(!bridge.popCommand(cmd));

    // Inside Settings overlay, toggling Map Rotation updates renderer.mapCamera().orientation immediately!
    const auto settingsLay = renderer.quickDeck().computeSettingsLayout(card, compLayout.uiScale);
    CHECK(renderer.mapCamera().orientation == eclipse_ds::MapOrientation::NorthUp);
    CHECK(renderer.onTap(620, 540, midX(settingsLay.mapRotationButton), midY(settingsLay.mapRotationButton), bridge));
    CHECK(renderer.mapCamera().orientation == eclipse_ds::MapOrientation::HeadingUp);

    // Close Settings overlay cleanly.
    CHECK(renderer.onTap(620, 540, midX(settingsLay.closeButton), midY(settingsLay.closeButton), bridge));
    CHECK(!renderer.quickDeck().isSettingsOpen());

    // Layout invariants across AYN Thor (620x540, 1240x1080), 16:9 (960x540), 1:1 (540x540).
    const std::pair<int, int> sizes[] = {{620, 540}, {1240, 1080}, {960, 540}, {540, 540}};
    for (const auto& sz : sizes) {
        const auto cl = eclipse_ds::computeCompanionLayout(sz.first, sz.second);
        const float cp = std::max(8.0f, 12.0f * cl.uiScale);
        const eclipse_ds::Rect cc{cl.content.x + cp, cl.content.y + cp * 0.5f,
                                  cl.content.w - 2.0f * cp, cl.content.h - cp};
        for (int expMode = 0; expMode <= 1; ++expMode) {
            const auto ql = eclipse_ds::computeQuickDeckLayout(cc, cl.uiScale, false, false, expMode != 0);
            const eclipse_ds::Rect topLevel[] = {
                ql.hudModeButton, ql.autoDimButton, ql.portSettingsButton,
                ql.resetAreaButton, ql.returnHubButton,
                ql.characterButtons[0], ql.characterButtons[1],
                ql.characterButtons[2], ql.characterButtons[3],
                ql.slots[0].card, ql.slots[1].card, ql.slots[2].card,
            };
            for (size_t i = 0; i < sizeof(topLevel) / sizeof(topLevel[0]); ++i) {
                CHECK(topLevel[i].w > 0.0f && topLevel[i].h > 0.0f);
                CHECK(rectInside(topLevel[i], cc));
                for (size_t j = i + 1; j < sizeof(topLevel) / sizeof(topLevel[0]); ++j) {
                    CHECK(!rectsOverlap(topLevel[i], topLevel[j]));
                }
            }
            if (expMode) {
                CHECK(ql.experimentalWarningBanner.w > 0.0f);
                CHECK(rectInside(ql.experimentalWarningBanner, cc));
                CHECK(!rectsOverlap(ql.slots[0].card, ql.experimentalWarningBanner));
            } else {
                CHECK(ql.experimentalWarningBanner.w == 0.0f);
            }
        }

        // Settings overlay layout invariants: every control fits inside cc with zero overlap.
        const auto sl = eclipse_ds::computeSettingsOverlayLayout(cc, cl.uiScale);
        const eclipse_ds::Rect settingsRects[] = {
            sl.closeButton, sl.hudModeButton, sl.autoDimButton,
            sl.mapRotationButton, sl.experimentalExactButton, sl.experimentalWarningBanner,
        };
        for (size_t i = 0; i < sizeof(settingsRects) / sizeof(settingsRects[0]); ++i) {
            CHECK(settingsRects[i].w > 0.0f && settingsRects[i].h > 0.0f);
            CHECK(rectInside(settingsRects[i], cc));
            for (size_t j = i + 1; j < sizeof(settingsRects) / sizeof(settingsRects[0]); ++j) {
                CHECK(!rectsOverlap(settingsRects[i], settingsRects[j]));
            }
        }
    }
}

}  // namespace

int main() {
    testResetAreaAndHubReturnConfirmation();
    testPortableSaveSlotsAndExtendedFlagsSerialization();
    testExperimentalExactStatesInSettingsOverlayAndGameRejection();
    testCharacterSwitcherFilteringAndGameThreadValidation();
    testGameThreadActionsAndPortableStateRoundTrip();
    testUtilityControlsRendererWiringAndLayoutInvariants();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d Quick Deck assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: Quick Deck unit tests (0 failures)\n");
    return 0;
}
