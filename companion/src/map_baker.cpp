#include "eclipse_ds/map_baker.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <vector>

namespace eclipse_ds {

namespace {

namespace fs = std::filesystem;

constexpr float kBigTriangleEdge = 12000.0f;
constexpr float kMinFloorNormalY = 0.35f;

// --- CRC32 & Adler32 for standards-compliant PNG I/O ---

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[n] = c;
        }
        initialized = true;
    }
    uint32_t c = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

uint32_t adler32Calc(const uint8_t* data, size_t len) {
    uint32_t a = 1;
    uint32_t b = 0;
    constexpr uint32_t kMod = 65521u;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % kMod;
        b = (b + a) % kMod;
    }
    return (b << 16) | a;
}

void pushBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

uint32_t readBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

void writePngChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    pushBe32(out, static_cast<uint32_t>(len));
    const size_t typePos = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0 && data) {
        out.insert(out.end(), data, data + len);
    }
    const uint32_t crc = crc32Update(0, out.data() + typePos, 4 + len);
    pushBe32(out, crc);
}

// --- Self-contained RFC 1950/1951 zlib + DEFLATE inflater for reading arbitrary custom PNGs ---

struct BitReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t bytePos = 0;
    uint32_t bitBuf = 0;
    int bitCount = 0;

    bool ensureBits(int n) {
        while (bitCount < n) {
            if (bytePos >= size) return false;
            bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    uint32_t readBits(int n, bool& ok) {
        if (n == 0) return 0;
        if (!ensureBits(n)) {
            ok = false;
            return 0;
        }
        const uint32_t val = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return val;
    }

    void alignToByte() {
        const int skip = bitCount & 7;
        bitBuf >>= skip;
        bitCount -= skip;
    }

    bool readAlignedBytes(uint8_t* dst, size_t n) {
        alignToByte();
        for (size_t i = 0; i < n; ++i) {
            if (bitCount >= 8) {
                dst[i] = static_cast<uint8_t>(bitBuf & 0xFFu);
                bitBuf >>= 8;
                bitCount -= 8;
            } else if (bytePos < size) {
                dst[i] = data[bytePos++];
            } else {
                return false;
            }
        }
        return true;
    }
};

struct HuffmanTree {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::array<int, kMaxBits + 1> firstCode{};
    std::array<int, kMaxBits + 1> firstSym{};
    std::vector<uint16_t> symbols;

    bool build(const uint8_t* lengths, int numSymbols) {
        count.fill(0);
        int maxLen = 0;
        for (int i = 0; i < numSymbols; ++i) {
            if (lengths[i] > kMaxBits) return false;
            if (lengths[i] > 0) {
                ++count[lengths[i]];
                if (lengths[i] > maxLen) maxLen = lengths[i];
            }
        }
        if (maxLen == 0) {
            symbols.clear();
            return true;
        }
        int code = 0;
        int symIdx = 0;
        std::array<int, kMaxBits + 1> nextPos{};
        for (int bits = 1; bits <= kMaxBits; ++bits) {
            code = (code + count[bits - 1]) << 1;
            firstCode[bits] = code;
            firstSym[bits] = symIdx;
            nextPos[bits] = symIdx;
            symIdx += count[bits];
        }
        symbols.assign(static_cast<size_t>(symIdx), 0);
        for (int i = 0; i < numSymbols; ++i) {
            const int len = lengths[i];
            if (len > 0) {
                symbols[static_cast<size_t>(nextPos[len]++)] = static_cast<uint16_t>(i);
            }
        }
        return true;
    }

    int decode(BitReader& br, bool& ok) const {
        int code = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            const int bit = static_cast<int>(br.readBits(1, ok));
            if (!ok) return -1;
            code = (code << 1) | bit;
            const int c = count[len];
            if (code - firstCode[len] < c) {
                return symbols[static_cast<size_t>(firstSym[len] + (code - firstCode[len]))];
            }
        }
        ok = false;
        return -1;
    }
};

