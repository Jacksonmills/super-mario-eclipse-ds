#include "eclipse_ds/bridge.h"
#include "eclipse_ds/bridge_c.h"
#include "eclipse_ds/character_meta.h"
#include "eclipse_ds/disc_assets.h"
#include "eclipse_ds/hud_strip.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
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

void testDefaultSnapshotAndPublishRead() {
    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::CompanionSnapshot initial = bridge.readSnapshot();
    CHECK(initial.frameSeq == 0);
    CHECK(initial.phase == eclipse_ds::GamePhase::Boot);
    CHECK(initial.effectiveTopHud == eclipse_ds::TopHudMode::ClassicTop);
    CHECK(!initial.secondaryDisplayActive);

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.fadeAlpha = 0.25f;
    snap.stageId = 61;  // Erto Rock
    snap.episodeId = 2;
    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi);
    snap.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;
    snap.playerX = 123.5f;
    snap.playerY = 45.0f;
    snap.playerZ = -678.25f;
    snap.playerYawRad = 1.57f;
    snap.health = 6;
    snap.lives = 12;
    snap.coins = 84;
    snap.redCoins = 5;
    snap.redCoinsActive = true;
    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Rocket);
    snap.fluddWaterRatio = 0.72f;
    snap.hasFludd = true;
    snap.stageShineGot = 7;
    snap.stageShineTotal = 11;
    snap.stageBlueGot = 14;
    snap.stageBlueTotal = 20;
    snap.totalShines = 145;
    snap.totalBlueCoins = 285;
    snap.secondaryDisplayActive = true;
    snap.effectiveTopHud = eclipse_ds::TopHudMode::CleanTop;
    std::snprintf(snap.stageName, sizeof(snap.stageName), "%s", "Erto Rock");

    bridge.publishSnapshot(snap);
    eclipse_ds::CompanionSnapshot out = bridge.readSnapshot();
    CHECK(out.frameSeq == 1);
    CHECK(out.phase == eclipse_ds::GamePhase::InStage);
    CHECK(out.stageId == 61);
    CHECK(out.episodeId == 2);
    CHECK(out.activeCharacter == static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi));
    CHECK(out.health == 6);
    CHECK(out.lives == 12);
    CHECK(out.coins == 84);
    CHECK(out.redCoins == 5);
    CHECK(out.redCoinsActive);
    CHECK(out.totalShines == 145);
    CHECK(out.totalBlueCoins == 285);
    CHECK(std::strcmp(out.stageName, "Erto Rock") == 0);

    bridge.publishSnapshot(snap);
    CHECK(bridge.readSnapshot().frameSeq == 2);
}

void testEclipse240ShineAnd420BlueCoinBitmasks() {
    eclipse_ds::CompanionSnapshot snap{};

    // Out-of-range IDs are safely ignored and report false.
    eclipse_ds::setShineBit(snap, 240, true);
    eclipse_ds::setBlueCoinBit(snap, 420, true);
    CHECK(!eclipse_ds::hasShineBit(snap, 240));
    CHECK(!eclipse_ds::hasBlueCoinBit(snap, 420));
    CHECK(eclipse_ds::countShineBits(snap) == 0);
    CHECK(eclipse_ds::countBlueCoinBits(snap) == 0);

    // Boundary & Eclipse-extended indices (vanilla 0..119, Eclipse 120..239).
    eclipse_ds::setShineBit(snap, 0, true);
    eclipse_ds::setShineBit(snap, 119, true);
    eclipse_ds::setShineBit(snap, 120, true);
    eclipse_ds::setShineBit(snap, 239, true);
    CHECK(eclipse_ds::hasShineBit(snap, 0));
    CHECK(eclipse_ds::hasShineBit(snap, 119));
    CHECK(eclipse_ds::hasShineBit(snap, 120));
    CHECK(eclipse_ds::hasShineBit(snap, 239));
    CHECK(!eclipse_ds::hasShineBit(snap, 121));
    CHECK(eclipse_ds::countShineBits(snap) == 4);

    // Clear one shine bit.
    eclipse_ds::setShineBit(snap, 120, false);
    CHECK(!eclipse_ds::hasShineBit(snap, 120));
    CHECK(eclipse_ds::countShineBits(snap) == 3);

    // Full 240 Shines and 420 Blue Coins.
    for (uint16_t i = 0; i < eclipse_ds::kEclipseTotalShines; ++i) {
        eclipse_ds::setShineBit(snap, i, true);
    }
    for (uint16_t i = 0; i < eclipse_ds::kEclipseTotalBlueCoins; ++i) {
        eclipse_ds::setBlueCoinBit(snap, i, true);
    }
    CHECK(eclipse_ds::countShineBits(snap) == 240);
    CHECK(eclipse_ds::countBlueCoinBits(snap) == 420);
    CHECK(eclipse_ds::hasBlueCoinBit(snap, 0));
    CHECK(eclipse_ds::hasBlueCoinBit(snap, 239));
    CHECK(eclipse_ds::hasBlueCoinBit(snap, 240));
    CHECK(eclipse_ds::hasBlueCoinBit(snap, 419));
}

