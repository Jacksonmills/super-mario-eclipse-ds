#include "eclipse_ds/disc_assets.h"

#include <algorithm>
#include <cstring>

namespace eclipse_ds {

namespace {

inline uint16_t readBe16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

inline uint32_t readBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline void decodeRgb565(uint16_t v, uint8_t* o) {
    o[0] = static_cast<uint8_t>(((v >> 11) & 31u) * 255u / 31u);
    o[1] = static_cast<uint8_t>(((v >> 5) & 63u) * 255u / 63u);
    o[2] = static_cast<uint8_t>((v & 31u) * 255u / 31u);
    o[3] = 255u;
}

inline void decodeRgb5a3(uint16_t v, uint8_t* o) {
    if (v & 0x8000u) {
        o[0] = static_cast<uint8_t>(((v >> 10) & 31u) * 255u / 31u);
        o[1] = static_cast<uint8_t>(((v >> 5) & 31u) * 255u / 31u);
        o[2] = static_cast<uint8_t>((v & 31u) * 255u / 31u);
        o[3] = 255u;
    } else {
        o[0] = static_cast<uint8_t>(((v >> 8) & 15u) * 17u);
        o[1] = static_cast<uint8_t>(((v >> 4) & 15u) * 17u);
        o[2] = static_cast<uint8_t>((v & 15u) * 17u);
        o[3] = static_cast<uint8_t>(((v >> 12) & 7u) * 255u / 7u);
    }
}

inline void decodeIa8(uint16_t v, uint8_t* o) {
    const uint8_t intensity = static_cast<uint8_t>(v & 0xFFu);
    o[0] = intensity;
    o[1] = intensity;
    o[2] = intensity;
    o[3] = static_cast<uint8_t>(v >> 8);
}

inline void decodePalette(const uint8_t* tlut, size_t tlutBytes, uint32_t tlutFmt, uint32_t idx, uint8_t* o) {
    if (!tlut || static_cast<size_t>(idx) * 2u + 2u > tlutBytes) {
        o[0] = o[1] = o[2] = 0;
        o[3] = 0;
        return;
    }
    const uint16_t v = readBe16(tlut + idx * 2u);
    if (tlutFmt == 0) {
        decodeIa8(v, o);
    } else if (tlutFmt == 1) {
        decodeRgb565(v, o);
    } else {
        decodeRgb5a3(v, o);
    }
}

inline void putPixel(uint8_t* out, uint32_t w, uint32_t h, uint32_t x, uint32_t y, const uint8_t* rgba) {
    if (x < w && y < h) {
        std::memcpy(out + (static_cast<size_t>(y) * w + x) * 4u, rgba, 4u);
    }
}

// Host-endian ResTIMG header matching JSystem/ResTIMG.hpp (0x20 bytes).
struct HostResTimg {
    uint8_t format;
    uint8_t alphaEnabled;
    uint16_t width;
    uint16_t height;
    uint8_t wrapS;
    uint8_t wrapT;
    uint8_t isIndexTexture;
    uint8_t colorFormat;
    uint16_t numColors;
    uint32_t paletteOffset;
    uint8_t mipmapEnabled;
    uint8_t doEdgeLod;
    uint8_t biasClamp;
    uint8_t maxAnisotropy;
    uint8_t minFilter;
    uint8_t magFilter;
    int8_t minLod;
    int8_t maxLod;
    uint8_t mipmapCount;
    uint8_t convertedMark;
    int16_t lodBias;
    uint32_t imageDataOffset;
};

static_assert(sizeof(HostResTimg) == 0x20, "ResTIMG header must be 32 bytes");

}  // namespace

bool decodeGcTexture(const uint8_t* src,
                     size_t srcBytes,
                     uint32_t fmt,
                     uint32_t width,
                     uint32_t height,
                     const uint8_t* tlut,
                     size_t tlutBytes,
                     uint32_t tlutFmt,
                     uint8_t* outRgba) {
    if (!src || !outRgba || width == 0 || height == 0 || width > 2048 || height > 2048) {
        return false;
    }

    static constexpr uint8_t kTileW[16] = {8, 8, 8, 4, 4, 4, 4, 0, 8, 8, 4, 0, 0, 0, 8, 0};
    static constexpr uint8_t kTileH[16] = {8, 4, 4, 4, 4, 4, 4, 0, 8, 4, 4, 0, 0, 0, 8, 0};
    static constexpr uint8_t kTileBytes[16] = {32, 32, 32, 32, 32, 32, 64, 0, 32, 32, 32, 0, 0, 0, 32, 0};

    fmt &= 15u;
    const uint32_t tw = kTileW[fmt];
    const uint32_t th = kTileH[fmt];
    const uint32_t tb = kTileBytes[fmt];
    if (tw == 0 || th == 0 || tb == 0) {
        return false;
    }

    const uint32_t cols = (width + tw - 1u) / tw;
    const uint32_t rows = (height + th - 1u) / th;
    const size_t required = static_cast<size_t>(cols) * rows * tb;
    if (srcBytes < required) {
        return false;
    }

    const uint8_t* p = src;
    for (uint32_t ty = 0; ty < rows; ++ty) {
        for (uint32_t tx = 0; tx < cols; ++tx) {
            const uint32_t x0 = tx * tw;
            const uint32_t y0 = ty * th;
            uint8_t c[4] = {};

            switch (fmt) {
            case GcTexFmt::I4:
                for (uint32_t i = 0; i < 64u; ++i) {
                    const uint8_t byte = p[i >> 1];
                    const uint8_t v = (i & 1u) ? (byte & 15u) : (byte >> 4);
                    const uint8_t val = static_cast<uint8_t>(v * 17u);
                    c[0] = c[1] = c[2] = c[3] = val;
                    putPixel(outRgba, width, height, x0 + (i & 7u), y0 + (i >> 3), c);
                }
                break;

            case GcTexFmt::I8:
                for (uint32_t i = 0; i < 32u; ++i) {
                    c[0] = c[1] = c[2] = c[3] = p[i];
                    putPixel(outRgba, width, height, x0 + (i & 7u), y0 + (i >> 3), c);
                }
                break;

            case GcTexFmt::IA4:
                for (uint32_t i = 0; i < 32u; ++i) {
                    c[0] = c[1] = c[2] = static_cast<uint8_t>((p[i] & 15u) * 17u);
                    c[3] = static_cast<uint8_t>((p[i] >> 4) * 17u);
                    putPixel(outRgba, width, height, x0 + (i & 7u), y0 + (i >> 3), c);
                }
                break;

            case GcTexFmt::IA8:
                for (uint32_t i = 0; i < 16u; ++i) {
                    decodeIa8(readBe16(p + i * 2u), c);
                    putPixel(outRgba, width, height, x0 + (i & 3u), y0 + (i >> 2), c);
                }
                break;

            case GcTexFmt::RGB565:
                for (uint32_t i = 0; i < 16u; ++i) {
                    decodeRgb565(readBe16(p + i * 2u), c);
                    putPixel(outRgba, width, height, x0 + (i & 3u), y0 + (i >> 2), c);
                }
                break;

            case GcTexFmt::RGB5A3:
                for (uint32_t i = 0; i < 16u; ++i) {
                    decodeRgb5a3(readBe16(p + i * 2u), c);
                    putPixel(outRgba, width, height, x0 + (i & 3u), y0 + (i >> 2), c);
                }
                break;

            case GcTexFmt::RGBA8:
                for (uint32_t i = 0; i < 16u; ++i) {
                    c[3] = p[i * 2u + 0u];
                    c[0] = p[i * 2u + 1u];
                    c[1] = p[32u + i * 2u + 0u];
                    c[2] = p[32u + i * 2u + 1u];
                    putPixel(outRgba, width, height, x0 + (i & 3u), y0 + (i >> 2), c);
                }
                break;

            case GcTexFmt::C4:
                for (uint32_t i = 0; i < 64u; ++i) {
                    const uint8_t byte = p[i >> 1];
                    const uint32_t idx = (i & 1u) ? (byte & 15u) : (byte >> 4);
                    decodePalette(tlut, tlutBytes, tlutFmt, idx, c);
                    putPixel(outRgba, width, height, x0 + (i & 7u), y0 + (i >> 3), c);
                }
                break;

            case GcTexFmt::C8:
                for (uint32_t i = 0; i < 32u; ++i) {
                    decodePalette(tlut, tlutBytes, tlutFmt, p[i], c);
                    putPixel(outRgba, width, height, x0 + (i & 7u), y0 + (i >> 3), c);
                }
                break;

            case GcTexFmt::C14X2:
                for (uint32_t i = 0; i < 16u; ++i) {
                    const uint32_t idx = readBe16(p + i * 2u) & 0x3FFFu;
                    decodePalette(tlut, tlutBytes, tlutFmt, idx, c);
                    putPixel(outRgba, width, height, x0 + (i & 3u), y0 + (i >> 2), c);
                }
                break;

            case GcTexFmt::CMPR:
                for (uint32_t sub = 0; sub < 4u; ++sub) {
                    const uint8_t* blk = p + sub * 8u;
                    const uint32_t sx = x0 + (sub & 1u) * 4u;
                    const uint32_t sy = y0 + (sub >> 1) * 4u;
                    const uint16_t c0 = readBe16(blk + 0u);
                    const uint16_t c1 = readBe16(blk + 2u);
                    uint8_t pal[4][4] = {};
                    decodeRgb565(c0, pal[0]);
                    decodeRgb565(c1, pal[1]);
                    if (c0 > c1) {
                        for (int k = 0; k < 3; ++k) {
                            pal[2][k] = static_cast<uint8_t>((2u * pal[0][k] + pal[1][k]) / 3u);
                            pal[3][k] = static_cast<uint8_t>((pal[0][k] + 2u * pal[1][k]) / 3u);
                        }
                        pal[2][3] = 255u;
                        pal[3][3] = 255u;
                    } else {
                        for (int k = 0; k < 3; ++k) {
                            pal[2][k] = static_cast<uint8_t>((pal[0][k] + pal[1][k]) / 2u);
                            pal[3][k] = 0u;
                        }
                        pal[2][3] = 255u;
                        pal[3][3] = 0u;
                    }
                    const uint32_t bits = readBe32(blk + 4u);
                    for (uint32_t py = 0; py < 4u; ++py) {
                        for (uint32_t px = 0; px < 4u; ++px) {
                            const uint32_t shift = 30u - (py * 4u + px) * 2u;
                            const uint32_t idx = (bits >> shift) & 3u;
                            putPixel(outRgba, width, height, sx + px, sy + py, pal[idx]);
                        }
                    }
                }
                break;

            default:
                return false;
            }

            p += tb;
        }
    }

    return true;
}

bool decodeResTimg(const void* resTimgPtr, size_t maxBytes, RgbaImage& outImage) {
    if (!resTimgPtr || maxBytes < sizeof(HostResTimg)) {
        return false;
    }
    const auto* base = static_cast<const uint8_t*>(resTimgPtr);
    HostResTimg hdr{};
    std::memcpy(&hdr, base, sizeof(hdr));

    // Handle either host-endian (converted by sms-port endian layer) or raw big-endian headers.
    uint16_t width = hdr.width;
    uint16_t height = hdr.height;
    uint16_t numColors = hdr.numColors;
    uint32_t paletteOffset = hdr.paletteOffset;
    uint32_t imageOffset = hdr.imageDataOffset;

    if (hdr.convertedMark == 0 && (width == 0 || width > 2048 || height == 0 || height > 2048 ||
                                   imageOffset > maxBytes)) {
        width = readBe16(base + 0x02);
        height = readBe16(base + 0x04);
        numColors = readBe16(base + 0x0A);
        paletteOffset = readBe32(base + 0x0C);
        imageOffset = readBe32(base + 0x1C);
    }

    if (width == 0 || height == 0 || width > 1024 || height > 1024 || imageOffset >= maxBytes) {
        return false;
    }

    const uint8_t* tlut = nullptr;
    size_t tlutBytes = 0;
    if (hdr.isIndexTexture && paletteOffset < maxBytes && numColors > 0) {
        tlut = base + paletteOffset;
        tlutBytes = std::min(static_cast<size_t>(numColors) * 2u, maxBytes - paletteOffset);
    }

    RgbaImage decoded;
    decoded.width = width;
    decoded.height = height;
    decoded.rgba.resize(static_cast<size_t>(width) * height * 4u, 0u);
    if (!decodeGcTexture(base + imageOffset, maxBytes - imageOffset, hdr.format, width, height,
                         tlut, tlutBytes, hdr.colorFormat, decoded.rgba.data())) {
        return false;
    }

    outImage = std::move(decoded);
    return true;
}

void DiscAssetStore::setIcon(DiscIconId id, const RgbaImage& image) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(DiscIconId::Count) || !image.valid()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    icons_[idx] = image;
    ++generation_;
}

bool DiscAssetStore::hasIcon(DiscIconId id) const {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(DiscIconId::Count)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    return icons_[idx].valid();
}

bool DiscAssetStore::getIcon(DiscIconId id, RgbaImage& outImage) const {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= static_cast<size_t>(DiscIconId::Count)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!icons_[idx].valid()) {
        return false;
    }
    outImage = icons_[idx];
    return true;
}

void DiscAssetStore::setFontAtlas(const DiscFontAtlas& font) {
    if (!font.valid()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    font_ = font;
    ++generation_;
}

bool DiscAssetStore::hasFontAtlas() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return font_.valid();
}

bool DiscAssetStore::getFontAtlas(DiscFontAtlas& outFont) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!font_.valid()) {
        return false;
    }
    outFont = font_;
    return true;
}

uint64_t DiscAssetStore::generation() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_;
}

DiscAssetStore& globalDiscAssets() {
    static DiscAssetStore store;
    return store;
}

}  // namespace eclipse_ds
