#include "eclipse_ds/tracker_data.h"

#include <cstddef>

namespace eclipse_ds {

namespace {

constexpr TrackerShineSpec makeShine(uint16_t id, ShineCategory category, bool isBlueTrade = false) {
    return TrackerShineSpec{
        id,
        (id < 120u) ? (0x10000u + static_cast<uint32_t>(id))
                    : (0x60040u + static_cast<uint32_t>(id - 120u)),
        category,
        isBlueTrade,
    };
}

// --- Isle Delfino (Vanilla + New Eclipse Delfino Worlds) ---

// Delfino Airstrip (shineStage 0): 1 Shine
constexpr TrackerShineSpec kShinesAirstrip[] = {
    makeShine(86, ShineCategory::Episode),
};

// Delfino Plaza (shineStage 1): 61 Shines
// 2 x 100-Coin (107, 239), 17 x Hidden/Secret (87..99, 116..119), 42 x Blue Coin Trade (70..85, 108..115, 221..238)
constexpr TrackerShineSpec kShinesPlaza[] = {
    // 100-Coin Shines
    makeShine(107, ShineCategory::Coin100),
    makeShine(239, ShineCategory::Coin100),
    // Plaza Secret / Hidden Shines (0x10057..0x10063, 0x10074..0x10077)
    makeShine(87, ShineCategory::Hidden),
    makeShine(88, ShineCategory::Hidden),
    makeShine(89, ShineCategory::Hidden),
    makeShine(90, ShineCategory::Hidden),
    makeShine(91, ShineCategory::Hidden),
    makeShine(92, ShineCategory::Hidden),
    makeShine(93, ShineCategory::Hidden),
    makeShine(94, ShineCategory::Hidden),
    makeShine(95, ShineCategory::Hidden),
    makeShine(96, ShineCategory::Hidden),
    makeShine(97, ShineCategory::Hidden),
    makeShine(98, ShineCategory::Hidden),
    makeShine(99, ShineCategory::Hidden),
    makeShine(116, ShineCategory::Hidden),
    makeShine(117, ShineCategory::Hidden),
    makeShine(118, ShineCategory::Hidden),
    makeShine(119, ShineCategory::Hidden),
    // Vanilla Blue Coin Trade Shines (0x10046..0x10055, 0x1006C..0x10073)
    makeShine(70, ShineCategory::Hidden, true),
    makeShine(71, ShineCategory::Hidden, true),
    makeShine(72, ShineCategory::Hidden, true),
    makeShine(73, ShineCategory::Hidden, true),
    makeShine(74, ShineCategory::Hidden, true),
    makeShine(75, ShineCategory::Hidden, true),
    makeShine(76, ShineCategory::Hidden, true),
    makeShine(77, ShineCategory::Hidden, true),
    makeShine(78, ShineCategory::Hidden, true),
    makeShine(79, ShineCategory::Hidden, true),
    makeShine(80, ShineCategory::Hidden, true),
    makeShine(81, ShineCategory::Hidden, true),
    makeShine(82, ShineCategory::Hidden, true),
    makeShine(83, ShineCategory::Hidden, true),
    makeShine(84, ShineCategory::Hidden, true),
    makeShine(85, ShineCategory::Hidden, true),
    makeShine(108, ShineCategory::Hidden, true),
    makeShine(109, ShineCategory::Hidden, true),
    makeShine(110, ShineCategory::Hidden, true),
    makeShine(111, ShineCategory::Hidden, true),
    makeShine(112, ShineCategory::Hidden, true),
    makeShine(113, ShineCategory::Hidden, true),
    makeShine(114, ShineCategory::Hidden, true),
    makeShine(115, ShineCategory::Hidden, true),
    // Eclipse Blue Coin Trade Shines (221..238)
    makeShine(221, ShineCategory::Hidden, true),
    makeShine(222, ShineCategory::Hidden, true),
    makeShine(223, ShineCategory::Hidden, true),
    makeShine(224, ShineCategory::Hidden, true),
    makeShine(225, ShineCategory::Hidden, true),
    makeShine(226, ShineCategory::Hidden, true),
    makeShine(227, ShineCategory::Hidden, true),
    makeShine(228, ShineCategory::Hidden, true),
    makeShine(229, ShineCategory::Hidden, true),
    makeShine(230, ShineCategory::Hidden, true),
    makeShine(231, ShineCategory::Hidden, true),
    makeShine(232, ShineCategory::Hidden, true),
    makeShine(233, ShineCategory::Hidden, true),
    makeShine(234, ShineCategory::Hidden, true),
    makeShine(235, ShineCategory::Hidden, true),
    makeShine(236, ShineCategory::Hidden, true),
    makeShine(237, ShineCategory::Hidden, true),
    makeShine(238, ShineCategory::Hidden, true),
};

// Bianco Hills (shineStage 2): 8 Episode + 100-Coin (100) + 2 Hidden (8, 9)
constexpr TrackerShineSpec kShinesBianco[] = {
    makeShine(0, ShineCategory::Episode),
    makeShine(1, ShineCategory::Episode),
    makeShine(2, ShineCategory::Episode),
    makeShine(3, ShineCategory::Episode),
    makeShine(4, ShineCategory::Episode),
    makeShine(5, ShineCategory::Episode),
    makeShine(6, ShineCategory::Episode),
    makeShine(7, ShineCategory::Episode),
    makeShine(100, ShineCategory::Coin100),
    makeShine(8, ShineCategory::Hidden),
    makeShine(9, ShineCategory::Hidden),
};

// Ricco Harbor (shineStage 3): 8 Episode + 100-Coin (101) + 2 Hidden (18, 19)
constexpr TrackerShineSpec kShinesRicco[] = {
    makeShine(10, ShineCategory::Episode),
    makeShine(11, ShineCategory::Episode),
    makeShine(12, ShineCategory::Episode),
    makeShine(13, ShineCategory::Episode),
    makeShine(14, ShineCategory::Episode),
    makeShine(15, ShineCategory::Episode),
    makeShine(16, ShineCategory::Episode),
    makeShine(17, ShineCategory::Episode),
    makeShine(101, ShineCategory::Coin100),
    makeShine(18, ShineCategory::Hidden),
    makeShine(19, ShineCategory::Hidden),
};

// Gelato Beach (shineStage 4): 8 Episode + 100-Coin (102) + 2 Hidden (28, 29)
constexpr TrackerShineSpec kShinesGelato[] = {
    makeShine(20, ShineCategory::Episode),
    makeShine(21, ShineCategory::Episode),
    makeShine(22, ShineCategory::Episode),
    makeShine(23, ShineCategory::Episode),
    makeShine(24, ShineCategory::Episode),
    makeShine(25, ShineCategory::Episode),
    makeShine(26, ShineCategory::Episode),
    makeShine(27, ShineCategory::Episode),
    makeShine(102, ShineCategory::Coin100),
    makeShine(28, ShineCategory::Hidden),
    makeShine(29, ShineCategory::Hidden),
};

// Pinna Park (shineStage 5): 8 Episode + 100-Coin (103) + 2 Hidden (38, 39)
constexpr TrackerShineSpec kShinesPinna[] = {
    makeShine(30, ShineCategory::Episode),
    makeShine(31, ShineCategory::Episode),
    makeShine(32, ShineCategory::Episode),
    makeShine(33, ShineCategory::Episode),
    makeShine(34, ShineCategory::Episode),
    makeShine(35, ShineCategory::Episode),
    makeShine(36, ShineCategory::Episode),
    makeShine(37, ShineCategory::Episode),
    makeShine(103, ShineCategory::Coin100),
    makeShine(38, ShineCategory::Hidden),
    makeShine(39, ShineCategory::Hidden),
};

// Sirena Beach (shineStage 6): 8 Episode + 100-Coin (104) + 2 Hidden (48, 49)
constexpr TrackerShineSpec kShinesSirena[] = {
    makeShine(40, ShineCategory::Episode),
    makeShine(41, ShineCategory::Episode),
    makeShine(42, ShineCategory::Episode),
    makeShine(43, ShineCategory::Episode),
    makeShine(44, ShineCategory::Episode),
    makeShine(45, ShineCategory::Episode),
    makeShine(46, ShineCategory::Episode),
    makeShine(47, ShineCategory::Episode),
    makeShine(104, ShineCategory::Coin100),
    makeShine(48, ShineCategory::Hidden),
    makeShine(49, ShineCategory::Hidden),
};

// Noki Bay (shineStage 8): 8 Episode + 100-Coin (105) + 2 Hidden (58, 59)
constexpr TrackerShineSpec kShinesNoki[] = {
    makeShine(50, ShineCategory::Episode),
    makeShine(51, ShineCategory::Episode),
    makeShine(52, ShineCategory::Episode),
    makeShine(53, ShineCategory::Episode),
    makeShine(54, ShineCategory::Episode),
    makeShine(55, ShineCategory::Episode),
    makeShine(56, ShineCategory::Episode),
    makeShine(57, ShineCategory::Episode),
    makeShine(105, ShineCategory::Coin100),
    makeShine(58, ShineCategory::Hidden),
    makeShine(59, ShineCategory::Hidden),
};

// Pianta Village (shineStage 7): 8 Episode (exact scShineTableMonte order) + 100-Coin (106) + 2 Hidden (68, 69)
constexpr TrackerShineSpec kShinesPianta[] = {
    makeShine(60, ShineCategory::Episode),
    makeShine(65, ShineCategory::Episode),
    makeShine(62, ShineCategory::Episode),
    makeShine(61, ShineCategory::Episode),
    makeShine(64, ShineCategory::Episode),
    makeShine(63, ShineCategory::Episode),
    makeShine(66, ShineCategory::Episode),
    makeShine(67, ShineCategory::Episode),
    makeShine(106, ShineCategory::Coin100),
    makeShine(68, ShineCategory::Hidden),
    makeShine(69, ShineCategory::Hidden),
};

// Erto Rock (shineStage 61): 8 Episode (exact eclipse/src/stage.cpp order) + 100-Coin (207) + 2 Hidden (128, 129)
constexpr TrackerShineSpec kShinesErto[] = {
    makeShine(125, ShineCategory::Episode),
    makeShine(124, ShineCategory::Episode),
    makeShine(122, ShineCategory::Episode),
    makeShine(123, ShineCategory::Episode),
    makeShine(121, ShineCategory::Episode),
    makeShine(120, ShineCategory::Episode),
    makeShine(126, ShineCategory::Episode),
    makeShine(127, ShineCategory::Episode),
    makeShine(207, ShineCategory::Coin100),
    makeShine(128, ShineCategory::Hidden),
    makeShine(129, ShineCategory::Hidden),
};

// Lighthouse Island (shineStage 62): 8 Episode + 100-Coin (208) + 2 Hidden (138, 139)
constexpr TrackerShineSpec kShinesLighthouse[] = {
    makeShine(130, ShineCategory::Episode),
    makeShine(131, ShineCategory::Episode),
    makeShine(132, ShineCategory::Episode),
    makeShine(133, ShineCategory::Episode),
    makeShine(134, ShineCategory::Episode),
    makeShine(135, ShineCategory::Episode),
    makeShine(136, ShineCategory::Episode),
    makeShine(137, ShineCategory::Episode),
    makeShine(208, ShineCategory::Coin100),
    makeShine(138, ShineCategory::Hidden),
    makeShine(139, ShineCategory::Hidden),
};

// Warship Island (shineStage 63): 8 Episode (exact eclipse/src/stage.cpp order) + 100-Coin (209) + 2 Hidden (148, 149)
constexpr TrackerShineSpec kShinesWarship[] = {
    makeShine(140, ShineCategory::Episode),
    makeShine(141, ShineCategory::Episode),
    makeShine(143, ShineCategory::Episode),
    makeShine(142, ShineCategory::Episode),
    makeShine(144, ShineCategory::Episode),
    makeShine(145, ShineCategory::Episode),
    makeShine(146, ShineCategory::Episode),
    makeShine(147, ShineCategory::Episode),
    makeShine(209, ShineCategory::Coin100),
    makeShine(148, ShineCategory::Hidden),
    makeShine(149, ShineCategory::Hidden),
};

// Hotel Lacrima (shineStage 64): 8 Episode + 100-Coin (210) + 2 Hidden (158, 159)
constexpr TrackerShineSpec kShinesLacrima[] = {
    makeShine(150, ShineCategory::Episode),
    makeShine(151, ShineCategory::Episode),
    makeShine(152, ShineCategory::Episode),
    makeShine(153, ShineCategory::Episode),
    makeShine(154, ShineCategory::Episode),
    makeShine(155, ShineCategory::Episode),
    makeShine(156, ShineCategory::Episode),
    makeShine(157, ShineCategory::Episode),
    makeShine(210, ShineCategory::Coin100),
    makeShine(158, ShineCategory::Hidden),
    makeShine(159, ShineCategory::Hidden),
};

// Pianta Pit (shineStage 65): 6 Episode + 100-Coin (211)
constexpr TrackerShineSpec kShinesPiantaPit[] = {
    makeShine(160, ShineCategory::Episode),
    makeShine(161, ShineCategory::Episode),
    makeShine(162, ShineCategory::Episode),
    makeShine(163, ShineCategory::Episode),
    makeShine(164, ShineCategory::Episode),
    makeShine(165, ShineCategory::Episode),
    makeShine(211, ShineCategory::Coin100),
};

// --- Interconnected Transit Areas (STAGE_ISLE_DELFINO = 78, shineStage 76, episodes 0..8) ---

constexpr TrackerShineSpec kShinesTransit0[] = {makeShine(199, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit1[] = {makeShine(200, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit2[] = {makeShine(201, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit3[] = {makeShine(202, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit4[] = {makeShine(203, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit5[] = {makeShine(204, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit6[] = {makeShine(205, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit7[] = {makeShine(206, ShineCategory::Episode)};
constexpr TrackerShineSpec kShinesTransit8[] = {makeShine(220, ShineCategory::Episode)};

// --- Daisy Cruiser Postgame ---

// Daisy Cruiser (shineStage 66): 4 Episode + 100-Coin (212) + 1 Hidden (170)
constexpr TrackerShineSpec kShinesCruiser[] = {
    makeShine(166, ShineCategory::Episode),
    makeShine(167, ShineCategory::Episode),
    makeShine(168, ShineCategory::Episode),
    makeShine(169, ShineCategory::Episode),
    makeShine(212, ShineCategory::Coin100),
    makeShine(170, ShineCategory::Hidden),
};

// Mario's Dream (shineStage 67): 4 Episode + 100-Coin (213)
constexpr TrackerShineSpec kShinesMarioDream[] = {
    makeShine(171, ShineCategory::Episode),
    makeShine(172, ShineCategory::Episode),
    makeShine(173, ShineCategory::Episode),
    makeShine(174, ShineCategory::Episode),
    makeShine(213, ShineCategory::Coin100),
};

// Lancia Fredda (shineStage 68): 4 Episode + 100-Coin (214)
constexpr TrackerShineSpec kShinesLancia[] = {
    makeShine(175, ShineCategory::Episode),
    makeShine(176, ShineCategory::Episode),
    makeShine(177, ShineCategory::Episode),
    makeShine(178, ShineCategory::Episode),
    makeShine(214, ShineCategory::Coin100),
};

// Vaporwave (shineStage 69): 4 Episode + 100-Coin (215)
constexpr TrackerShineSpec kShinesVaporwave[] = {
    makeShine(179, ShineCategory::Episode),
    makeShine(180, ShineCategory::Episode),
    makeShine(181, ShineCategory::Episode),
    makeShine(182, ShineCategory::Episode),
    makeShine(215, ShineCategory::Coin100),
};

// Yoshi Village (shineStage 70): 4 Episode + 100-Coin (216)
constexpr TrackerShineSpec kShinesYoshiVillage[] = {
    makeShine(183, ShineCategory::Episode),
    makeShine(184, ShineCategory::Episode),
    makeShine(185, ShineCategory::Episode),
    makeShine(186, ShineCategory::Episode),
    makeShine(216, ShineCategory::Coin100),
};

// Red Lily City (shineStage 72): 4 Episode + 100-Coin (217)
constexpr TrackerShineSpec kShinesRedLily[] = {
    makeShine(187, ShineCategory::Episode),
    makeShine(188, ShineCategory::Episode),
    makeShine(189, ShineCategory::Episode),
    makeShine(190, ShineCategory::Episode),
    makeShine(217, ShineCategory::Coin100),
};

// Peach Beach (shineStage 73): 4 Episode + 100-Coin (218)
constexpr TrackerShineSpec kShinesPeachBeach[] = {
    makeShine(191, ShineCategory::Episode),
    makeShine(192, ShineCategory::Episode),
    makeShine(193, ShineCategory::Episode),
    makeShine(194, ShineCategory::Episode),
    makeShine(218, ShineCategory::Coin100),
};

// Spettro Casino (shineStage 74): 4 Episode + 100-Coin (219)
constexpr TrackerShineSpec kShinesSpettro[] = {
    makeShine(195, ShineCategory::Episode),
    makeShine(196, ShineCategory::Episode),
    makeShine(197, ShineCategory::Episode),
    makeShine(198, ShineCategory::Episode),
    makeShine(219, ShineCategory::Coin100),
};

template <size_t N>
constexpr uint16_t arrayLen(const TrackerShineSpec (&)[N]) {
    return static_cast<uint16_t>(N);
}

// Authoritative Eclipse v1.1.0 stage catalog ordered by Region.
constexpr TrackerStageSpec kStageCatalog[] = {
    // Region 0: Isle Delfino (15 stages: 190 Shines, 340 Blue Coins)
    {0, 0, -1, TrackerRegionId::IsleDelfino, "Delfino Airstrip",
     kShinesAirstrip, arrayLen(kShinesAirstrip), 0, 0, 0},
    {1, 1, -1, TrackerRegionId::IsleDelfino, "Delfino Plaza",
     kShinesPlaza, arrayLen(kShinesPlaza), 0, 20, 0x10078u},
    {2, 2, -1, TrackerRegionId::IsleDelfino, "Bianco Hills",
     kShinesBianco, arrayLen(kShinesBianco), 20, 30, 0x100AAu},
    {3, 3, -1, TrackerRegionId::IsleDelfino, "Ricco Harbor",
     kShinesRicco, arrayLen(kShinesRicco), 50, 30, 0x100DCu},
    {4, 4, -1, TrackerRegionId::IsleDelfino, "Gelato Beach",
     kShinesGelato, arrayLen(kShinesGelato), 80, 30, 0x1010Eu},
    {5, 5, -1, TrackerRegionId::IsleDelfino, "Pinna Park",
     kShinesPinna, arrayLen(kShinesPinna), 110, 30, 0x10140u},
    {6, 6, -1, TrackerRegionId::IsleDelfino, "Sirena Beach",
     kShinesSirena, arrayLen(kShinesSirena), 140, 30, 0x10172u},
    {9, 8, -1, TrackerRegionId::IsleDelfino, "Noki Bay",
     kShinesNoki, arrayLen(kShinesNoki), 200, 30, 0x101D6u},
    {8, 7, -1, TrackerRegionId::IsleDelfino, "Pianta Village",
     kShinesPianta, arrayLen(kShinesPianta), 170, 30, 0x101A4u},
    {52, 9, -1, TrackerRegionId::IsleDelfino, "Corona Mountain",
     nullptr, 0, 230, 10, 0x10208u},
    {61, 61, -1, TrackerRegionId::IsleDelfino, "Erto Rock",
     kShinesErto, arrayLen(kShinesErto), 240, 20, 0x1023Au},
    {62, 62, -1, TrackerRegionId::IsleDelfino, "Lighthouse Island",
     kShinesLighthouse, arrayLen(kShinesLighthouse), 260, 20, 0x1024Eu},
    {63, 63, -1, TrackerRegionId::IsleDelfino, "Warship Island",
     kShinesWarship, arrayLen(kShinesWarship), 280, 20, 0x10262u},
    {64, 64, -1, TrackerRegionId::IsleDelfino, "Hotel Lacrima",
     kShinesLacrima, arrayLen(kShinesLacrima), 300, 20, 0x10276u},
    {67, 65, -1, TrackerRegionId::IsleDelfino, "Pianta Pit",
     kShinesPiantaPit, arrayLen(kShinesPiantaPit), 320, 20, 0x1028Au},

    // Region 1: Interconnected Transit Areas (9 zones in STAGE_ISLE_DELFINO: 9 Shines, 0 Blue Coins)
    {78, 76, 0, TrackerRegionId::TransitAreas, "Boilente Crypt",
     kShinesTransit0, arrayLen(kShinesTransit0), 0, 0, 0},
    {78, 76, 1, TrackerRegionId::TransitAreas, "Arido Trail",
     kShinesTransit1, arrayLen(kShinesTransit1), 0, 0, 0},
    {78, 76, 2, TrackerRegionId::TransitAreas, "Arcobaleno Cove",
     kShinesTransit2, arrayLen(kShinesTransit2), 0, 0, 0},
    {78, 76, 3, TrackerRegionId::TransitAreas, "Sonnolento Grove",
     kShinesTransit3, arrayLen(kShinesTransit3), 0, 0, 0},
    {78, 76, 4, TrackerRegionId::TransitAreas, "Rugivosa Marsh",
     kShinesTransit4, arrayLen(kShinesTransit4), 0, 0, 0},
    {78, 76, 5, TrackerRegionId::TransitAreas, "Giovane Creek",
     kShinesTransit5, arrayLen(kShinesTransit5), 0, 0, 0},
    {78, 76, 6, TrackerRegionId::TransitAreas, "Marea Reef",
     kShinesTransit6, arrayLen(kShinesTransit6), 0, 0, 0},
    {78, 76, 7, TrackerRegionId::TransitAreas, "Ricco Station",
     kShinesTransit7, arrayLen(kShinesTransit7), 0, 0, 0},
    {78, 76, 8, TrackerRegionId::TransitAreas, "Delfino Express",
     kShinesTransit8, arrayLen(kShinesTransit8), 0, 0, 0},

    // Region 2: Daisy Cruiser Postgame (8 stages: 41 Shines, 80 Blue Coins)
    {68, 66, -1, TrackerRegionId::DaisyCruiser, "Daisy Cruiser",
     kShinesCruiser, arrayLen(kShinesCruiser), 340, 10, 0x1029Eu},
    {69, 67, -1, TrackerRegionId::DaisyCruiser, "Mario's Dream",
     kShinesMarioDream, arrayLen(kShinesMarioDream), 350, 10, 0x102B2u},
    {70, 68, -1, TrackerRegionId::DaisyCruiser, "Lancia Fredda",
     kShinesLancia, arrayLen(kShinesLancia), 360, 10, 0x102C6u},
    {71, 69, -1, TrackerRegionId::DaisyCruiser, "Vaporwave",
     kShinesVaporwave, arrayLen(kShinesVaporwave), 370, 10, 0x102DAu},
    {72, 70, -1, TrackerRegionId::DaisyCruiser, "Yoshi Village",
     kShinesYoshiVillage, arrayLen(kShinesYoshiVillage), 380, 10, 0x102EEu},
    {74, 72, -1, TrackerRegionId::DaisyCruiser, "Red Lily City",
     kShinesRedLily, arrayLen(kShinesRedLily), 390, 10, 0x10302u},
    {75, 73, -1, TrackerRegionId::DaisyCruiser, "Peach Beach",
     kShinesPeachBeach, arrayLen(kShinesPeachBeach), 400, 10, 0x10316u},
    {76, 74, -1, TrackerRegionId::DaisyCruiser, "Spettro Casino",
     kShinesSpettro, arrayLen(kShinesSpettro), 410, 10, 0x1032Au},

    // Region 3: Peach's Castle (1 hub/gallery area: 0 Shines, 0 Blue Coins)
    {77, 75, -1, TrackerRegionId::PeachsCastle, "Peach's Castle",
     nullptr, 0, 0, 0, 0},
};

// Vanilla SMS shineStageTable (StageUtil.cpp) + Eclipse Corona Ex override (0x31 -> 9).
constexpr uint8_t kVanillaShineStageTable[61] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x06,
    0x07, 0x08, 0x09, 0x01, 0x01, 0x05, 0x06, 0x01,
    0x08, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x02, 0x01, 0x03, 0x08,
    0x04, 0x04, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
    0x06, 0x05, 0x07, 0x07, 0x08, 0x08, 0x02, 0x02,
    0x03, 0x09, 0x05, 0x06, 0x09, 0x01, 0x01, 0x02,
    0x06, 0x08, 0x05, 0x03, 0x09,
};

int resolveEclipseShineStage(uint8_t rawStageId) {
    if (rawStageId < 61u) {
        return static_cast<int>(kVanillaShineStageTable[rawStageId]);
    }
    switch (rawStageId) {
    case 61:  // STAGE_ERTO
    case 81:  // STAGE_ERTO_EX
        return 61;
    case 62:  // STAGE_LIGHTHOUSE
    case 79:  // STAGE_LIGHTHOUSE_BOSS
    case 82:  // STAGE_LIGHTHOUSE_EX
        return 62;
    case 63:  // STAGE_WARSHIP
    case 83:  // STAGE_WARSHIP_EX
        return 63;
    case 64:  // STAGE_LACRIMA
    case 65:  // STAGE_LACRIMA_INSIDE
    case 66:  // STAGE_LACRIMA_BACKHOUSE
    case 84:  // STAGE_LACRIMA_EX0
    case 89:  // STAGE_LACRIMA_EX1
        return 64;
    case 67:  // STAGE_PIANTA_PIT
        return 65;
    case 68:  // STAGE_CRUISER
    case 85:  // STAGE_CRUISER_EX
        return 66;
    case 69:  // STAGE_MARIO_DREAM
        return 67;
    case 70:  // STAGE_LANCIA
    case 86:  // STAGE_LANCIA_EX
        return 68;
    case 71:  // STAGE_VAPORWAVE
    case 87:  // STAGE_VAPORWAVE_EX
        return 69;
    case 72:  // STAGE_YOSHI_VILLAGE
    case 88:  // STAGE_YOSHI_EX
        return 70;
    case 74:  // STAGE_RED_LILY
    case 90:  // STAGE_RED_LILY_EX
        return 72;
    case 75:  // STAGE_PEACH_BEACH
    case 91:  // STAGE_PEACH_BEACH_EX
        return 73;
    case 76:  // STAGE_SPETTRO_CASINO
    case 92:  // STAGE_SPETTRO_EX
        return 74;
    case 77:  // STAGE_PEACH_CASTLE
        return 75;
    case 78:  // STAGE_ISLE_DELFINO
        return 76;
    default:
        return -1;
    }
}

}  // namespace

const char* trackerRegionName(TrackerRegionId region) {
    switch (region) {
    case TrackerRegionId::IsleDelfino:
        return "Isle Delfino";
    case TrackerRegionId::TransitAreas:
        return "Interconnected Transit Areas";
    case TrackerRegionId::DaisyCruiser:
        return "Daisy Cruiser Postgame";
    case TrackerRegionId::PeachsCastle:
        return "Peach's Castle";
    case TrackerRegionId::Count:
        break;
    }
    return "";
}

const TrackerStageSpec* trackerStageCatalog(size_t& outCount) {
    outCount = sizeof(kStageCatalog) / sizeof(kStageCatalog[0]);
    return kStageCatalog;
}

uint32_t eclipseShineFlagId(uint16_t shineId) {
    if (shineId >= kEclipseTotalShines) {
        return 0;
    }
    if (shineId < 120u) {
        return 0x10000u + static_cast<uint32_t>(shineId);
    }
    return 0x60040u + static_cast<uint32_t>(shineId - 120u);
}

uint32_t eclipseBlueCoinFlagId(uint16_t blueCoinIndex) {
    if (blueCoinIndex >= kEclipseTotalBlueCoins) {
        return 0;
    }
    size_t count = 0;
    const TrackerStageSpec* catalog = trackerStageCatalog(count);
    for (size_t i = 0; i < count; ++i) {
        const auto& st = catalog[i];
        if (st.blueCoinCount == 0) {
            continue;
        }
        if (blueCoinIndex >= st.blueCoinBitStart &&
            blueCoinIndex < static_cast<uint16_t>(st.blueCoinBitStart + st.blueCoinCount)) {
            return st.blueCoinFlagBase + static_cast<uint32_t>(blueCoinIndex - st.blueCoinBitStart);
        }
    }
    return 0;
}

int findTrackerStageIndex(uint8_t rawStageId, uint8_t episodeId) {
    const int shineStage = resolveEclipseShineStage(rawStageId);
    if (shineStage < 0) {
        return -1;
    }

    size_t count = 0;
    const TrackerStageSpec* catalog = trackerStageCatalog(count);

    // STAGE_ISLE_DELFINO (shineStage 76) splits into 9 named Interconnected Transit Areas by episodeId 0..8.
    if (shineStage == 76) {
        const int8_t targetEp = (episodeId <= 8u) ? static_cast<int8_t>(episodeId) : 0;
        for (size_t i = 0; i < count; ++i) {
            if (catalog[i].shineStageId == 76u && catalog[i].episodeFilter == targetEp) {
                return static_cast<int>(i);
            }
        }
    }

    for (size_t i = 0; i < count; ++i) {
        if (catalog[i].shineStageId == static_cast<uint8_t>(shineStage) &&
            catalog[i].episodeFilter < 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

TrackerProgressSnapshot buildTrackerProgress(const CompanionSnapshot& snap) {
    TrackerProgressSnapshot out{};
    out.totalShinesMax = kEclipseTotalShines;
    out.totalBlueCoinsMax = kEclipseTotalBlueCoins;
    out.currentStageCatalogIndex = findTrackerStageIndex(snap.stageId, snap.episodeId);

    for (size_t r = 0; r < static_cast<size_t>(TrackerRegionId::Count); ++r) {
        const auto regionId = static_cast<TrackerRegionId>(r);
        out.regions[r].region = regionId;
        out.regions[r].name = trackerRegionName(regionId);
    }

    size_t count = 0;
    const TrackerStageSpec* catalog = trackerStageCatalog(count);

    for (size_t i = 0; i < count; ++i) {
        const auto& spec = catalog[i];
        TrackerStageProgress stage{};
        stage.catalogIndex = static_cast<int>(i);
        stage.region = spec.region;
        stage.name = spec.name;
        stage.isCurrentStage = (static_cast<int>(i) == out.currentStageCatalogIndex);
        stage.shinesTotal = spec.shineCount;
        stage.blueCoinsTotal = spec.blueCoinCount;
        stage.shineSlots.reserve(spec.shineCount);

        for (uint16_t s = 0; s < spec.shineCount; ++s) {
            const auto& sh = spec.shines[s];
            const bool collected = hasShineBit(snap, sh.shineId);
            stage.shineSlots.push_back(TrackerShineSlotState{
                sh.shineId,
                sh.flagId,
                sh.category,
                sh.isBlueCoinTrade,
                collected,
            });
            if (collected) {
                ++stage.shinesGot;
            }
            switch (sh.category) {
            case ShineCategory::Episode:
                ++stage.episodeTotal;
                if (collected) ++stage.episodeGot;
                break;
            case ShineCategory::Coin100:
                ++stage.coin100Total;
                if (collected) ++stage.coin100Got;
                break;
            case ShineCategory::Hidden:
                ++stage.hiddenTotal;
                if (collected) ++stage.hiddenGot;
                break;
            }
        }

        for (uint16_t b = 0; b < spec.blueCoinCount; ++b) {
            if (hasBlueCoinBit(snap, static_cast<uint16_t>(spec.blueCoinBitStart + b))) {
                ++stage.blueCoinsGot;
            }
        }

        auto& region = out.regions[static_cast<size_t>(spec.region)];
        region.shinesGot = static_cast<uint16_t>(region.shinesGot + stage.shinesGot);
        region.shinesTotal = static_cast<uint16_t>(region.shinesTotal + stage.shinesTotal);
        region.blueCoinsGot = static_cast<uint16_t>(region.blueCoinsGot + stage.blueCoinsGot);
        region.blueCoinsTotal = static_cast<uint16_t>(region.blueCoinsTotal + stage.blueCoinsTotal);
        region.stages.push_back(std::move(stage));

        out.totalShinesGot = static_cast<uint16_t>(out.totalShinesGot + region.stages.back().shinesGot);
        out.totalBlueCoinsGot =
            static_cast<uint16_t>(out.totalBlueCoinsGot + region.stages.back().blueCoinsGot);
    }

    return out;
}

}  // namespace eclipse_ds
