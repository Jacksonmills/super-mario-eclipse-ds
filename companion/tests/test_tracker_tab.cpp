#include "eclipse_ds/bridge.h"
#include "eclipse_ds/hud_strip.h"
#include "eclipse_ds/renderer.h"
#include "eclipse_ds/tracker_data.h"
#include "eclipse_ds/tracker_tab.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

namespace {

int g_failures = 0;

void check(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s:%d]: %s\n", file, line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

void testCatalogCompletenessAndExactFlagMappings() {
    size_t stageCount = 0;
    const eclipse_ds::TrackerStageSpec* catalog = eclipse_ds::trackerStageCatalog(stageCount);
    CHECK(catalog != nullptr);
    CHECK(stageCount > 0);

    // Every single Shine ID 0..239 must appear exactly once with its exact Eclipse flag ID.
    std::array<int, 240> shineSeen{};
    std::set<uint32_t> shineFlagsSeen;
    uint32_t totalShines = 0;

    // Every single Blue Coin bit index 0..419 must appear exactly once with its exact Eclipse flag ID.
    std::array<int, 420> blueSeen{};
    std::set<uint32_t> blueFlagsSeen;
    uint32_t totalBlueCoins = 0;

    // All 4 regions must have at least one stage entry and expected region names.
    std::array<int, 4> regionStageCounts{};
    std::array<int, 4> regionShineCounts{};
    std::array<int, 4> regionBlueCounts{};

    CHECK(std::string(eclipse_ds::trackerRegionName(eclipse_ds::TrackerRegionId::IsleDelfino)) ==
          "Isle Delfino");
    CHECK(std::string(eclipse_ds::trackerRegionName(eclipse_ds::TrackerRegionId::TransitAreas)) ==
          "Interconnected Transit Areas");
    CHECK(std::string(eclipse_ds::trackerRegionName(eclipse_ds::TrackerRegionId::DaisyCruiser)) ==
          "Daisy Cruiser Postgame");
    CHECK(std::string(eclipse_ds::trackerRegionName(eclipse_ds::TrackerRegionId::PeachsCastle)) ==
          "Peach's Castle");

    for (size_t i = 0; i < stageCount; ++i) {
        const auto& st = catalog[i];
        CHECK(st.name != nullptr && st.name[0] != '\0');
        const size_t r = static_cast<size_t>(st.region);
        CHECK(r < 4);
        if (r < 4) {
            regionStageCounts[r] += 1;
            regionShineCounts[r] += st.shineCount;
            regionBlueCounts[r] += st.blueCoinCount;
        }

        if (st.shineCount > 0) {
            CHECK(st.shines != nullptr);
        }
        for (uint16_t s = 0; s < st.shineCount; ++s) {
            const auto& sh = st.shines[s];
            CHECK(sh.shineId < 240);
            if (sh.shineId < 240) {
                shineSeen[sh.shineId] += 1;
            }
            const uint32_t expectedFlag = (sh.shineId < 120)
                ? (0x10000u + sh.shineId)
                : (0x60040u + (sh.shineId - 120u));
            CHECK(sh.flagId == expectedFlag);
            CHECK(eclipse_ds::eclipseShineFlagId(sh.shineId) == expectedFlag);
            CHECK(shineFlagsSeen.insert(sh.flagId).second);
            ++totalShines;
        }

        if (st.blueCoinCount > 0) {
            CHECK(st.blueCoinFlagBase >= 0x10078u && st.blueCoinFlagBase <= 0x1033Du);
        } else {
            CHECK(st.blueCoinFlagBase == 0);
        }
        for (uint16_t b = 0; b < st.blueCoinCount; ++b) {
            const uint16_t bitIdx = static_cast<uint16_t>(st.blueCoinBitStart + b);
            CHECK(bitIdx < 420);
            if (bitIdx < 420) {
                blueSeen[bitIdx] += 1;
            }
            const uint32_t flagId = st.blueCoinFlagBase + b;
            CHECK(eclipse_ds::eclipseBlueCoinFlagId(bitIdx) == flagId);
            CHECK(blueFlagsSeen.insert(flagId).second);
            ++totalBlueCoins;
        }
    }

    CHECK(totalShines == 240);
    CHECK(shineFlagsSeen.size() == 240);
    for (size_t id = 0; id < 240; ++id) {
        CHECK(shineSeen[id] == 1);
    }

    CHECK(totalBlueCoins == 420);
    CHECK(blueFlagsSeen.size() == 420);
    for (size_t idx = 0; idx < 420; ++idx) {
        CHECK(blueSeen[idx] == 1);
    }

    // Out-of-range flag queries return 0.
    CHECK(eclipse_ds::eclipseShineFlagId(240) == 0);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(420) == 0);

