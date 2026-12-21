#include "eclipse_ds/bridge.h"

#include <algorithm>

namespace eclipse_ds {

namespace {

uint16_t popcount32(uint32_t v) {
    uint16_t count = 0;
    while (v != 0) {
        v &= (v - 1);
        ++count;
    }
    return count;
}

}  // namespace

bool hasShineBit(const CompanionSnapshot& snap, uint16_t shineId) {
    if (shineId >= kEclipseTotalShines) {
        return false;
    }
    return (snap.shineBits[shineId >> 5] & (1u << (shineId & 31u))) != 0;
}

void setShineBit(CompanionSnapshot& snap, uint16_t shineId, bool collected) {
    if (shineId >= kEclipseTotalShines) {
        return;
    }
    const uint32_t mask = 1u << (shineId & 31u);
    if (collected) {
        snap.shineBits[shineId >> 5] |= mask;
    } else {
        snap.shineBits[shineId >> 5] &= ~mask;
    }
}

uint16_t countShineBits(const CompanionSnapshot& snap) {
    uint16_t total = 0;
    for (uint16_t word = 0; word < 8; ++word) {
        uint32_t bits = snap.shineBits[word];
        if (word == 7) {
            // Shines 224..239 occupy the lower 16 bits of word 7.
            bits &= 0x0000FFFFu;
        }
        total = static_cast<uint16_t>(total + popcount32(bits));
    }
    return total;
}

bool hasBlueCoinBit(const CompanionSnapshot& snap, uint16_t blueCoinIndex) {
    if (blueCoinIndex >= kEclipseTotalBlueCoins) {
        return false;
    }
    return (snap.blueCoinBits[blueCoinIndex >> 5] & (1u << (blueCoinIndex & 31u))) != 0;
}

void setBlueCoinBit(CompanionSnapshot& snap, uint16_t blueCoinIndex, bool collected) {
    if (blueCoinIndex >= kEclipseTotalBlueCoins) {
        return;
    }
    const uint32_t mask = 1u << (blueCoinIndex & 31u);
    if (collected) {
        snap.blueCoinBits[blueCoinIndex >> 5] |= mask;
    } else {
        snap.blueCoinBits[blueCoinIndex >> 5] &= ~mask;
    }
}

uint16_t countBlueCoinBits(const CompanionSnapshot& snap) {
    uint16_t total = 0;
    for (uint16_t word = 0; word < 14; ++word) {
        uint32_t bits = snap.blueCoinBits[word];
        if (word == 13) {
            // Blue coins 416..419 occupy the lower 4 bits of word 13 (13 * 32 = 416).
            bits &= 0x0000000Fu;
        }
        total = static_cast<uint16_t>(total + popcount32(bits));
    }
    return total;
}

TopHudMode resolveEffectiveTopHud(TopHudMode requested, bool secondaryDisplayActive) {
    if (!secondaryDisplayActive) {
        return TopHudMode::ClassicTop;
    }
    return requested;
}

bool isCommandAllowed(const CompanionCommand& cmd,
                      const CompanionSnapshot& snap,
                      bool experimentalExactStates) {
    switch (cmd.type) {
    case CommandType::SwapCharacter: {
        if (cmd.arg0 < 0 || cmd.arg0 > static_cast<int32_t>(CharacterId::ShadowMario)) {
            return false;
        }
        const uint8_t bit = static_cast<uint8_t>(1u << static_cast<unsigned>(cmd.arg0));
        return (snap.unlockedCharMask & bit) != 0;
    }
    case CommandType::SaveExactState:
    case CommandType::LoadExactState:
        return experimentalExactStates && cmd.arg0 >= 0;
    case CommandType::SavePortableState:
    case CommandType::LoadPortableState:
        return cmd.arg0 >= 0;
    case CommandType::SetTopHudMode:
        return cmd.arg0 == static_cast<int32_t>(TopHudMode::CleanTop) ||
               cmd.arg0 == static_cast<int32_t>(TopHudMode::ClassicTop);
    case CommandType::ResetArea:
    case CommandType::ReturnToHub:
    case CommandType::OpenPortSettings:
        return true;
    }
    return false;
}

CompanionBridge::CompanionBridge() = default;

void CompanionBridge::publishSnapshot(const CompanionSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    const size_t writeIndex = 1u - readIndex_;
    buffers_[writeIndex] = snapshot;
    buffers_[writeIndex].frameSeq = nextFrameSeq_++;
    readIndex_ = writeIndex;
}

CompanionSnapshot CompanionBridge::readSnapshot() const {
    std::lock_guard<std::mutex> lock(snapshotMutex_);
    return buffers_[readIndex_];
}

bool CompanionBridge::pushCommand(const CompanionCommand& cmd) {
    std::lock_guard<std::mutex> lock(commandMutex_);
    if (cmdCount_ >= kMaxCommandQueue) {
        return false;
    }
    commands_[cmdTail_] = cmd;
    cmdTail_ = (cmdTail_ + 1u) % kMaxCommandQueue;
    ++cmdCount_;
    return true;
}

bool CompanionBridge::popCommand(CompanionCommand& outCmd) {
    std::lock_guard<std::mutex> lock(commandMutex_);
    if (cmdCount_ == 0) {
        return false;
    }
    outCmd = commands_[cmdHead_];
    cmdHead_ = (cmdHead_ + 1u) % kMaxCommandQueue;
    --cmdCount_;
    return true;
}

void CompanionBridge::setSecondaryDisplayActive(bool active) {
    secondaryDisplayActive_.store(active, std::memory_order_release);
}

bool CompanionBridge::isSecondaryDisplayActive() const {
    return secondaryDisplayActive_.load(std::memory_order_acquire);
}

void CompanionBridge::setRequestedTopHudMode(TopHudMode mode) {
    requestedTopHud_.store(static_cast<uint8_t>(mode), std::memory_order_release);
}

TopHudMode CompanionBridge::requestedTopHudMode() const {
    return static_cast<TopHudMode>(requestedTopHud_.load(std::memory_order_acquire));
}

void CompanionBridge::setExperimentalExactStates(bool enabled) {
    experimentalExactStates_.store(enabled, std::memory_order_release);
}

bool CompanionBridge::isExperimentalExactStatesEnabled() const {
    return experimentalExactStates_.load(std::memory_order_acquire);
}

CompanionBridge& globalBridge() {
    static CompanionBridge instance;
    return instance;
}

}  // namespace eclipse_ds