void testCleanTopFallbackWhenSingleScreen() {
    CHECK(eclipse_ds::resolveEffectiveTopHud(eclipse_ds::TopHudMode::CleanTop, true) ==
          eclipse_ds::TopHudMode::CleanTop);
    CHECK(eclipse_ds::resolveEffectiveTopHud(eclipse_ds::TopHudMode::ClassicTop, true) ==
          eclipse_ds::TopHudMode::ClassicTop);
    // Clean Top MUST suspend automatically when no secondary display is active.
    CHECK(eclipse_ds::resolveEffectiveTopHud(eclipse_ds::TopHudMode::CleanTop, false) ==
          eclipse_ds::TopHudMode::ClassicTop);
    CHECK(eclipse_ds::resolveEffectiveTopHud(eclipse_ds::TopHudMode::ClassicTop, false) ==
          eclipse_ds::TopHudMode::ClassicTop);
}

void testCommandQueueAndProgressionValidation() {
    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::CompanionCommand cmd{};
    CHECK(!bridge.popCommand(cmd));

    CHECK(bridge.pushCommand({eclipse_ds::CommandType::SetTopHudMode,
                              static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop)}));
    CHECK(bridge.pushCommand({eclipse_ds::CommandType::ResetArea, 0}));
    CHECK(bridge.pushCommand({eclipse_ds::CommandType::SwapCharacter,
                              static_cast<int32_t>(eclipse_ds::CharacterId::Luigi)}));

    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SetTopHudMode);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::TopHudMode::ClassicTop));

    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::ResetArea);

    CHECK(bridge.popCommand(cmd));
    CHECK(cmd.type == eclipse_ds::CommandType::SwapCharacter);
    CHECK(cmd.arg0 == static_cast<int32_t>(eclipse_ds::CharacterId::Luigi));
    CHECK(!bridge.popCommand(cmd));

    // Progression-faithful command validation on the game side.
    eclipse_ds::CompanionSnapshot snap{};
    snap.unlockedCharMask = eclipse_ds::kCharBitMario | eclipse_ds::kCharBitLuigi;

    CHECK(eclipse_ds::isCommandAllowed(
        {eclipse_ds::CommandType::SwapCharacter, static_cast<int32_t>(eclipse_ds::CharacterId::Mario)},
        snap, false));
    CHECK(eclipse_ds::isCommandAllowed(
        {eclipse_ds::CommandType::SwapCharacter, static_cast<int32_t>(eclipse_ds::CharacterId::Luigi)},
        snap, false));
    // Locked characters MUST be rejected on the game thread.
    CHECK(!eclipse_ds::isCommandAllowed(
        {eclipse_ds::CommandType::SwapCharacter, static_cast<int32_t>(eclipse_ds::CharacterId::Piantissimo)},
        snap, false));
    CHECK(!eclipse_ds::isCommandAllowed(
        {eclipse_ds::CommandType::SwapCharacter, static_cast<int32_t>(eclipse_ds::CharacterId::ShadowMario)},
        snap, false));
    // Invalid character IDs rejected.
    CHECK(!eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::SwapCharacter, 9}, snap, false));
    CHECK(!eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::SwapCharacter, -1}, snap, false));

    // Exact save states gated behind experimental flag; portable always allowed for valid slots.
    CHECK(eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::SavePortableState, 0}, snap, false));
    CHECK(!eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::SaveExactState, 0}, snap, false));
    CHECK(!eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::LoadExactState, 0}, snap, false));
    CHECK(eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::SaveExactState, 0}, snap, true));
    CHECK(eclipse_ds::isCommandAllowed({eclipse_ds::CommandType::LoadExactState, 0}, snap, true));
}