    // Exact per-region totals verified against Eclipse v1.1.0 source tables:
    // Isle Delfino: 190 Shines, 340 Blue Coins
    // Transit Areas: 9 Shines, 0 Blue Coins
    // Daisy Cruiser Postgame: 41 Shines, 80 Blue Coins
    // Peach's Castle: 0 Shines, 0 Blue Coins (hub/gallery region present)
    CHECK(regionStageCounts[0] == 15);
    CHECK(regionShineCounts[0] == 190);
    CHECK(regionBlueCounts[0] == 340);

    CHECK(regionStageCounts[1] == 9);
    CHECK(regionShineCounts[1] == 9);
    CHECK(regionBlueCounts[1] == 0);

    CHECK(regionStageCounts[2] == 8);
    CHECK(regionShineCounts[2] == 41);
    CHECK(regionBlueCounts[2] == 80);

    CHECK(regionStageCounts[3] == 1);
    CHECK(regionShineCounts[3] == 0);
    CHECK(regionBlueCounts[3] == 0);

    // Spot-check key Eclipse Blue Coin base addresses against eclipse/src/stage/tracker.cpp:
    // Delfino Plaza: 0x10078 (20), Bianco: 0x100AA (30), Pianta Village: 0x101A4 (30),
    // Noki Bay: 0x101D6 (30), Corona Mountain: 0x10208 (10), Erto Rock: 0x1023A (20),
    // Daisy Cruiser: 0x1029E (10), Spettro Casino: 0x1032A (10)
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(0) == 0x10078u);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(20) == 0x100AAu);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(170) == 0x101A4u);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(200) == 0x101D6u);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(230) == 0x10208u);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(240) == 0x1023Au);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(340) == 0x1029Eu);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(410) == 0x1032Au);
    CHECK(eclipse_ds::eclipseBlueCoinFlagId(419) == 0x10333u);

    // Stage ID resolution: main stages, sub-areas, EX stages, and Transit episodes.
    CHECK(eclipse_ds::findTrackerStageIndex(1) >= 0);   // Delfino Plaza
    CHECK(eclipse_ds::findTrackerStageIndex(13) == eclipse_ds::findTrackerStageIndex(5));   // Pinna Park -> Pinna
    CHECK(eclipse_ds::findTrackerStageIndex(7) == eclipse_ds::findTrackerStageIndex(6));    // Hotel Delfino -> Sirena
    CHECK(eclipse_ds::findTrackerStageIndex(14) == eclipse_ds::findTrackerStageIndex(6));   // Casino -> Sirena
    CHECK(eclipse_ds::findTrackerStageIndex(16) == eclipse_ds::findTrackerStageIndex(9));   // Noki Undersea -> Noki Bay
    CHECK(eclipse_ds::findTrackerStageIndex(81) == eclipse_ds::findTrackerStageIndex(61));  // Erto EX -> Erto Rock
    CHECK(eclipse_ds::findTrackerStageIndex(65) == eclipse_ds::findTrackerStageIndex(64));  // Lacrima Inside -> Hotel Lacrima
    CHECK(eclipse_ds::findTrackerStageIndex(89) == eclipse_ds::findTrackerStageIndex(64));  // Lacrima EX1 -> Hotel Lacrima
    CHECK(eclipse_ds::findTrackerStageIndex(79) == eclipse_ds::findTrackerStageIndex(62));  // Lighthouse Boss -> Lighthouse Island
    CHECK(eclipse_ds::findTrackerStageIndex(92) == eclipse_ds::findTrackerStageIndex(76));  // Spettro EX -> Spettro Casino
    CHECK(eclipse_ds::findTrackerStageIndex(77) >= 0);  // Peach's Castle
    CHECK(eclipse_ds::findTrackerStageIndex(73) == -1); // STAGE_UNUSED_73

    // Transit areas distinguish episodes 0..8 cleanly.
    const int ep0 = eclipse_ds::findTrackerStageIndex(78, 0);
    const int ep3 = eclipse_ds::findTrackerStageIndex(78, 3);
    const int ep8 = eclipse_ds::findTrackerStageIndex(78, 8);
    CHECK(ep0 >= 0 && ep3 >= 0 && ep8 >= 0);
    CHECK(ep0 != ep3 && ep3 != ep8 && ep0 != ep8);
    if (ep3 >= 0 && static_cast<size_t>(ep3) < stageCount) {
        CHECK(std::string(catalog[ep3].name) == "Sonnolento Grove");
    }
    if (ep8 >= 0 && static_cast<size_t>(ep8) < stageCount) {
        CHECK(std::string(catalog[ep8].name) == "Delfino Express");
    }
}