bool inflateZlib(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out, size_t maxOutBytes) {
    if (!src || srcLen < 6) return false;
    const uint8_t cmf = src[0];
    const uint8_t flg = src[1];
    if ((cmf & 0x0Fu) != 8u) return false;
    if (((static_cast<uint32_t>(cmf) << 8) | flg) % 31u != 0u) return false;
    if (flg & 0x20u) return false;  // Preset dictionary not used in PNG

    BitReader br{};
    br.data = src + 2;
    br.size = srcLen - 2;

    static constexpr uint16_t kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr uint8_t kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr uint16_t kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr uint8_t kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr uint8_t kCodeOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    out.clear();
    bool ok = true;
    uint32_t bfinal = 0;
    while (!bfinal && ok) {
        bfinal = br.readBits(1, ok);
        const uint32_t btype = br.readBits(2, ok);
        if (!ok) return false;

        if (btype == 0) {
            uint8_t hdr[4];
            if (!br.readAlignedBytes(hdr, 4)) return false;
            const uint16_t len = static_cast<uint16_t>(hdr[0] | (hdr[1] << 8));
            const uint16_t nlen = static_cast<uint16_t>(hdr[2] | (hdr[3] << 8));
            if (static_cast<uint16_t>(len ^ 0xFFFFu) != nlen) return false;
            if (out.size() + len > maxOutBytes) return false;
            const size_t oldSz = out.size();
            out.resize(oldSz + len);
            if (len > 0 && !br.readAlignedBytes(out.data() + oldSz, len)) return false;
        } else if (btype == 1 || btype == 2) {
            HuffmanTree litLenTree;
            HuffmanTree distTree;
            if (btype == 1) {
                uint8_t litLens[288];
                for (int i = 0; i <= 143; ++i) litLens[i] = 8;
                for (int i = 144; i <= 255; ++i) litLens[i] = 9;
                for (int i = 256; i <= 279; ++i) litLens[i] = 7;
                for (int i = 280; i <= 287; ++i) litLens[i] = 8;
                uint8_t distLens[32];
                std::memset(distLens, 5, sizeof(distLens));
                if (!litLenTree.build(litLens, 288) || !distTree.build(distLens, 32)) return false;
            } else {
                const int hlit = static_cast<int>(br.readBits(5, ok)) + 257;
                const int hdist = static_cast<int>(br.readBits(5, ok)) + 1;
                const int hclen = static_cast<int>(br.readBits(4, ok)) + 4;
                if (!ok || hlit > 286 || hdist > 30) return false;
                uint8_t clLens[19] = {};
                for (int i = 0; i < hclen; ++i) {
                    clLens[kCodeOrder[i]] = static_cast<uint8_t>(br.readBits(3, ok));
                }
                if (!ok) return false;
                HuffmanTree clTree;
                if (!clTree.build(clLens, 19)) return false;

                std::vector<uint8_t> lengths(static_cast<size_t>(hlit + hdist), 0);
                int idx = 0;
                while (idx < hlit + hdist) {
                    const int sym = clTree.decode(br, ok);
                    if (!ok || sym < 0) return false;
                    if (sym < 16) {
                        lengths[static_cast<size_t>(idx++)] = static_cast<uint8_t>(sym);
                    } else if (sym == 16) {
                        if (idx == 0) return false;
                        const int rep = static_cast<int>(br.readBits(2, ok)) + 3;
                        const uint8_t prev = lengths[static_cast<size_t>(idx - 1)];
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r) {
                            lengths[static_cast<size_t>(idx++)] = prev;
                        }
                    } else if (sym == 17) {
                        const int rep = static_cast<int>(br.readBits(3, ok)) + 3;
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r) {
                            lengths[static_cast<size_t>(idx++)] = 0;
                        }
                    } else if (sym == 18) {
                        const int rep = static_cast<int>(br.readBits(7, ok)) + 11;
                        for (int r = 0; r < rep && idx < hlit + hdist; ++r) {
                            lengths[static_cast<size_t>(idx++)] = 0;
                        }
                    } else {
                        return false;
                    }
                }
                if (!ok) return false;
                if (!litLenTree.build(lengths.data(), hlit) ||
                    !distTree.build(lengths.data() + hlit, hdist)) {
                    return false;
                }
            }

            while (ok) {
                const int sym = litLenTree.decode(br, ok);
                if (!ok || sym < 0) return false;
                if (sym < 256) {
                    if (out.size() >= maxOutBytes) return false;
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else if (sym <= 285) {
                    const int li = sym - 257;
                    const size_t length = kLenBase[li] + br.readBits(kLenExtra[li], ok);
                    const int dsym = distTree.decode(br, ok);
                    if (!ok || dsym < 0 || dsym >= 30) return false;
                    const size_t dist = kDistBase[dsym] + br.readBits(kDistExtra[dsym], ok);
                    if (!ok || dist == 0 || dist > out.size() || out.size() + length > maxOutBytes) {
                        return false;
                    }
                    for (size_t k = 0; k < length; ++k) {
                        out.push_back(out[out.size() - dist]);
                    }
                } else {
                    return false;
                }
            }
        } else {
            return false;
        }
    }
    return ok;
}

uint8_t paethPredictor(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<uint8_t>(a);
    if (pb <= pc) return static_cast<uint8_t>(b);
    return static_cast<uint8_t>(c);
}

// --- Geometry & shading helpers ---

bool isHugeTriangle(const MapTriangle& t) {
    const float dx01 = t.v1[0] - t.v0[0];
    const float dz01 = t.v1[2] - t.v0[2];
    const float dx12 = t.v2[0] - t.v1[0];
    const float dz12 = t.v2[2] - t.v1[2];
    const float dx20 = t.v0[0] - t.v2[0];
    const float dz20 = t.v0[2] - t.v2[2];
    const float maxSq = std::max({dx01 * dx01 + dz01 * dz01,
                                  dx12 * dx12 + dz12 * dz12,
                                  dx20 * dx20 + dz20 * dz20});
    return maxSq > (kBigTriangleEdge * kBigTriangleEdge);
}

float triangleNormalY(const MapTriangle& t) {
    const float ax = t.v1[0] - t.v0[0];
    const float ay = t.v1[1] - t.v0[1];
    const float az = t.v1[2] - t.v0[2];
    const float bx = t.v2[0] - t.v0[0];
    const float by = t.v2[1] - t.v0[1];
    const float bz = t.v2[2] - t.v0[2];
    const float nx = ay * bz - az * by;
    const float ny = az * bx - ax * bz;
    const float nz = ax * by - ay * bx;
    const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len < 1e-6f) return 0.0f;
    return ny / len;
}

bool isFiniteTri(const MapTriangle& t) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(t.v0[i]) || !std::isfinite(t.v1[i]) || !std::isfinite(t.v2[i])) {
            return false;
        }
    }
    return true;
}

uint8_t clampU8(float v) {
    if (v <= 0.0f) return 0;
    if (v >= 255.0f) return 255;
    return static_cast<uint8_t>(v + 0.5f);
}

std::string sanitizeKeyComponent(const char* raw, bool toLower = true) {
    if (!raw || !raw[0]) return "";
    std::string out;
    for (const char* p = raw; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (std::isalnum(c) || c == '_' || c == '-') {
            out.push_back(static_cast<char>(toLower ? std::tolower(c) : c));
        } else if (c == '.' || c == ' ') {
            out.push_back('_');
        }
    }
    return out;
}

}  // namespace