void testConcurrentSnapshotAndCommandQueueSafety() {
    eclipse_ds::CompanionBridge bridge;
    std::atomic<bool> done{false};

    std::thread producer([&] {
        for (int i = 1; i <= 2000; ++i) {
            eclipse_ds::CompanionSnapshot snap{};
            snap.phase = eclipse_ds::GamePhase::InStage;
            snap.coins = i;
            snap.totalShines = static_cast<uint16_t>(i % 241);
            snap.totalBlueCoins = static_cast<uint16_t>(i % 421);
            bridge.publishSnapshot(snap);
            if (i % 10 == 0) {
                bridge.pushCommand({eclipse_ds::CommandType::SetTopHudMode, i & 1});
            }
        }
        done.store(true, std::memory_order_release);
    });

    uint64_t prevSeq = 0;
    int poppedCommands = 0;
    while (!done.load(std::memory_order_acquire)) {
        eclipse_ds::CompanionSnapshot snap = bridge.readSnapshot();
        CHECK(snap.frameSeq >= prevSeq);
        if (snap.frameSeq > 0) {
            // Snapshot coherence: totalShines/totalBlueCoins always match coins from same frame.
            CHECK(snap.totalShines == static_cast<uint16_t>(snap.coins % 241));
            CHECK(snap.totalBlueCoins == static_cast<uint16_t>(snap.coins % 421));
        }
        prevSeq = snap.frameSeq;
        eclipse_ds::CompanionCommand cmd{};
        while (bridge.popCommand(cmd)) {
            ++poppedCommands;
        }
    }
    producer.join();
    eclipse_ds::CompanionCommand cmd{};
    while (bridge.popCommand(cmd)) {
        ++poppedCommands;
    }
    CHECK(bridge.readSnapshot().frameSeq == 2000);
    CHECK(poppedCommands > 0);
}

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

