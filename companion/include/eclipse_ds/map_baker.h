#ifndef ECLIPSE_DS_MAP_BAKER_H
#define ECLIPSE_DS_MAP_BAKER_H

#include "eclipse_ds/disc_assets.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace eclipse_ds {

inline constexpr uint32_t kDefaultMapResolution = 512;

// GameCube / Sunshine collision surface categories relevant to map rendering.
enum class MapSurfaceClass : uint8_t {
    Empty = 0,
    Terrain = 1,
    Sand = 2,
    WetGround = 3,
    Indoors = 4,
    Water = 5,
    Hazard = 6,
    Goop = 7,
};

// Platform-independent world-space collision triangle fed from TBGCheckData / map.col
// or synthetic host unit tests.
struct MapTriangle {
    float v0[3] = {0.0f, 0.0f, 0.0f};
    float v1[3] = {0.0f, 0.0f, 0.0f};
    float v2[3] = {0.0f, 0.0f, 0.0f};
    uint16_t surfaceType = 0;  // Sunshine BGTypeBits (mBGType)
    bool isGoop = false;
};

struct StageMapBounds {
    float minX = -1000.0f;
    float maxX = 1000.0f;
    float minZ = -1000.0f;
    float maxZ = 1000.0f;
    float minY = 0.0f;
    float maxY = 100.0f;

    float width() const { return maxX - minX; }
    float depth() const { return maxZ - minZ; }
    float centerX() const { return 0.5f * (minX + maxX); }
    float centerZ() const { return 0.5f * (minZ + maxZ); }
    bool valid() const { return maxX > minX && maxZ > minZ; }
};

struct BakedStageMap {
    std::string stageKey;
    std::string discHash;
    StageMapBounds bounds{};
    RgbaImage image{};
    bool fromCustomOverride = false;
    bool fromCache = false;

    bool valid() const { return bounds.valid() && image.valid(); }
};

// Classifies a Sunshine/Eclipse mBGType + goop flag for map shading.
MapSurfaceClass classifyCollisionSurface(uint16_t bgType, bool isGoop);

// Returns true for non-walkable trigger/OOB/death/warp collision types skipped during map baking.
bool isSkippedMapCollisionType(uint16_t bgType);

// Builds a canonical, filesystem-safe stage key from stage ID, scene archive name, and collision hash.
std::string buildStageKey(uint8_t stageId, const char* sceneName, uint64_t collisionHash);

// Computes padded orthographic XZ + Y world bounds from collision triangles.
StageMapBounds computeStageBounds(const MapTriangle* tris, size_t count);

// Orthographically rasterizes a stage's collision triangles into a top-down RGBA texture
// with elevation shading, cliff edge contrast, and water/hazard/goop tinting.
bool bakeStageMap(const MapTriangle* tris,
                  size_t count,
                  uint32_t resolution,
                  BakedStageMap& outMap);

// Self-contained RGBA8 PNG encoder/decoder (zero external dependencies; supports standard
// zlib/DEFLATE PNGs including user-supplied illustrated/HD custom maps).
bool writePngRgba(const std::string& path, const RgbaImage& image);
bool readPngRgba(const std::string& path, RgbaImage& outImage);

// Reads/writes sidecar bounds metadata (<map>.meta).
bool writeStageBoundsMeta(const std::string& path, const StageMapBounds& bounds);
bool readStageBoundsMeta(const std::string& path, StageMapBounds& outBounds);

// Returns ordered candidate stems (without .png/.meta extension) for custom_maps/ lookup:
// clean human-readable names (e.g. s01_delfino_plaza_e2, s01_delfino_plaza, s01_e2, s01)
// FIRST, falling back to collision-hash-qualified <stageKey>.
std::vector<std::string> buildCustomMapCandidateStems(const std::string& stageKey,
                                                      uint8_t episodeId = 0xFF);

// Checks human-readable custom_maps/<stem>.png (falling back to <stageKey>.png) first,
// then baked_maps/<discHash>/<stageKey>.png+.meta, and on cache miss bakes offline from
// collision triangles and persists to local cache.
bool loadOrBakeStageMap(const std::string& customMapsDir,
                        const std::string& cacheRootDir,
                        const std::string& discHash,
                        const std::string& stageKey,
                        const MapTriangle* tris,
                        size_t count,
                        uint32_t resolution,
                        BakedStageMap& outMap,
                        uint8_t episodeId = 0xFF);

// Thread-safe active stage map store shared between game-thread map_export and CompanionRenderer.
class StageMapStore {
public:
    void setDirectories(const std::string& customMapsDir, const std::string& cacheRootDir);
    std::string customMapsDir() const;
    std::string cacheRootDir() const;

    bool hasStage(const std::string& discHash, const std::string& stageKey) const;
    void setActiveMap(const BakedStageMap& map);
    void clear();

    bool getActiveMap(BakedStageMap& outMap) const;
    bool getActiveBounds(StageMapBounds& outBounds) const;
    uint64_t generation() const;

private:
    mutable std::mutex mutex_;
    std::string customMapsDir_;
    std::string cacheRootDir_;
    BakedStageMap active_{};
    uint64_t generation_ = 0;
};

StageMapStore& globalStageMapStore();

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_MAP_BAKER_H
