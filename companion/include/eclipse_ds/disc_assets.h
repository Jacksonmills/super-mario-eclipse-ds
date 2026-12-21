#ifndef ECLIPSE_DS_DISC_ASSETS_H
#define ECLIPSE_DS_DISC_ASSETS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace eclipse_ds {

// Standard GameCube GX texture formats used in Sunshine/Eclipse BTI and BFN assets.
namespace GcTexFmt {
inline constexpr uint32_t I4 = 0x0;
inline constexpr uint32_t I8 = 0x1;
inline constexpr uint32_t IA4 = 0x2;
inline constexpr uint32_t IA8 = 0x3;
inline constexpr uint32_t RGB565 = 0x4;
inline constexpr uint32_t RGB5A3 = 0x5;
inline constexpr uint32_t RGBA8 = 0x6;
inline constexpr uint32_t C4 = 0x8;
inline constexpr uint32_t C8 = 0x9;
inline constexpr uint32_t C14X2 = 0xA;
inline constexpr uint32_t CMPR = 0xE;
}  // namespace GcTexFmt

enum class DiscIconId : uint8_t {
    Shine = 0,
    BlueCoin = 1,
    Coin = 2,
    BrushStroke = 3,
    CharMario = 4,
    CharLuigi = 5,
    CharPiantissimo = 6,
    CharShadowMario = 7,
    Cursor = 8,
    CrossX = 9,
    Slash = 10,
    Digit0 = 11,
    Digit1 = 12,
    Digit2 = 13,
    Digit3 = 14,
    Digit4 = 15,
    Digit5 = 16,
    Digit6 = 17,
    Digit7 = 18,
    Digit8 = 19,
    Digit9 = 20,
    NozzleSpray = 21,
    NozzleHover = 22,
    NozzleRocket = 23,
    NozzleTurbo = 24,
    NozzleYoshi = 25,
    AbilityBalloon = 26,
    AbilityBrush = 27,
    RedCoin = 28,
    Count = 29,
};

struct RgbaImage {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;

    bool valid() const {
        return width > 0 && height > 0 && rgba.size() == static_cast<size_t>(width) * height * 4u;
    }
};

struct FontGlyphMetrics {
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
    float leftBearing = 0.0f;
    float advance = 0.0f;
    bool valid = false;
};

struct DiscFontAtlas {
    RgbaImage atlas;
    float cellWidth = 0.0f;
    float cellHeight = 0.0f;
    float ascent = 0.0f;
    float lineHeight = 0.0f;
    // Covers printable ASCII 0x20..0x7E (95 entries).
    std::array<FontGlyphMetrics, 95> glyphs{};

    bool valid() const { return atlas.valid() && cellWidth > 0.0f && cellHeight > 0.0f; }
};

// Decodes a tiled GameCube texture into tightly-packed RGBA8 (w * h * 4 bytes, top-to-bottom).
bool decodeGcTexture(const uint8_t* src,
                     size_t srcBytes,
                     uint32_t fmt,
                     uint32_t width,
                     uint32_t height,
                     const uint8_t* tlut,
                     size_t tlutBytes,
                     uint32_t tlutFmt,
                     uint8_t* outRgba);

// Decodes a host-endian ResTIMG header + trailing GC image/palette bytes (as returned by JKRGetResource).
bool decodeResTimg(const void* resTimgPtr, size_t maxBytes, RgbaImage& outImage);

// Thread-safe store of runtime-extracted disc UI art & system font (zero committed assets).
class DiscAssetStore {
public:
    void setIcon(DiscIconId id, const RgbaImage& image);
    bool hasIcon(DiscIconId id) const;
    bool getIcon(DiscIconId id, RgbaImage& outImage) const;

    void setFontAtlas(const DiscFontAtlas& font);
    bool hasFontAtlas() const;
    bool getFontAtlas(DiscFontAtlas& outFont) const;

    uint64_t generation() const;

private:
    mutable std::mutex mutex_;
    std::array<RgbaImage, static_cast<size_t>(DiscIconId::Count)> icons_{};
    DiscFontAtlas font_{};
    uint64_t generation_ = 0;
};

DiscAssetStore& globalDiscAssets();

}  // namespace eclipse_ds

#endif  // ECLIPSE_DS_DISC_ASSETS_H