bool isSkippedMapCollisionType(uint16_t bgType) {
    const uint16_t base = bgType & 0x0FFFu;
    switch (base) {
    case 0x200:  // BG_TYPE_MAP_WARP
    case 0x201:  // BG_TYPE_MAP_WARP_PHASE_THROUGH
    case 0x202:  // BG_TYPE_MAP_CHANGE
    case 0x203:  // BG_TYPE_MAP_CHANGE_PHASE_THROUGH
    case 0x300:  // BG_TYPE_UNK300 (floor warp trigger)
    case 0x400:  // BG_TYPE_ONLY_MARIO_PHASES_THROUGH
    case 0x401:  // BG_TYPE_ONLY_WATER_PHASES_THROUGH
    case 0x402:  // BG_TYPE_ONLY_ENEMIES_PHASE_THROUGH
    case 0x600:  // BG_TYPE_OOB
    case 0x800:  // BG_TYPE_DEATH_PLANE
    case 0x801:  // BG_TYPE_EVERYTHING_BUT_MAP_OBJECTS_PHASE_THROUGH
        return true;
    default:
        return false;
    }
}

MapSurfaceClass classifyCollisionSurface(uint16_t bgType, bool isGoop) {
    const uint16_t base = bgType & 0x0FFFu;
    if (isSkippedMapCollisionType(bgType)) {
        return MapSurfaceClass::Empty;
    }
    if (base == 0x101 || base == 0x103 || base == 0x00B) {
        return MapSurfaceClass::Hazard;
    }
    if (base == 0x100 || base == 0x102 || base == 0x104 || base == 0x105) {
        return MapSurfaceClass::Water;
    }
    if (isGoop) {
        return MapSurfaceClass::Goop;
    }
    if (base == 0x700 || base == 0x701) {
        return MapSurfaceClass::Sand;
    }
    if (base == 0x004 || base == 0x500) {
        return MapSurfaceClass::WetGround;
    }
    if (base == 0x106 || base == 0x108 || base == 0x109) {
        return MapSurfaceClass::Indoors;
    }
    return MapSurfaceClass::Terrain;
}

std::string buildStageKey(uint8_t stageId, const char* sceneName, uint64_t collisionHash) {
    const std::string cleanScene = sanitizeKeyComponent(sceneName);
    char buf[96];
    if (!cleanScene.empty()) {
        std::snprintf(buf, sizeof(buf), "s%02u_%s_%08llx",
                      static_cast<unsigned>(stageId),
                      cleanScene.c_str(),
                      static_cast<unsigned long long>(collisionHash & 0xFFFFFFFFULL));
    } else {
        std::snprintf(buf, sizeof(buf), "s%02u_%016llx",
                      static_cast<unsigned>(stageId),
                      static_cast<unsigned long long>(collisionHash));
    }
    return buf;
}

StageMapBounds computeStageBounds(const MapTriangle* tris, size_t count) {
    StageMapBounds out{};
    if (!tris || count == 0) {
        return out;
    }

    auto accumulate = [&](bool allowHuge, bool allowFlipped, StageMapBounds& b) -> bool {
        float minX = std::numeric_limits<float>::infinity();
        float maxX = -std::numeric_limits<float>::infinity();
        float minZ = std::numeric_limits<float>::infinity();
        float maxZ = -std::numeric_limits<float>::infinity();
        float minY = std::numeric_limits<float>::infinity();
        float maxY = -std::numeric_limits<float>::infinity();
        bool found = false;

        for (size_t i = 0; i < count; ++i) {
            const MapTriangle& t = tris[i];
            if (!isFiniteTri(t) || isSkippedMapCollisionType(t.surfaceType)) {
                continue;
            }
            if (!allowHuge && isHugeTriangle(t)) {
                continue;
            }
            const float ny = triangleNormalY(t);
            const bool isFloor = allowFlipped ? (std::fabs(ny) >= kMinFloorNormalY)
                                              : (ny >= kMinFloorNormalY);
            if (!isFloor) {
                continue;
            }
            const float xs[3] = {t.v0[0], t.v1[0], t.v2[0]};
            const float ys[3] = {t.v0[1], t.v1[1], t.v2[1]};
            const float zs[3] = {t.v0[2], t.v1[2], t.v2[2]};
            for (int k = 0; k < 3; ++k) {
                if (xs[k] < minX) minX = xs[k];
                if (xs[k] > maxX) maxX = xs[k];
                if (ys[k] < minY) minY = ys[k];
                if (ys[k] > maxY) maxY = ys[k];
                if (zs[k] < minZ) minZ = zs[k];
                if (zs[k] > maxZ) maxZ = zs[k];
            }
            found = true;
        }
        if (!found) return false;
        b.minX = minX;
        b.maxX = maxX;
        b.minZ = minZ;
        b.maxZ = maxZ;
        b.minY = minY;
        b.maxY = (maxY > minY + 1.0f) ? maxY : (minY + 1.0f);
        return true;
    };

    StageMapBounds raw{};
    bool ok = accumulate(false, false, raw);
    if (!ok) ok = accumulate(false, true, raw);
    if (!ok) ok = accumulate(true, true, raw);
    if (!ok) {
        return out;
    }

    // Pad and square the XZ bounds so the 512x512 map has 1:1 uniform world scale.
    const float spanX = std::max(100.0f, raw.maxX - raw.minX);
    const float spanZ = std::max(100.0f, raw.maxZ - raw.minZ);
    const float maxSpan = std::max(spanX, spanZ);
    const float pad = maxSpan * 0.06f + 120.0f;
    const float halfSide = 0.5f * maxSpan + pad;
    const float cx = 0.5f * (raw.minX + raw.maxX);
    const float cz = 0.5f * (raw.minZ + raw.maxZ);

    out.minX = cx - halfSide;
    out.maxX = cx + halfSide;
    out.minZ = cz - halfSide;
    out.maxZ = cz + halfSide;
    out.minY = raw.minY;
    out.maxY = raw.maxY;
    return out;
}