const eclipse_ds::TrackerStageProgress* findStageProgress(
    const eclipse_ds::TrackerProgressSnapshot& progress,
    const char* stageName) {
    for (const auto& region : progress.regions) {
        for (const auto& stage : region.stages) {
            if (std::string(stage.name) == stageName) {
                return &stage;
            }
        }
    }
    return nullptr;
}

void testRollupsEmptyPartialLiveAndFullCompletion() {
    // 1. Empty snapshot fixture (0/240 Shines, 0/420 Blue Coins).
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 2;  // Bianco Hills
    snap.episodeId = 0;

    const auto empty = eclipse_ds::buildTrackerProgress(snap);
    CHECK(empty.totalShinesGot == 0);
    CHECK(empty.totalShinesMax == 240);
    CHECK(empty.totalBlueCoinsGot == 0);
    CHECK(empty.totalBlueCoinsMax == 420);
    CHECK(empty.currentStageCatalogIndex == eclipse_ds::findTrackerStageIndex(2));
    CHECK(empty.regions[0].shinesGot == 0 && empty.regions[0].shinesTotal == 190);
    CHECK(empty.regions[0].blueCoinsGot == 0 && empty.regions[0].blueCoinsTotal == 340);
    CHECK(empty.regions[1].shinesGot == 0 && empty.regions[1].shinesTotal == 9);
    CHECK(empty.regions[1].blueCoinsGot == 0 && empty.regions[1].blueCoinsTotal == 0);
    CHECK(empty.regions[2].shinesGot == 0 && empty.regions[2].shinesTotal == 41);
    CHECK(empty.regions[2].blueCoinsGot == 0 && empty.regions[2].blueCoinsTotal == 80);
    CHECK(empty.regions[3].shinesGot == 0 && empty.regions[3].shinesTotal == 0);

    const auto* emptyBianco = findStageProgress(empty, "Bianco Hills");
    CHECK(emptyBianco != nullptr);
    if (emptyBianco) {
        CHECK(emptyBianco->isCurrentStage);
        CHECK(emptyBianco->shinesGot == 0 && emptyBianco->shinesTotal == 11);
        CHECK(emptyBianco->episodeGot == 0 && emptyBianco->episodeTotal == 8);
        CHECK(emptyBianco->coin100Got == 0 && emptyBianco->coin100Total == 1);
        CHECK(emptyBianco->hiddenGot == 0 && emptyBianco->hiddenTotal == 2);
        CHECK(emptyBianco->blueCoinsGot == 0 && emptyBianco->blueCoinsTotal == 30);
        CHECK(emptyBianco->shineSlots.size() == 11);
        for (const auto& slot : emptyBianco->shineSlots) {
            CHECK(!slot.collected);
        }
    }

    // 2. Partial multi-region fixture:
    //    - Bianco Hills: 3 Episode (0, 2, 7), 100-Coin (100), 1 Hidden (8), 12 Blue Coins (20..31)
    //    - Erto Rock: 1 Episode (125), 100-Coin (207), 7 Blue Coins (240..246)
    //    - Sonnolento Grove (Transit ep 3): 1 Shine (202)
    //    - Mario's Dream (Cruiser): 1 Episode (171), 4 Blue Coins (350..353)
    eclipse_ds::setShineBit(snap, 0, true);
    eclipse_ds::setShineBit(snap, 2, true);
    eclipse_ds::setShineBit(snap, 7, true);
    eclipse_ds::setShineBit(snap, 100, true);
    eclipse_ds::setShineBit(snap, 8, true);
    for (uint16_t b = 20; b < 32; ++b) eclipse_ds::setBlueCoinBit(snap, b, true);

    eclipse_ds::setShineBit(snap, 125, true);
    eclipse_ds::setShineBit(snap, 207, true);
    for (uint16_t b = 240; b < 247; ++b) eclipse_ds::setBlueCoinBit(snap, b, true);

    eclipse_ds::setShineBit(snap, 202, true);

    eclipse_ds::setShineBit(snap, 171, true);
    for (uint16_t b = 350; b < 354; ++b) eclipse_ds::setBlueCoinBit(snap, b, true);

    // Move Mario into Hotel Lacrima EX0 (stageId 84) to verify sub-area highlighting.
    snap.stageId = 84;
    const auto partial = eclipse_ds::buildTrackerProgress(snap);
    CHECK(partial.totalShinesGot == 9);
    CHECK(partial.totalBlueCoinsGot == 23);
    CHECK(partial.regions[0].shinesGot == 7);
    CHECK(partial.regions[0].blueCoinsGot == 19);
    CHECK(partial.regions[1].shinesGot == 1);
    CHECK(partial.regions[1].blueCoinsGot == 0);
    CHECK(partial.regions[2].shinesGot == 1);
    CHECK(partial.regions[2].blueCoinsGot == 4);
    CHECK(partial.regions[3].shinesGot == 0);

    const auto* bianco = findStageProgress(partial, "Bianco Hills");
    CHECK(bianco != nullptr);
    if (bianco) {
        CHECK(!bianco->isCurrentStage);
        CHECK(bianco->shinesGot == 5 && bianco->shinesTotal == 11);
        CHECK(bianco->episodeGot == 3 && bianco->episodeTotal == 8);
        CHECK(bianco->coin100Got == 1 && bianco->coin100Total == 1);
        CHECK(bianco->hiddenGot == 1 && bianco->hiddenTotal == 2);
        CHECK(bianco->blueCoinsGot == 12 && bianco->blueCoinsTotal == 30);
    }

    const auto* erto = findStageProgress(partial, "Erto Rock");
    CHECK(erto != nullptr);
    if (erto) {
        CHECK(erto->shinesGot == 2 && erto->shinesTotal == 11);
        CHECK(erto->episodeGot == 1 && erto->coin100Got == 1 && erto->hiddenGot == 0);
        CHECK(erto->blueCoinsGot == 7 && erto->blueCoinsTotal == 20);
    }

    const auto* lacrima = findStageProgress(partial, "Hotel Lacrima");
    CHECK(lacrima != nullptr);
    if (lacrima) {
        CHECK(lacrima->isCurrentStage);
    }

    const auto* sonnolento = findStageProgress(partial, "Sonnolento Grove");
    CHECK(sonnolento != nullptr);
    if (sonnolento) {
        CHECK(sonnolento->shinesGot == 1 && sonnolento->shinesTotal == 1);
    }

    // 3. Immediate live update when collecting a new Shine & Blue Coin without pausing.
    eclipse_ds::setShineBit(snap, 9, true);    // Bianco Hidden Shine #2
    eclipse_ds::setBlueCoinBit(snap, 32, true); // Bianco Blue Coin #13
    const auto liveUpdated = eclipse_ds::buildTrackerProgress(snap);
    CHECK(liveUpdated.totalShinesGot == 10);
    CHECK(liveUpdated.totalBlueCoinsGot == 24);
    const auto* biancoLive = findStageProgress(liveUpdated, "Bianco Hills");
    CHECK(biancoLive != nullptr);
    if (biancoLive) {
        CHECK(biancoLive->shinesGot == 6);
        CHECK(biancoLive->hiddenGot == 2);
        CHECK(biancoLive->blueCoinsGot == 13);
    }

    // 4. 100% completion fixture (all 240 Shines & all 420 Blue Coins).
    eclipse_ds::CompanionSnapshot fullSnap{};
    fullSnap.phase = eclipse_ds::GamePhase::InStage;
    fullSnap.stageId = 77;  // Peach's Castle
    for (uint16_t id = 0; id < eclipse_ds::kEclipseTotalShines; ++id) {
        eclipse_ds::setShineBit(fullSnap, id, true);
    }
    for (uint16_t b = 0; b < eclipse_ds::kEclipseTotalBlueCoins; ++b) {
        eclipse_ds::setBlueCoinBit(fullSnap, b, true);
    }
    const auto full = eclipse_ds::buildTrackerProgress(fullSnap);
    CHECK(full.totalShinesGot == 240 && full.totalShinesMax == 240);
    CHECK(full.totalBlueCoinsGot == 420 && full.totalBlueCoinsMax == 420);
    for (const auto& reg : full.regions) {
        CHECK(reg.shinesGot == reg.shinesTotal);
        CHECK(reg.blueCoinsGot == reg.blueCoinsTotal);
        for (const auto& st : reg.stages) {
            CHECK(st.shinesGot == st.shinesTotal);
            CHECK(st.episodeGot == st.episodeTotal);
            CHECK(st.coin100Got == st.coin100Total);
            CHECK(st.hiddenGot == st.hiddenTotal);
            CHECK(st.blueCoinsGot == st.blueCoinsTotal);
            for (const auto& slot : st.shineSlots) {
                CHECK(slot.collected);
            }
        }
    }
    const auto* castle = findStageProgress(full, "Peach's Castle");
    CHECK(castle != nullptr && castle->isCurrentStage);
}

