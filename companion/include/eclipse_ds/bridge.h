#ifndef ECLIPSE_DS_BRIDGE_H
#define ECLIPSE_DS_BRIDGE_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace eclipse_ds {

inline constexpr uint16_t kEclipseTotalShines = 240;
inline constexpr uint16_t kEclipseTotalBlueCoins = 420;
inline constexpr size_t kMaxStagePins = 96;
inline constexpr size_t kSaveSlotCount = 3;
inline constexpr size_t kMaxCommandQueue = 64;

enum class GamePhase : uint8_t {
    Boot = 0,
    Title = 1,
    FileSelect = 2,
    EpisodeSelect = 3,
    InStage = 4,
    Pause = 5,
    Cutscene = 6,
    Loading = 7,
};

enum class TopHudMode : uint8_t {
    CleanTop = 0,    // Wii U style: hide top HUD when secondary display is active
    ClassicTop = 1,  // 3DS style: keep top HUD visible
};

enum class CompanionTab : uint8_t {
    Map = 0,
    Tracker = 1,
    QuickDeck = 2,
};

enum class CharacterId : uint8_t {
    Mario = 0,
    Luigi = 1,
    Piantissimo = 2,
    ShadowMario = 3,
};

inline constexpr uint8_t kCharBitMario = 1u << 0;
inline constexpr uint8_t kCharBitLuigi = 1u << 1;
inline constexpr uint8_t kCharBitPiantissimo = 1u << 2;
inline constexpr uint8_t kCharBitShadowMario = 1u << 3;

enum class NozzleKind : uint8_t {
    Spray = 0,
    Rocket = 1,
    Underwater = 2,
    Yoshi = 3,
    Hover = 4,
    Turbo = 5,
    None = 255,
};

enum class CollectibleKind : uint8_t {
    Shine = 0,
    BlueCoin = 1,
    ExitPortal = 2,
};

struct CollectiblePin {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    uint16_t flagId = 0;
    uint8_t kind = 0;  // CollectibleKind
    bool collected = false;
};

struct SaveSlotSummary {
    bool present = false;
    uint16_t totalShines = 0;
    uint16_t totalBlueCoins = 0;
    uint8_t unlockedCharMask = kCharBitMario;
};

struct CompanionSnapshot {
    uint64_t frameSeq = 0;
    GamePhase phase = GamePhase::Boot;
    float fadeAlpha = 0.0f;  // 0.0 (bright) .. 1.0 (fully faded/cutscene dim)
    uint8_t stageId = 0;
    uint8_t episodeId = 0;
    uint8_t activeCharacter = static_cast<uint8_t>(CharacterId::Mario);
    uint8_t unlockedCharMask = kCharBitMario;
    float playerX = 0.0f;
    float playerY = 0.0f;
    float playerZ = 0.0f;
    float playerYawRad = 0.0f;
    int16_t health = 0;  // 0..8
    int16_t lives = 0;
    int32_t coins = 0;
    int16_t redCoins = 0;
    bool redCoinsActive = false;
    uint8_t currentNozzle = static_cast<uint8_t>(NozzleKind::Spray);
    uint8_t secondaryNozzle = static_cast<uint8_t>(NozzleKind::Hover);
    float fluddWaterRatio = 0.0f;  // 0.0..1.0
    bool hasFludd = false;
    float abilityChargeRatio = 0.0f;  // 0.0..1.0 for Piantissimo / Shadow Mario
    uint8_t abilityCount = 0;         // e.g., active balloons / portals
    uint32_t shineBits[8] = {};       // Covers all 240 Eclipse Shines
    uint32_t blueCoinBits[14] = {};   // Covers all 420 Eclipse Blue Coins
    uint16_t stageShineGot = 0;
    uint16_t stageShineTotal = 0;
    uint16_t stageBlueGot = 0;
    uint16_t stageBlueTotal = 0;
    uint16_t totalShines = 0;
    uint16_t totalBlueCoins = 0;
    TopHudMode effectiveTopHud = TopHudMode::ClassicTop;
    bool secondaryDisplayActive = false;
    uint16_t pinCount = 0;
    CollectiblePin pins[kMaxStagePins] = {};
    SaveSlotSummary saveSlots[kSaveSlotCount] = {};
    char stageName[64] = {};
    char episodeName[64] = {};
};