bool bakeStageMap(const MapTriangle* tris,
                  size_t count,
                  uint32_t resolution,
                  BakedStageMap& outMap) {
    if (!tris || count == 0 || resolution < 16 || resolution > 2048) {
        return false;
    }

    const StageMapBounds bounds = computeStageBounds(tris, count);
    if (!bounds.valid()) {
        return false;
    }

    const uint32_t W = resolution;
    const uint32_t H = resolution;
    const size_t pixelCount = static_cast<size_t>(W) * H;
    const float negInf = -std::numeric_limits<float>::infinity();

    std::vector<float> solidY(pixelCount, negInf);
    std::vector<uint8_t> solidClass(pixelCount, static_cast<uint8_t>(MapSurfaceClass::Empty));
    std::vector<float> waterY(pixelCount, negInf);
    std::vector<uint8_t> waterClass(pixelCount, static_cast<uint8_t>(MapSurfaceClass::Empty));

    // Determine whether stage has standard upward winding; if not, accept flipped floors.
    bool hasUpwardFloor = false;
    for (size_t i = 0; i < count; ++i) {
        const MapTriangle& t = tris[i];
        if (!isFiniteTri(t) || isSkippedMapCollisionType(t.surfaceType)) continue;
        if (triangleNormalY(t) >= kMinFloorNormalY) {
            hasUpwardFloor = true;
            break;
        }
    }

    const float invW = static_cast<float>(W) / bounds.width();
    const float invH = static_cast<float>(H) / bounds.depth();

    bool rasterizedAny = false;
    for (size_t i = 0; i < count; ++i) {
        const MapTriangle& t = tris[i];
        if (!isFiniteTri(t)) continue;
        const MapSurfaceClass surf = classifyCollisionSurface(t.surfaceType, t.isGoop);
        if (surf == MapSurfaceClass::Empty) continue;

        const float ny = triangleNormalY(t);
        const bool isFloor = hasUpwardFloor ? (ny >= kMinFloorNormalY)
                                            : (std::fabs(ny) >= kMinFloorNormalY);
        if (!isFloor) continue;

        const float ax = (t.v0[0] - bounds.minX) * invW;
        const float ay = (t.v0[2] - bounds.minZ) * invH;
        const float bx = (t.v1[0] - bounds.minX) * invW;
        const float by = (t.v1[2] - bounds.minZ) * invH;
        const float cx = (t.v2[0] - bounds.minX) * invW;
        const float cy = (t.v2[2] - bounds.minZ) * invH;

        const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
        if (std::fabs(area) < 1e-6f) continue;

        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}))));
        const int x1 = std::min(static_cast<int>(W) - 1, static_cast<int>(std::ceil(std::max({ax, bx, cx}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({ay, by, cy}))));
        const int y1 = std::min(static_cast<int>(H) - 1, static_cast<int>(std::ceil(std::max({ay, by, cy}))));
        if (x1 < x0 || y1 < y0) continue;

        const float invArea = 1.0f / area;
        const bool isLiquid = (surf == MapSurfaceClass::Water || surf == MapSurfaceClass::Hazard);

        for (int py = y0; py <= y1; ++py) {
            const float fy = static_cast<float>(py) + 0.5f;
            for (int px = x0; px <= x1; ++px) {
                const float fx = static_cast<float>(px) + 0.5f;
                const float w0 = ((bx - fx) * (cy - fy) - (by - fy) * (cx - fx)) * invArea;
                const float w1 = ((cx - fx) * (ay - fy) - (cy - fy) * (ax - fx)) * invArea;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
                    continue;
                }
                const float yVal = w0 * t.v0[1] + w1 * t.v1[1] + w2 * t.v2[1];
                const size_t idx = static_cast<size_t>(py) * W + static_cast<size_t>(px);
                if (isLiquid) {
                    if (yVal >= waterY[idx]) {
                        waterY[idx] = yVal;
                        waterClass[idx] = static_cast<uint8_t>(surf);
                        rasterizedAny = true;
                    }
                } else {
                    if (yVal >= solidY[idx]) {
                        solidY[idx] = yVal;
                        solidClass[idx] = static_cast<uint8_t>(surf);
                        rasterizedAny = true;
                    }
                }
            }
        }
    }

    if (!rasterizedAny) {
        return false;
    }

    // Recompute tighter Y range across visible solid surfaces for strong elevation contrast.
    float visMinY = std::numeric_limits<float>::infinity();
    float visMaxY = -std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < pixelCount; ++i) {
        if (solidClass[i] != static_cast<uint8_t>(MapSurfaceClass::Empty)) {
            if (solidY[i] < visMinY) visMinY = solidY[i];
            if (solidY[i] > visMaxY) visMaxY = solidY[i];
        }
    }
    if (!std::isfinite(visMinY) || !std::isfinite(visMaxY)) {
        visMinY = bounds.minY;
        visMaxY = bounds.maxY;
    }
    const float yRange = std::max(10.0f, visMaxY - visMinY);
    const float worldPerPixel = bounds.width() / static_cast<float>(W);
    const float cliffThreshold = std::max(35.0f, worldPerPixel * 2.2f);

    outMap.bounds = bounds;
    outMap.image.width = W;
    outMap.image.height = H;
    outMap.image.rgba.assign(pixelCount * 4u, 0u);

    for (uint32_t py = 0; py < H; ++py) {
        for (uint32_t px = 0; px < W; ++px) {
            const size_t idx = static_cast<size_t>(py) * W + px;
            const auto sc = static_cast<MapSurfaceClass>(solidClass[idx]);
            const auto wc = static_cast<MapSurfaceClass>(waterClass[idx]);
            const bool hasSolid = (sc != MapSurfaceClass::Empty);
            const bool hasWater = (wc != MapSurfaceClass::Empty);

            float r = 11.0f;
            float g = 16.0f;
            float b = 32.0f;

            if (hasWater && (!hasSolid || waterY[idx] >= solidY[idx] - 2.0f)) {
                const float depth = hasSolid ? std::clamp((waterY[idx] - solidY[idx]) / 600.0f, 0.0f, 1.0f)
                                             : 0.65f;
                if (wc == MapSurfaceClass::Hazard) {
                    // Distinct lava / damaging water warm crimson-orange tint.
                    r = 218.0f - depth * 36.0f;
                    g = 78.0f - depth * 28.0f;
                    b = 34.0f - depth * 12.0f;
                } else {
                    // Distinct Delfino sea / pool azure tint with shallow-to-deep gradient.
                    r = 32.0f - depth * 16.0f;
                    g = 128.0f - depth * 42.0f;
                    b = 212.0f - depth * 32.0f;
                }
            } else if (hasSolid) {
                const float hNorm = std::clamp((solidY[idx] - visMinY) / yRange, 0.0f, 1.0f);

                // Base albedo by surface class (twilight-friendly, high readability on OLED).
                switch (sc) {
                case MapSurfaceClass::Sand:
                    r = 120.0f + hNorm * 95.0f;
                    g = 104.0f + hNorm * 88.0f;
                    b = 72.0f + hNorm * 62.0f;
                    break;
                case MapSurfaceClass::WetGround:
                    r = 66.0f + hNorm * 78.0f;
                    g = 94.0f + hNorm * 90.0f;
                    b = 112.0f + hNorm * 86.0f;
                    break;
                case MapSurfaceClass::Indoors:
                    r = 92.0f + hNorm * 84.0f;
                    g = 88.0f + hNorm * 82.0f;
                    b = 108.0f + hNorm * 88.0f;
                    break;
                case MapSurfaceClass::Goop:
                    // Distinct Eclipse/Sunshine goop magenta-violet tint.
                    r = 152.0f + hNorm * 68.0f;
                    g = 52.0f + hNorm * 34.0f;
                    b = 166.0f + hNorm * 64.0f;
                    break;
                case MapSurfaceClass::Terrain:
                default:
                    // Elevation-shaded terrain: deep twilight sage -> sunlit warm stone.
                    r = 64.0f + hNorm * 138.0f;
                    g = 86.0f + hNorm * 134.0f;
                    b = 74.0f + hNorm * 102.0f;
                    break;
                }

                // Directional hillshade + cliff edge contrast from 4-neighbor height field.
                const size_t iL = static_cast<size_t>(py) * W + (px > 0 ? px - 1 : px);
                const size_t iR = static_cast<size_t>(py) * W + (px + 1 < W ? px + 1 : px);
                const size_t iU = static_cast<size_t>(py > 0 ? py - 1 : py) * W + px;
                const size_t iD = static_cast<size_t>(py + 1 < H ? py + 1 : py) * W + px;

                const bool solidL = solidClass[iL] != static_cast<uint8_t>(MapSurfaceClass::Empty);
                const bool solidR = solidClass[iR] != static_cast<uint8_t>(MapSurfaceClass::Empty);
                const bool solidU = solidClass[iU] != static_cast<uint8_t>(MapSurfaceClass::Empty);
                const bool solidD = solidClass[iD] != static_cast<uint8_t>(MapSurfaceClass::Empty);

                const float hHere = solidY[idx];
                const float hL = solidL ? solidY[iL] : hHere;
                const float hR = solidR ? solidY[iR] : hHere;
                const float hU = solidU ? solidY[iU] : hHere;
                const float hD = solidD ? solidY[iD] : hHere;

                const float gx = (hR - hL) / (2.0f * std::max(1.0f, worldPerPixel));
                const float gy = (hD - hU) / (2.0f * std::max(1.0f, worldPerPixel));
                const float hill = std::clamp(1.0f + (-gx * 0.45f - gy * 0.55f) * 0.22f, 0.72f, 1.24f);
                r *= hill;
                g *= hill;
                b *= hill;

                // Cliff edge / drop-off contrast outline.
                const float maxDrop = std::max({
                    solidL ? (hHere - hL) : cliffThreshold * 1.2f,
                    solidR ? (hHere - hR) : cliffThreshold * 1.2f,
                    solidU ? (hHere - hU) : cliffThreshold * 1.2f,
                    solidD ? (hHere - hD) : cliffThreshold * 1.2f,
                });
                const float maxRise = std::max({
                    solidL ? (hL - hHere) : 0.0f,
                    solidR ? (hR - hHere) : 0.0f,
                    solidU ? (hU - hHere) : 0.0f,
                    solidD ? (hD - hHere) : 0.0f,
                });
                if (maxRise > cliffThreshold) {
                    // Bottom of a cliff face: deepen shadow for crisp silhouette.
                    r *= 0.52f;
                    g *= 0.52f;
                    b *= 0.58f;
                } else if (maxDrop > cliffThreshold) {
                    // Top lip of a cliff/ledge: bright rim highlight.
                    r = std::min(255.0f, r * 1.18f + 16.0f);
                    g = std::min(255.0f, g * 1.18f + 16.0f);
                    b = std::min(255.0f, b * 1.15f + 14.0f);
                }
            }

            const size_t o = idx * 4u;
            outMap.image.rgba[o + 0] = clampU8(r);
            outMap.image.rgba[o + 1] = clampU8(g);
            outMap.image.rgba[o + 2] = clampU8(b);
            outMap.image.rgba[o + 3] = 255u;
        }
    }

    return true;
}