void testHudStripModelFormatting() {
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Mario);
    snap.health = 6;
    snap.lives = 14;
    snap.coins = 87;
    snap.redCoins = 5;
    snap.redCoinsActive = true;
    snap.hasFludd = true;
    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Rocket);
    snap.fluddWaterRatio = 0.65f;
    snap.stageShineGot = 7;
    snap.stageShineTotal = 11;
    snap.stageBlueGot = 18;
    snap.stageBlueTotal = 20;
    snap.totalShines = 145;
    snap.totalBlueCoins = 285;

    const eclipse_ds::HudStripModel m = eclipse_ds::buildHudStripModel(snap);
    CHECK(m.health == 6);
    CHECK(m.maxHealth == 8);
    CHECK(m.livesText == "x14");
    CHECK(m.characterName == "Mario");
    CHECK(m.abilityLabel == "ROCKET");
    CHECK(m.abilityIcon == eclipse_ds::DiscIconId::NozzleRocket);
    CHECK(std::fabs(m.abilityRatio - 0.65f) < 1e-4f);
    CHECK(m.coinsText == "87");
    CHECK(m.showRedCoins);
    CHECK(m.redCoinsText == "5/8");
    CHECK(m.stageShinesText == "7/11");
    CHECK(m.stageBlueCoinsText == "18/20");
    CHECK(m.totalShinesText == "145/240");
    CHECK(m.totalBlueCoinsText == "285/420");

    // Red coins hidden when not active.
    snap.redCoinsActive = false;
    CHECK(!eclipse_ds::buildHudStripModel(snap).showRedCoins);

    // Character-specific abilities: Il Piantissimo (Water Balloons) & Shadow Mario (Magic Brush).
    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Piantissimo);
    snap.hasFludd = false;
    snap.abilityChargeRatio = 0.75f;
    snap.abilityCount = 3;
    const eclipse_ds::HudStripModel pianti = eclipse_ds::buildHudStripModel(snap);
    CHECK(pianti.characterName == "Piantissimo");
    CHECK(pianti.abilityLabel == "BALLOONS");
    CHECK(pianti.abilityIcon == eclipse_ds::DiscIconId::AbilityBalloon);
    CHECK(pianti.abilityCount == 3);
    CHECK(std::fabs(pianti.abilityRatio - 0.75f) < 1e-4f);

    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::ShadowMario);
    snap.hasFludd = false;
    snap.abilityChargeRatio = 1.0f;
    snap.abilityCount = 1;
    const eclipse_ds::HudStripModel sm = eclipse_ds::buildHudStripModel(snap);
    CHECK(sm.characterName == "Shadow Mario");
    CHECK(sm.abilityLabel == "BRUSH");
    CHECK(sm.abilityIcon == eclipse_ds::DiscIconId::AbilityBrush);
    CHECK(sm.abilityCount == 1);

    // Clamping out-of-range values & other FLUDD nozzle icons.
    snap.health = 99;
    snap.totalShines = 999;
    snap.totalBlueCoins = 999;
    snap.fluddWaterRatio = 2.5f;
    snap.hasFludd = true;
    snap.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Luigi);
    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Turbo);
    const eclipse_ds::HudStripModel clamped = eclipse_ds::buildHudStripModel(snap);
    CHECK(clamped.health == 8);
    CHECK(clamped.abilityLabel == "TURBO");
    CHECK(clamped.abilityIcon == eclipse_ds::DiscIconId::NozzleTurbo);
    CHECK(std::fabs(clamped.abilityRatio - 1.0f) < 1e-4f);
    CHECK(clamped.totalShinesText == "240/240");
    CHECK(clamped.totalBlueCoinsText == "420/420");

    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Hover);
    CHECK(eclipse_ds::buildHudStripModel(snap).abilityIcon == eclipse_ds::DiscIconId::NozzleHover);
    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Spray);
    CHECK(eclipse_ds::buildHudStripModel(snap).abilityIcon == eclipse_ds::DiscIconId::NozzleSpray);
    snap.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Yoshi);
    CHECK(eclipse_ds::buildHudStripModel(snap).abilityIcon == eclipse_ds::DiscIconId::NozzleYoshi);

    // Centralized CharacterMeta table covers all 4 characters consistently.
    CHECK(std::strcmp(eclipse_ds::characterMeta(eclipse_ds::CharacterId::Mario).shortLabel, "MARIO") == 0);
    CHECK(eclipse_ds::characterMeta(eclipse_ds::CharacterId::Luigi).icon == eclipse_ds::DiscIconId::CharLuigi);
    CHECK(eclipse_ds::characterMeta(eclipse_ds::CharacterId::Piantissimo).unlockBit == eclipse_ds::kCharBitPiantissimo);
    CHECK(std::strcmp(eclipse_ds::characterMeta(eclipse_ds::CharacterId::ShadowMario).badgeCode, "SM") == 0);
}

void testAspectAwareLayoutAcrossDisplayRatios() {
    const struct {
        int w;
        int h;
    } cases[] = {
        {1240, 1080},  // AYN Thor native ~8:7 bottom AMOLED
        {620, 540},    // Linux desktop default Thor preview
        {1920, 1080},  // 16:9 landscape
        {800, 600},    // 4:3
        {512, 512},    // 1:1 square
    };

    for (const auto& c : cases) {
        const eclipse_ds::Rect screen{0.0f, 0.0f, static_cast<float>(c.w), static_cast<float>(c.h)};
        const eclipse_ds::CompanionLayout layout = eclipse_ds::computeCompanionLayout(c.w, c.h);

        CHECK(rectInside(layout.hudStrip, screen));
        CHECK(rectInside(layout.content, screen));
        CHECK(rectInside(layout.tabBar, screen));
        CHECK(!rectsOverlap(layout.hudStrip, layout.content));
        CHECK(!rectsOverlap(layout.content, layout.tabBar));
        CHECK(!rectsOverlap(layout.hudStrip, layout.tabBar));
        CHECK(layout.hudStrip.y < layout.content.y);
        CHECK(layout.content.y < layout.tabBar.y);

        // HUD strip sub-clusters must fit cleanly without overlap.
        const eclipse_ds::Rect hudClusters[4] = {
            layout.hudHealthLives,
            layout.hudAbility,
            layout.hudCoins,
            layout.hudTotals,
        };
        for (int i = 0; i < 4; ++i) {
            CHECK(rectInside(hudClusters[i], layout.hudStrip));
            for (int j = i + 1; j < 4; ++j) {
                CHECK(!rectsOverlap(hudClusters[i], hudClusters[j]));
            }
        }

        // Tab bar buttons (Map, Tracker, Deck, OLED) must fit cleanly without overlap.
        const eclipse_ds::Rect tabButtons[4] = {
            layout.tabMap,
            layout.tabTracker,
            layout.tabQuickDeck,
            layout.tabOledOff,
        };
        for (int i = 0; i < 4; ++i) {
            CHECK(rectInside(tabButtons[i], layout.tabBar));
            for (int j = i + 1; j < 4; ++j) {
                CHECK(!rectsOverlap(tabButtons[i], tabButtons[j]));
            }
        }
    }
}