void testTrackerLayoutAutoScrollAndBoundsClamping() {
    const struct {
        int w;
        int h;
    } viewports[] = {
        {1240, 1080},  // AYN Thor native bottom panel
        {620, 540},    // Linux desktop default Thor preview
        {800, 600},    // 4:3
        {512, 512},    // 1:1
    };

    for (const auto& vp : viewports) {
        const auto shell = eclipse_ds::computeCompanionLayout(vp.w, vp.h);
        const float pad = std::max(8.0f, 12.0f * shell.uiScale);
        const eclipse_ds::Rect card{
            shell.content.x + pad,
            shell.content.y + pad * 0.5f,
            std::max(16.0f, shell.content.w - 2.0f * pad),
            std::max(16.0f, shell.content.h - pad),
        };

        eclipse_ds::CompanionSnapshot snap{};
        snap.phase = eclipse_ds::GamePhase::InStage;
        snap.stageId = 76;  // Spettro Casino (deep in Daisy Cruiser Postgame)
        snap.episodeId = 0;
        const auto progress = eclipse_ds::buildTrackerProgress(snap);

        eclipse_ds::TrackerTabController ctrl;
        ctrl.onTabActivated(snap, card, shell.uiScale);
        const auto layout = ctrl.computeLayout(card, shell.uiScale, progress);

        // Header and scrollable viewport must fit inside card and not overlap.
        CHECK(layout.headerRect.w > 0.0f && layout.headerRect.h > 0.0f);
        CHECK(layout.viewportRect.w > 0.0f && layout.viewportRect.h > 0.0f);
        CHECK(layout.headerRect.y + layout.headerRect.h <= layout.viewportRect.y + 0.5f);
        CHECK(layout.viewportRect.y + layout.viewportRect.h <= card.y + card.h + 0.5f);

        // Must contain all 4 region headers + 33 stage cards = 37 rows, strictly ordered & non-overlapping.
        CHECK(layout.rows.size() == 37);
        for (size_t i = 0; i < layout.rows.size(); ++i) {
            CHECK(layout.rows[i].height > 0.0f);
            if (i + 1 < layout.rows.size()) {
                CHECK(layout.rows[i + 1].contentY >= layout.rows[i].contentY + layout.rows[i].height - 0.1f);
            }
        }
        CHECK(layout.totalContentHeight > layout.viewportRect.h);
        CHECK(layout.maxScrollY > 0.0f);

        // Auto-scroll must have scrolled down to reveal Spettro Casino inside the viewport.
        CHECK(ctrl.scrollY() > 0.0f);
        CHECK(ctrl.scrollY() <= layout.maxScrollY + 0.01f);
        CHECK(ctrl.isCurrentStageVisible(layout));
    }

    // Detailed interaction & clamping tests on standard 620x540 Thor preview.
    const auto shell = eclipse_ds::computeCompanionLayout(620, 540);
    const eclipse_ds::Rect card{
        shell.content.x + 12.0f,
        shell.content.y + 6.0f,
        shell.content.w - 24.0f,
        shell.content.h - 12.0f,
    };

    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 78;   // STAGE_ISLE_DELFINO
    snap.episodeId = 5;  // Giovane Creek (Transit region)
    auto progress = eclipse_ds::buildTrackerProgress(snap);

    eclipse_ds::TrackerTabController ctrl;
    ctrl.onTabActivated(snap, card, shell.uiScale);
    auto layout = ctrl.computeLayout(card, shell.uiScale, progress);
    CHECK(ctrl.isCurrentStageVisible(layout));
    const float autoScrollForTransit = ctrl.scrollY();
    CHECK(autoScrollForTransit > 0.0f);

    // Touch drag DOWN (y increases) scrolls UP (scrollY decreases).
    const float vx = layout.viewportRect.x + layout.viewportRect.w * 0.5f;
    const float vy = layout.viewportRect.y + layout.viewportRect.h * 0.5f;
    CHECK(ctrl.onPointerDown(card, shell.uiScale, vx, vy));
    CHECK(ctrl.isDragging());
    CHECK(ctrl.onPointerMove(card, shell.uiScale, vx, vy + 90.0f, progress));
    CHECK(ctrl.scrollY() < autoScrollForTransit);
    const float manualScrollY = ctrl.scrollY();
    ctrl.onPointerUp();
    CHECK(!ctrl.isDragging());

    // Subsequent syncSnapshot for the SAME stage preserves manual scroll position.
    ctrl.syncSnapshot(snap, card, shell.uiScale);
    CHECK(std::fabs(ctrl.scrollY() - manualScrollY) < 0.01f);

    // Pointer down outside viewport (in header) is ignored.
    CHECK(!ctrl.onPointerDown(card, shell.uiScale, layout.headerRect.x + 10.0f, layout.headerRect.y + 5.0f));
    CHECK(!ctrl.isDragging());

    // Dragging way past the top clamps strictly at 0.0f.
    CHECK(ctrl.onPointerDown(card, shell.uiScale, vx, vy));
    ctrl.onPointerMove(card, shell.uiScale, vx, vy + 100000.0f, progress);
    CHECK(std::fabs(ctrl.scrollY() - 0.0f) < 0.01f);
    ctrl.onPointerUp();

    // Dragging way past the bottom clamps strictly at maxScrollY.
    CHECK(ctrl.onPointerDown(card, shell.uiScale, vx, vy));
    ctrl.onPointerMove(card, shell.uiScale, vx, vy - 100000.0f, progress);
    CHECK(std::fabs(ctrl.scrollY() - layout.maxScrollY) < 0.01f);
    ctrl.onPointerUp();

    // Desktop scroll wheel: positive deltaY scrolls up, negative deltaY scrolls down, clamped.
    ctrl.setScrollY(100.0f, layout.maxScrollY);
    CHECK(ctrl.onScrollWheel(card, shell.uiScale, -1.0f, progress));
    CHECK(ctrl.scrollY() > 100.0f);
    const float afterWheelDown = ctrl.scrollY();
    CHECK(ctrl.onScrollWheel(card, shell.uiScale, 1.0f, progress));
    CHECK(ctrl.scrollY() < afterWheelDown);
    CHECK(ctrl.onScrollWheel(card, shell.uiScale, 10000.0f, progress));
    CHECK(std::fabs(ctrl.scrollY() - 0.0f) < 0.01f);

    // Changing stage to Peach's Castle (bottom of list) auto-scrolls to make it visible.
    snap.stageId = 77;
    snap.episodeId = 2;
    progress = eclipse_ds::buildTrackerProgress(snap);
    ctrl.syncSnapshot(snap, card, shell.uiScale);
    layout = ctrl.computeLayout(card, shell.uiScale, progress);
    CHECK(ctrl.isCurrentStageVisible(layout));
    CHECK(std::fabs(ctrl.scrollY() - layout.maxScrollY) < 1.0f);

    // Changing stage back to Delfino Airstrip (top of list) auto-scrolls back to top.
    snap.stageId = 0;
    snap.episodeId = 0;
    progress = eclipse_ds::buildTrackerProgress(snap);
    ctrl.syncSnapshot(snap, card, shell.uiScale);
    layout = ctrl.computeLayout(card, shell.uiScale, progress);
    CHECK(ctrl.isCurrentStageVisible(layout));
    CHECK(ctrl.scrollY() <= 1.0f);
}