bool writePngRgba(const std::string& path, const RgbaImage& image) {
    if (!image.valid() || path.empty()) {
        return false;
    }

    std::error_code ec;
    const fs::path targetPath(path);
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path(), ec);
    }

    const size_t rowBytes = static_cast<size_t>(image.width) * 4u;
    const size_t rawSize = (rowBytes + 1u) * image.height;
    std::vector<uint8_t> raw(rawSize);
    for (uint32_t y = 0; y < image.height; ++y) {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * (rowBytes + 1u);
        dst[0] = 0u;  // Filter type 0 (None)
        std::memcpy(dst + 1, image.rgba.data() + static_cast<size_t>(y) * rowBytes, rowBytes);
    }

    // Wrap raw scanlines in valid zlib stored-blocks stream (RFC 1950 + RFC 1951).
    std::vector<uint8_t> zlib;
    zlib.reserve(rawSize + (rawSize / 65535u + 1u) * 5u + 6u);
    zlib.push_back(0x78u);
    zlib.push_back(0x01u);

    size_t offset = 0;
    while (offset < rawSize) {
        const size_t chunk = std::min<size_t>(65535u, rawSize - offset);
        const bool isFinal = (offset + chunk >= rawSize);
        zlib.push_back(isFinal ? 0x01u : 0x00u);
        const uint16_t len = static_cast<uint16_t>(chunk);
        const uint16_t nlen = static_cast<uint16_t>(~len);
        zlib.push_back(static_cast<uint8_t>(len & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
        zlib.push_back(static_cast<uint8_t>(nlen & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        offset += chunk;
    }
    pushBe32(zlib, adler32Calc(raw.data(), raw.size()));

    static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> png;
    png.reserve(zlib.size() + 64u);
    png.insert(png.end(), kPngSig, kPngSig + 8);

    std::vector<uint8_t> ihdr;
    ihdr.reserve(13);
    pushBe32(ihdr, image.width);
    pushBe32(ihdr, image.height);
    ihdr.push_back(8u);  // bit depth
    ihdr.push_back(6u);  // color type: RGBA
    ihdr.push_back(0u);  // compression
    ihdr.push_back(0u);  // filter
    ihdr.push_back(0u);  // interlace: none
    writePngChunk(png, "IHDR", ihdr.data(), ihdr.size());
    writePngChunk(png, "IDAT", zlib.data(), zlib.size());
    writePngChunk(png, "IEND", nullptr, 0);

    const std::string tmpPath = path + ".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        if (!ofs.good()) return false;
    }
    fs::rename(tmpPath, targetPath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        return false;
    }
    return true;
}

bool readPngRgba(const std::string& path, RgbaImage& outImage) {
    if (path.empty()) return false;
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const std::streamsize fsize = ifs.tellg();
    if (fsize < 33 || fsize > 64 * 1024 * 1024) return false;
    std::vector<uint8_t> data(static_cast<size_t>(fsize));
    ifs.seekg(0, std::ios::beg);
    if (!ifs.read(reinterpret_cast<char*>(data.data()), fsize)) return false;

    static const uint8_t kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (std::memcmp(data.data(), kPngSig, 8) != 0) return false;

    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t bitDepth = 0;
    uint8_t colorType = 0;
    uint8_t interlace = 0;
    bool haveIhdr = false;
    std::vector<uint8_t> palette;
    std::vector<uint8_t> trns;
    std::vector<uint8_t> idat;

    size_t pos = 8;
    while (pos + 12 <= data.size()) {
        const uint32_t chunkLen = readBe32(data.data() + pos);
        const char* type = reinterpret_cast<const char*>(data.data() + pos + 4);
        if (pos + 12u + chunkLen > data.size()) return false;
        const uint8_t* payload = data.data() + pos + 8;

        if (std::memcmp(type, "IHDR", 4) == 0) {
            if (chunkLen != 13) return false;
            width = readBe32(payload);
            height = readBe32(payload + 4);
            bitDepth = payload[8];
            colorType = payload[9];
            const uint8_t comp = payload[10];
            const uint8_t filt = payload[11];
            interlace = payload[12];
            if (width == 0 || height == 0 || width > 4096 || height > 4096) return false;
            if (bitDepth != 8 || comp != 0 || filt != 0 || interlace != 0) return false;
            haveIhdr = true;
        } else if (std::memcmp(type, "PLTE", 4) == 0) {
            palette.assign(payload, payload + chunkLen);
        } else if (std::memcmp(type, "tRNS", 4) == 0) {
            trns.assign(payload, payload + chunkLen);
        } else if (std::memcmp(type, "IDAT", 4) == 0) {
            idat.insert(idat.end(), payload, payload + chunkLen);
        } else if (std::memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12u + chunkLen;
    }

    if (!haveIhdr || idat.empty()) return false;

    uint32_t bpp = 0;
    switch (colorType) {
    case 0: bpp = 1; break;  // Gray
    case 2: bpp = 3; break;  // RGB
    case 3: bpp = 1; break;  // Indexed
    case 4: bpp = 2; break;  // Gray + Alpha
    case 6: bpp = 4; break;  // RGBA
    default: return false;
    }

    const size_t stride = static_cast<size_t>(width) * bpp;
    const size_t expectedRaw = (stride + 1u) * height;
    std::vector<uint8_t> raw;
    if (!inflateZlib(idat.data(), idat.size(), raw, expectedRaw) || raw.size() < expectedRaw) {
        return false;
    }

    std::vector<uint8_t> recon(stride * height, 0u);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* srcRow = raw.data() + static_cast<size_t>(y) * (stride + 1u);
        const uint8_t filter = srcRow[0];
        const uint8_t* in = srcRow + 1;
        uint8_t* cur = recon.data() + static_cast<size_t>(y) * stride;
        const uint8_t* prev = (y > 0) ? (recon.data() + static_cast<size_t>(y - 1) * stride) : nullptr;

        for (size_t i = 0; i < stride; ++i) {
            const uint8_t a = (i >= bpp) ? cur[i - bpp] : 0u;
            const uint8_t b = prev ? prev[i] : 0u;
            const uint8_t c = (prev && i >= bpp) ? prev[i - bpp] : 0u;
            switch (filter) {
            case 0: cur[i] = in[i]; break;
            case 1: cur[i] = static_cast<uint8_t>(in[i] + a); break;
            case 2: cur[i] = static_cast<uint8_t>(in[i] + b); break;
            case 3: cur[i] = static_cast<uint8_t>(in[i] + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
            case 4: cur[i] = static_cast<uint8_t>(in[i] + paethPredictor(a, b, c)); break;
            default: return false;
            }
        }
    }

    outImage.width = width;
    outImage.height = height;
    outImage.rgba.resize(static_cast<size_t>(width) * height * 4u);
    for (size_t p = 0; p < static_cast<size_t>(width) * height; ++p) {
        uint8_t* dst = outImage.rgba.data() + p * 4u;
        const uint8_t* src = recon.data() + p * bpp;
        switch (colorType) {
        case 0:
            dst[0] = dst[1] = dst[2] = src[0];
            dst[3] = 255u;
            break;
        case 2:
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = 255u;
            break;
        case 3: {
            const size_t idx = src[0];
            if (idx * 3u + 2u < palette.size()) {
                dst[0] = palette[idx * 3u + 0];
                dst[1] = palette[idx * 3u + 1];
                dst[2] = palette[idx * 3u + 2];
                dst[3] = (idx < trns.size()) ? trns[idx] : 255u;
            } else {
                dst[0] = dst[1] = dst[2] = 0u;
                dst[3] = 255u;
            }
            break;
        }
        case 4:
            dst[0] = dst[1] = dst[2] = src[0];
            dst[3] = src[1];
            break;
        case 6:
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
            break;
        default:
            return false;
        }
    }
    return true;
}

bool writeStageBoundsMeta(const std::string& path, const StageMapBounds& bounds) {
    if (path.empty() || !bounds.valid()) return false;
    std::error_code ec;
    const fs::path targetPath(path);
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path(), ec);
    }
    const std::string tmpPath = path + ".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::trunc);
        if (!ofs) return false;
        ofs << "version=1\n"
            << "minX=" << bounds.minX << "\n"
            << "maxX=" << bounds.maxX << "\n"
            << "minZ=" << bounds.minZ << "\n"
            << "maxZ=" << bounds.maxZ << "\n"
            << "minY=" << bounds.minY << "\n"
            << "maxY=" << bounds.maxY << "\n";
        if (!ofs.good()) return false;
    }
    fs::rename(tmpPath, targetPath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        return false;
    }
    return true;
}