void testTabSwitchingAndOledOffTapToWake() {
    const eclipse_ds::CompanionLayout layout = eclipse_ds::computeCompanionLayout(620, 540);
    eclipse_ds::CompanionUiState ui{};
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::Map);
    CHECK(!ui.oledOff);

    auto centerX = [](const eclipse_ds::Rect& r) { return r.x + r.w * 0.5f; };
    auto centerY = [](const eclipse_ds::Rect& r) { return r.y + r.h * 0.5f; };

    // Tap Tracker tab.
    ui.handleTap(layout, centerX(layout.tabTracker), centerY(layout.tabTracker));
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::Tracker);

    // Tap Quick Deck tab.
    ui.handleTap(layout, centerX(layout.tabQuickDeck), centerY(layout.tabQuickDeck));
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::QuickDeck);

    // Tap OLED Off button -> enters pure-black OLED off mode.
    ui.handleTap(layout, centerX(layout.tabOledOff), centerY(layout.tabOledOff));
    CHECK(ui.oledOff);
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::QuickDeck);

    // Tapping anywhere while OLED Off wakes the screen without switching tabs.
    ui.handleTap(layout, centerX(layout.tabMap), centerY(layout.tabMap));
    CHECK(!ui.oledOff);
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::QuickDeck);

    // Next tap on Map tab switches to Map.
    ui.handleTap(layout, centerX(layout.tabMap), centerY(layout.tabMap));
    CHECK(ui.activeTab == eclipse_ds::CompanionTab::Map);
}

void testDiscTextureDecodingAndAssetStore() {
    // 1. Decode GC I4 (8x8 tile, 32 bytes): first byte 0xF0 -> pixel(0,0)=255, pixel(1,0)=0.
    uint8_t i4Tile[32] = {};
    i4Tile[0] = 0xF0;
    i4Tile[1] = 0x7A;
    std::vector<uint8_t> rgba(8u * 8u * 4u, 0u);
    CHECK(eclipse_ds::decodeGcTexture(i4Tile, sizeof(i4Tile), eclipse_ds::GcTexFmt::I4, 8, 8,
                                      nullptr, 0, 0, rgba.data()));
    CHECK(rgba[0] == 255 && rgba[3] == 255);
    CHECK(rgba[4] == 0 && rgba[7] == 0);
    CHECK(rgba[8] == 7 * 17 && rgba[12] == 10 * 17);

    // 2. Decode GC RGB5A3 (4x4 tile, 32 bytes):
    //    pixel 0 = 0xFC00 (opaque red: bit15=1, R=31, G=0, B=0) -> (255, 0, 0, 255)
    //    pixel 1 = 0x40F0 (translucent green: bit15=0, A=4, R=0, G=15, B=0) -> (0, 255, 0, 145)
    uint8_t rgb5a3Tile[32] = {};
    rgb5a3Tile[0] = 0xFC;
    rgb5a3Tile[1] = 0x00;
    rgb5a3Tile[2] = 0x40;
    rgb5a3Tile[3] = 0xF0;
    std::vector<uint8_t> rgba4(4u * 4u * 4u, 0u);
    CHECK(eclipse_ds::decodeGcTexture(rgb5a3Tile, sizeof(rgb5a3Tile), eclipse_ds::GcTexFmt::RGB5A3,
                                      4, 4, nullptr, 0, 0, rgba4.data()));
    CHECK(rgba4[0] == 255 && rgba4[1] == 0 && rgba4[2] == 0 && rgba4[3] == 255);
    CHECK(rgba4[4] == 0 && rgba4[5] == 255 && rgba4[6] == 0 && rgba4[7] == (4 * 255) / 7);

    // 3. DiscAssetStore stores decoded runtime textures and bumps generation.
    eclipse_ds::DiscAssetStore store;
    CHECK(store.generation() == 0);
    CHECK(!store.hasIcon(eclipse_ds::DiscIconId::Shine));

    eclipse_ds::RgbaImage shineImg;
    shineImg.width = 4;
    shineImg.height = 4;
    shineImg.rgba = rgba4;
    store.setIcon(eclipse_ds::DiscIconId::Shine, shineImg);

    CHECK(store.generation() == 1);
    CHECK(store.hasIcon(eclipse_ds::DiscIconId::Shine));
    eclipse_ds::RgbaImage fetched;
    CHECK(store.getIcon(eclipse_ds::DiscIconId::Shine, fetched));
    CHECK(fetched.width == 4 && fetched.height == 4);
    CHECK(fetched.rgba[0] == 255 && fetched.rgba[3] == 255);
}