enum class CommandType : uint8_t {
    SetTopHudMode = 0,
    ResetArea = 1,
    ReturnToHub = 2,
    SwapCharacter = 3,      // Checked against unlockedCharMask on game thread
    SavePortableState = 4,
    LoadPortableState = 5,
    SaveExactState = 6,     // Rejected unless experimentalExactStates == true
    LoadExactState = 7,
    OpenPortSettings = 8,
};

struct CompanionCommand {
    CommandType type = CommandType::SetTopHudMode;
    int32_t arg0 = 0;
};

// Bitmask helpers for Eclipse's 240 Shines and 420 Blue Coins.
bool hasShineBit(const CompanionSnapshot& snap, uint16_t shineId);
void setShineBit(CompanionSnapshot& snap, uint16_t shineId, bool collected);
uint16_t countShineBits(const CompanionSnapshot& snap);

bool hasBlueCoinBit(const CompanionSnapshot& snap, uint16_t blueCoinIndex);
void setBlueCoinBit(CompanionSnapshot& snap, uint16_t blueCoinIndex, bool collected);
uint16_t countBlueCoinBits(const CompanionSnapshot& snap);

// Clean Top automatically suspends to Classic Top whenever no secondary display is active.
TopHudMode resolveEffectiveTopHud(TopHudMode requested, bool secondaryDisplayActive);

// Game-thread validation of progression-gated & experimental commands.
bool isCommandAllowed(const CompanionCommand& cmd,
                      const CompanionSnapshot& snap,
                      bool experimentalExactStates);

// Thread-safe double-buffered snapshot channel + bounded FIFO command queue.
class CompanionBridge {
public:
    CompanionBridge();

    // Game thread: publishes the next frame snapshot (assigns monotonic frameSeq).
    void publishSnapshot(const CompanionSnapshot& snapshot);

    // Companion render/UI thread: reads the latest published snapshot coherently.
    CompanionSnapshot readSnapshot() const;

    // Companion UI thread: queues a command for the game thread. Returns false if full.
    bool pushCommand(const CompanionCommand& cmd);

    // Game thread: pops the oldest queued command. Returns false if empty.
    bool popCommand(CompanionCommand& outCmd);

    // Companion display attachment status (managed by desktop dual-window or Android Presentation).
    void setSecondaryDisplayActive(bool active);
    bool isSecondaryDisplayActive() const;

    // Requested Top HUD preference (CleanTop by default when dual-screen is active).
    void setRequestedTopHudMode(TopHudMode mode);
    TopHudMode requestedTopHudMode() const;

    // Opt-in Experimental Exact Save States flag (false by default; enforced on game thread).
    void setExperimentalExactStates(bool enabled);
    bool isExperimentalExactStatesEnabled() const;

private:
    mutable std::mutex snapshotMutex_;
    std::array<CompanionSnapshot, 2> buffers_{};
    size_t readIndex_ = 0;
    uint64_t nextFrameSeq_ = 1;

    mutable std::mutex commandMutex_;
    std::array<CompanionCommand, kMaxCommandQueue> commands_{};
    size_t cmdHead_ = 0;
    size_t cmdTail_ = 0;
    size_t cmdCount_ = 0;

    std::atomic<bool> secondaryDisplayActive_{false};
    std::atomic<uint8_t> requestedTopHud_{static_cast<uint8_t>(TopHudMode::CleanTop)};
    std::atomic<bool> experimentalExactStates_{false};
};

CompanionBridge& globalBridge();

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_BRIDGE_H