bool readStageBoundsMeta(const std::string& path, StageMapBounds& outBounds) {
    if (path.empty()) return false;
    std::ifstream ifs(path);
    if (!ifs) return false;
    StageMapBounds b{};
    bool gotMinX = false, gotMaxX = false, gotMinZ = false, gotMaxZ = false;
    std::string line;
    while (std::getline(ifs, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq);
        const std::string v = line.substr(eq + 1);
        char* endPtr = nullptr;
        const float val = std::strtof(v.c_str(), &endPtr);
        if (endPtr == v.c_str() || !std::isfinite(val)) continue;
        if (k == "minX") { b.minX = val; gotMinX = true; }
        else if (k == "maxX") { b.maxX = val; gotMaxX = true; }
        else if (k == "minZ") { b.minZ = val; gotMinZ = true; }
        else if (k == "maxZ") { b.maxZ = val; gotMaxZ = true; }
        else if (k == "minY") { b.minY = val; }
        else if (k == "maxY") { b.maxY = val; }
    }
    if (!gotMinX || !gotMaxX || !gotMinZ || !gotMaxZ || !b.valid()) {
        return false;
    }
    outBounds = b;
    return true;
}

std::vector<std::string> buildCustomMapCandidateStems(const std::string& stageKey,
                                                      uint8_t episodeId) {
    std::vector<std::string> stems;
    auto addUnique = [&](const std::string& s) {
        if (s.empty()) return;
        for (const auto& existing : stems) {
            if (existing == s) return;
        }
        stems.push_back(s);
    };

    // Parse stageKey produced by buildStageKey():
    //   "s<NN>_<cleanScene>_<8-hex-hash>"  or  "s<NN>_<16-hex-hash>"
    std::string stageIdPrefix;  // e.g. "s01"
    std::string stageSlug;      // e.g. "s01_delfino_plaza"
    std::string sceneOnly;      // e.g. "delfino_plaza"

    if (stageKey.size() >= 3 && (stageKey[0] == 's' || stageKey[0] == 'S')) {
        size_t pos = 1;
        while (pos < stageKey.size() && std::isdigit(static_cast<unsigned char>(stageKey[pos]))) {
            ++pos;
        }
        if (pos > 1 && (pos == stageKey.size() || stageKey[pos] == '_')) {
            stageIdPrefix = stageKey.substr(0, pos);
            if (pos < stageKey.size() && stageKey[pos] == '_') {
                const size_t lastUnderscore = stageKey.rfind('_');
                if (lastUnderscore != std::string::npos && lastUnderscore > pos) {
                    const std::string tail = stageKey.substr(lastUnderscore + 1);
                    bool tailIsHex = (tail.size() == 8 || tail.size() == 16);
                    for (char ch : tail) {
                        if (!std::isxdigit(static_cast<unsigned char>(ch))) {
                            tailIsHex = false;
                            break;
                        }
                    }
                    if (tailIsHex) {
                        stageSlug = stageKey.substr(0, lastUnderscore);
                        sceneOnly = stageKey.substr(pos + 1, lastUnderscore - (pos + 1));
                    }
                }
            }
        }
    }

    const bool hasEp = (episodeId != 0xFFu);
    const std::string epSuffix = hasEp ? ("_e" + std::to_string(static_cast<unsigned>(episodeId))) : std::string();

    // Clean human-readable names FIRST (most specific -> general), then collision-hash fallback.
    if (!stageSlug.empty()) {
        if (hasEp) addUnique(stageSlug + epSuffix);
        addUnique(stageSlug);
    }
    if (!stageIdPrefix.empty()) {
        if (hasEp) addUnique(stageIdPrefix + epSuffix);
        addUnique(stageIdPrefix);
    }
    if (!sceneOnly.empty()) {
        if (hasEp) addUnique(sceneOnly + epSuffix);
        addUnique(sceneOnly);
    }
    addUnique(stageKey);
    return stems;
}