void testCAbiBridgeRoundTrip() {
    EclipseDsSnapshotRaw raw;
    std::memset(&raw, 0, sizeof(raw));
    raw.phase = static_cast<uint8_t>(eclipse_ds::GamePhase::InStage);
    raw.stageId = 64;  // Hotel Lacrima
    raw.episodeId = 3;
    raw.activeCharacter = static_cast<uint8_t>(eclipse_ds::CharacterId::Mario);
    raw.unlockedCharMask = eclipse_ds::kCharBitMario;
    raw.health = 8;
    raw.lives = 5;
    raw.coins = 42;
    raw.redCoins = 3;
    raw.redCoinsActive = 1;
    raw.hasFludd = 1;
    raw.secondaryNozzle = static_cast<uint8_t>(eclipse_ds::NozzleKind::Hover);
    raw.fluddWaterRatio = 0.9f;
    raw.stageShineGot = 4;
    raw.stageShineTotal = 11;
    raw.stageBlueGot = 9;
    raw.stageBlueTotal = 20;
    raw.totalShines = 123;
    raw.totalBlueCoins = 234;
    std::snprintf(raw.stageName, sizeof(raw.stageName), "%s", "Hotel Lacrima");

    eclipse_ds::globalBridge().setSecondaryDisplayActive(true);
    eclipse_ds::globalBridge().setRequestedTopHudMode(eclipse_ds::TopHudMode::CleanTop);
    eclipse_ds_publish_snapshot_raw(&raw);

    const eclipse_ds::CompanionSnapshot snap = eclipse_ds::globalBridge().readSnapshot();
    CHECK(snap.frameSeq >= 1);
    CHECK(snap.stageId == 64);
    CHECK(snap.totalShines == 123);
    CHECK(snap.totalBlueCoins == 234);
    CHECK(snap.secondaryDisplayActive);
    CHECK(snap.effectiveTopHud == eclipse_ds::TopHudMode::CleanTop);
    CHECK(std::strcmp(snap.stageName, "Hotel Lacrima") == 0);

    CHECK(eclipse_ds::globalBridge().pushCommand({eclipse_ds::CommandType::ReturnToHub, 0}));
    uint8_t cmdType = 255;
    int32_t cmdArg = -1;
    CHECK(eclipse_ds_pop_command_raw(&cmdType, &cmdArg) == 1);
    CHECK(cmdType == static_cast<uint8_t>(eclipse_ds::CommandType::ReturnToHub));
    CHECK(cmdArg == 0);
}

}  // namespace

int main() {
    testDefaultSnapshotAndPublishRead();
    testEclipse240ShineAnd420BlueCoinBitmasks();
    testCleanTopFallbackWhenSingleScreen();
    testCommandQueueAndProgressionValidation();
    testConcurrentSnapshotAndCommandQueueSafety();
    testHudStripModelFormatting();
    testAspectAwareLayoutAcrossDisplayRatios();
    testTabSwitchingAndOledOffTapToWake();
    testDiscTextureDecodingAndAssetStore();
    testCAbiBridgeRoundTrip();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d companion bridge assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: CompanionBridge unit tests (0 failures)\n");
    return 0;
}