void testRendererTrackerTabActivationAndScrolling() {
    eclipse_ds::CompanionBridge bridge;
    eclipse_ds::CompanionSnapshot snap{};
    snap.phase = eclipse_ds::GamePhase::InStage;
    snap.stageId = 74;  // Red Lily City (Daisy Cruiser Postgame)
    snap.episodeId = 1;
    eclipse_ds::setShineBit(snap, 187, true);
    eclipse_ds::setBlueCoinBit(snap, 390, true);
    bridge.publishSnapshot(snap);

    eclipse_ds::CompanionRenderer renderer;
    const int w = 620;
    const int h = 540;
    const auto shell = eclipse_ds::computeCompanionLayout(w, h);
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::Map);

    // Tapping the Tracker tab switches activeTab and auto-scrolls directly to Red Lily City.
    const float tabX = shell.tabTracker.x + shell.tabTracker.w * 0.5f;
    const float tabY = shell.tabTracker.y + shell.tabTracker.h * 0.5f;
    CHECK(renderer.onTap(w, h, tabX, tabY, bridge));
    CHECK(renderer.uiState().activeTab == eclipse_ds::CompanionTab::Tracker);
    CHECK(renderer.trackerTab().scrollY() > 0.0f);

    const float initialScroll = renderer.trackerTab().scrollY();

    // Dragging inside the Tracker viewport scrolls smoothly.
    const float dragX = shell.content.x + shell.content.w * 0.5f;
    const float dragY = shell.content.y + shell.content.h * 0.55f;
    CHECK(renderer.onPointerDown(w, h, dragX, dragY, bridge));
    CHECK(renderer.onPointerMove(w, h, dragX, dragY + 80.0f, bridge));
    CHECK(renderer.trackerTab().scrollY() < initialScroll);
    renderer.onPointerUp();

    // Scroll wheel also scrolls the active Tracker tab.
    const float afterDrag = renderer.trackerTab().scrollY();
    CHECK(renderer.onScrollWheel(w, h, -1.0f, bridge));
    CHECK(renderer.trackerTab().scrollY() > afterDrag);
}

}  // namespace

int main() {
    testCatalogCompletenessAndExactFlagMappings();
    testRollupsEmptyPartialLiveAndFullCompletion();
    testTrackerLayoutAutoScrollAndBoundsClamping();
    testRendererTrackerTabActivationAndScrolling();

    if (g_failures > 0) {
        std::fprintf(stderr, "FAIL: %d tracker tab assertion(s) failed\n", g_failures);
        return 1;
    }
    std::printf("PASS: Tracker tab unit tests (0 failures)\n");
    return 0;
}