bool loadOrBakeStageMap(const std::string& customMapsDir,
                        const std::string& cacheRootDir,
                        const std::string& discHash,
                        const std::string& stageKey,
                        const MapTriangle* tris,
                        size_t count,
                        uint32_t resolution,
                        BakedStageMap& outMap,
                        uint8_t episodeId) {
    if (stageKey.empty()) {
        return false;
    }

    const std::string safeDisc = discHash.empty() ? "unknown" : sanitizeKeyComponent(discHash.c_str(), false);
    const fs::path cacheDir = cacheRootDir.empty() ? fs::path() : (fs::path(cacheRootDir) / safeDisc);
    const fs::path cachedPng = cacheDir.empty() ? fs::path() : (cacheDir / (stageKey + ".png"));
    const fs::path cachedMeta = cacheDir.empty() ? fs::path() : (cacheDir / (stageKey + ".meta"));

    // 1. Check user-supplied illustrated / HD custom map pack first using human-readable filenames,
    //    falling back to the collision-hash-qualified <stageKey>.png.
    if (!customMapsDir.empty()) {
        const std::vector<std::string> stems = buildCustomMapCandidateStems(stageKey, episodeId);
        for (const std::string& stem : stems) {
            const fs::path customPng = fs::path(customMapsDir) / (stem + ".png");
            const fs::path customMeta = fs::path(customMapsDir) / (stem + ".meta");
            RgbaImage customImg;
            if (fs::exists(customPng) && readPngRgba(customPng.string(), customImg)) {
                StageMapBounds bounds{};
                bool haveBounds = false;
                if (fs::exists(customMeta)) {
                    haveBounds = readStageBoundsMeta(customMeta.string(), bounds);
                }
                if (!haveBounds && stem != stageKey) {
                    const fs::path keyMeta = fs::path(customMapsDir) / (stageKey + ".meta");
                    if (fs::exists(keyMeta)) {
                        haveBounds = readStageBoundsMeta(keyMeta.string(), bounds);
                    }
                }
                if (!haveBounds && !cachedMeta.empty() && fs::exists(cachedMeta)) {
                    haveBounds = readStageBoundsMeta(cachedMeta.string(), bounds);
                }
                if (!haveBounds && tris && count > 0) {
                    bounds = computeStageBounds(tris, count);
                    haveBounds = bounds.valid();
                }
                if (!haveBounds) {
                    bounds = StageMapBounds{};
                }
                outMap.stageKey = stageKey;
                outMap.discHash = safeDisc;
                outMap.bounds = bounds;
                outMap.image = std::move(customImg);
                outMap.fromCustomOverride = true;
                outMap.fromCache = false;
                return outMap.valid();
            }
        }
    }

    // 2. Check persistent local cache (<cacheRootDir>/<discHash>/<stageKey>.png + .meta).
    if (!cachedPng.empty() && fs::exists(cachedPng) && fs::exists(cachedMeta)) {
        RgbaImage cachedImg;
        StageMapBounds cachedBounds{};
        if (readStageBoundsMeta(cachedMeta.string(), cachedBounds) &&
            readPngRgba(cachedPng.string(), cachedImg)) {
            outMap.stageKey = stageKey;
            outMap.discHash = safeDisc;
            outMap.bounds = cachedBounds;
            outMap.image = std::move(cachedImg);
            outMap.fromCustomOverride = false;
            outMap.fromCache = true;
            return outMap.valid();
        }
    }

    // 3. Cache miss: bake offline from loaded stage collision triangles and persist to cache.
    if (!tris || count == 0) {
        return false;
    }
    BakedStageMap baked{};
    if (!bakeStageMap(tris, count, resolution > 0 ? resolution : kDefaultMapResolution, baked)) {
        return false;
    }
    baked.stageKey = stageKey;
    baked.discHash = safeDisc;
    baked.fromCustomOverride = false;
    baked.fromCache = false;

    if (!cachedPng.empty() && !cachedMeta.empty()) {
        writePngRgba(cachedPng.string(), baked.image);
        writeStageBoundsMeta(cachedMeta.string(), baked.bounds);
    }

    outMap = std::move(baked);
    return outMap.valid();
}

