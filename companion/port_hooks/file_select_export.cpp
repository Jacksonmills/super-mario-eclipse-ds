#include "file_select_export.h"

#include "eclipse_ds/context_state.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <sys/stat.h>

namespace {

struct CachedCardSlots {
    std::mutex mu;
    std::string path;
    time_t mtime = 0;
    off_t size = 0;
    bool valid = false;
    std::array<eclipse_ds::SaveSlotSummary, eclipse_ds::kSaveSlotCount> slots{};
};

CachedCardSlots& slotCache() {
    static CachedCardSlots cache;
    return cache;
}

std::string resolveCardDir() {
    if (const char* d = std::getenv("SMS_SAVE_DIR"); d && d[0] != '\0') {
        return std::string(d);
    }
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && x[0] != '\0') {
        return std::string(x) + "/sms-port/card-a";
    }
    const char* home = std::getenv("HOME");
    return std::string(home && home[0] != '\0' ? home : ".") + "/.local/share/sms-port/card-a";
}

bool findSaveDatPath(const std::string& cardDir, std::string& outPath, struct stat& outSt) {
    static constexpr const char* kNames[2] = {
        "/GMSE04_super_mario_sunshine.dat",
        "/super_mario_sunshine.dat",
    };
    for (const char* rel : kNames) {
        const std::string p = cardDir + rel;
        if (stat(p.c_str(), &outSt) == 0 && outSt.st_size >= static_cast<off_t>(eclipse_ds::kCardSaveFileSize)) {
            outPath = p;
            return true;
        }
    }
    return false;
}

}  // namespace

extern "C" {

int eclipse_ds_export_file_select_slots(struct EclipseDsSaveSlotRaw* outSlots, size_t count) {
    if (!outSlots || count == 0) {
        return 0;
    }
    const size_t n = count < eclipse_ds::kSaveSlotCount ? count : eclipse_ds::kSaveSlotCount;

    const std::string cardDir = resolveCardDir();
    std::string datPath;
    struct stat st {};
    const bool found = findSaveDatPath(cardDir, datPath, st);

    CachedCardSlots& cache = slotCache();
    std::lock_guard<std::mutex> lock(cache.mu);

    if (!found) {
        cache.valid = false;
        cache.path.clear();
        for (size_t i = 0; i < n; ++i) {
            outSlots[i].present = 0;
            outSlots[i].totalShines = 0;
            outSlots[i].totalBlueCoins = 0;
            outSlots[i].unlockedCharMask = eclipse_ds::kCharBitMario;
        }
        return 0;
    }

    if (!cache.valid || cache.path != datPath || cache.mtime != st.st_mtime || cache.size != st.st_size) {
        std::array<eclipse_ds::SaveSlotSummary, eclipse_ds::kSaveSlotCount> parsed{};
        if (eclipse_ds::loadEclipseSaveSlotsFromCardDir(cardDir, parsed)) {
            cache.path = datPath;
            cache.mtime = st.st_mtime;
            cache.size = st.st_size;
            cache.slots = parsed;
            cache.valid = true;
        } else {
            cache.valid = false;
            return 0;
        }
    }

    for (size_t i = 0; i < n; ++i) {
        outSlots[i].present = cache.slots[i].present ? 1 : 0;
        outSlots[i].totalShines = cache.slots[i].totalShines;
        outSlots[i].totalBlueCoins = cache.slots[i].totalBlueCoins;
        outSlots[i].unlockedCharMask = cache.slots[i].unlockedCharMask;
    }
    return 1;
}

void eclipse_ds_reset_file_select_cache(void) {
    CachedCardSlots& cache = slotCache();
    std::lock_guard<std::mutex> lock(cache.mu);
    cache.valid = false;
    cache.path.clear();
    cache.mtime = 0;
    cache.size = 0;
    cache.slots = {};
}

}  // extern "C"