void StageMapStore::setDirectories(const std::string& customMapsDir, const std::string& cacheRootDir) {
    std::lock_guard<std::mutex> lock(mutex_);
    customMapsDir_ = customMapsDir;
    cacheRootDir_ = cacheRootDir;
}

std::string StageMapStore::customMapsDir() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return customMapsDir_;
}

std::string StageMapStore::cacheRootDir() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cacheRootDir_;
}

bool StageMapStore::hasStage(const std::string& discHash, const std::string& stageKey) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_.valid() && active_.stageKey == stageKey &&
           (discHash.empty() || active_.discHash == sanitizeKeyComponent(discHash.c_str(), false) ||
            active_.discHash == discHash);
}

void StageMapStore::setActiveMap(const BakedStageMap& map) {
    std::lock_guard<std::mutex> lock(mutex_);
    active_ = map;
    ++generation_;
}

void StageMapStore::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    active_ = BakedStageMap{};
    ++generation_;
}

bool StageMapStore::getActiveMap(BakedStageMap& outMap) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_.valid()) return false;
    outMap = active_;
    return true;
}

bool StageMapStore::getActiveBounds(StageMapBounds& outBounds) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_.valid()) return false;
    outBounds = active_.bounds;
    return true;
}

uint64_t StageMapStore::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

StageMapStore& globalStageMapStore() {
    static StageMapStore instance;
    return instance;
}

}  // namespace eclipse_ds
