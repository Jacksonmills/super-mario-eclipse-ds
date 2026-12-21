#include "eclipse_ds/renderer.h"
#include "eclipse_ds/character_meta.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace eclipse_ds {

namespace {

// Minimal GL 3.3 Core / GLES 3.1 constants & function pointer types (zero external GL headers needed).
using GLenum = unsigned int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLint = int;
using GLsizei = int;
using GLuint = unsigned int;
using GLfloat = float;
using GLsizeiptr = std::ptrdiff_t;
using GLchar = char;

constexpr GLenum kGL_FALSE = 0;
constexpr GLenum kGL_TRIANGLES = 0x0004;
constexpr GLenum kGL_SRC_ALPHA = 0x0302;
constexpr GLenum kGL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr GLenum kGL_BLEND = 0x0BE2;
constexpr GLenum kGL_DEPTH_TEST = 0x0B71;
constexpr GLenum kGL_SCISSOR_TEST = 0x0C11;
constexpr GLenum kGL_CULL_FACE = 0x0B44;
constexpr GLenum kGL_TEXTURE_2D = 0x0DE1;
constexpr GLenum kGL_UNSIGNED_BYTE = 0x1401;
constexpr GLenum kGL_FLOAT = 0x1406;
constexpr GLenum kGL_RGBA = 0x1908;
constexpr GLenum kGL_LINEAR = 0x2601;
constexpr GLenum kGL_TEXTURE_MAG_FILTER = 0x2800;
constexpr GLenum kGL_TEXTURE_MIN_FILTER = 0x2801;
constexpr GLenum kGL_TEXTURE_WRAP_S = 0x2802;
constexpr GLenum kGL_TEXTURE_WRAP_T = 0x2803;
constexpr GLenum kGL_CLAMP_TO_EDGE = 0x812F;
constexpr GLenum kGL_TEXTURE0 = 0x84C0;
constexpr GLenum kGL_ARRAY_BUFFER = 0x8892;
constexpr GLenum kGL_DYNAMIC_DRAW = 0x88E8;
constexpr GLenum kGL_FRAGMENT_SHADER = 0x8B30;
constexpr GLenum kGL_VERTEX_SHADER = 0x8B31;
constexpr GLenum kGL_COMPILE_STATUS = 0x8B81;
constexpr GLenum kGL_LINK_STATUS = 0x8B82;
constexpr GLbitfield kGL_COLOR_BUFFER_BIT = 0x00004000;

struct GlProcs {
    void (*Viewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
    void (*Scissor)(GLint, GLint, GLsizei, GLsizei) = nullptr;
    void (*ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat) = nullptr;
    void (*Clear)(GLbitfield) = nullptr;
    void (*Enable)(GLenum) = nullptr;
    void (*Disable)(GLenum) = nullptr;
    void (*BlendFunc)(GLenum, GLenum) = nullptr;
    GLuint (*CreateShader)(GLenum) = nullptr;
    void (*ShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*) = nullptr;
    void (*CompileShader)(GLuint) = nullptr;
    void (*GetShaderiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*GetShaderInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
    void (*DeleteShader)(GLuint) = nullptr;
    GLuint (*CreateProgram)(void) = nullptr;
    void (*AttachShader)(GLuint, GLuint) = nullptr;
    void (*LinkProgram)(GLuint) = nullptr;
    void (*GetProgramiv)(GLuint, GLenum, GLint*) = nullptr;
    void (*GetProgramInfoLog)(GLuint, GLsizei, GLsizei*, GLchar*) = nullptr;
    void (*UseProgram)(GLuint) = nullptr;
    void (*DeleteProgram)(GLuint) = nullptr;
    GLint (*GetUniformLocation)(GLuint, const GLchar*) = nullptr;
    void (*Uniform2f)(GLint, GLfloat, GLfloat) = nullptr;
    void (*Uniform1i)(GLint, GLint) = nullptr;
    void (*GenVertexArrays)(GLsizei, GLuint*) = nullptr;
    void (*BindVertexArray)(GLuint) = nullptr;
    void (*DeleteVertexArrays)(GLsizei, const GLuint*) = nullptr;
    void (*GenBuffers)(GLsizei, GLuint*) = nullptr;
    void (*BindBuffer)(GLenum, GLuint) = nullptr;
    void (*BufferData)(GLenum, GLsizeiptr, const void*, GLenum) = nullptr;
    void (*DeleteBuffers)(GLsizei, const GLuint*) = nullptr;
    void (*EnableVertexAttribArray)(GLuint) = nullptr;
    void (*VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*) = nullptr;
    void (*GenTextures)(GLsizei, GLuint*) = nullptr;
    void (*BindTexture)(GLenum, GLuint) = nullptr;
    void (*TexParameteri)(GLenum, GLenum, GLint) = nullptr;
    void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) = nullptr;
    void (*ActiveTexture)(GLenum) = nullptr;
    void (*DeleteTextures)(GLsizei, const GLuint*) = nullptr;
    void (*DrawArrays)(GLenum, GLint, GLsizei) = nullptr;
};

template <typename Fn>
bool loadProc(GlGetProcFn getProc, const char* name, Fn& out) {
    out = reinterpret_cast<Fn>(getProc(name));
    return out != nullptr;
}

struct Color {
    float r, g, b, a;
};

constexpr Color rgbaHex(uint32_t hex, float a = 1.0f) {
    return {
        static_cast<float>((hex >> 16) & 0xFFu) / 255.0f,
        static_cast<float>((hex >> 8) & 0xFFu) / 255.0f,
        static_cast<float>(hex & 0xFFu) / 255.0f,
        a,
    };
}

// Eclipse Twilight / OLED-Dark Palette
constexpr Color kBgOled = rgbaHex(0x060811, 1.0f);
constexpr Color kPanelBg = rgbaHex(0x101628, 0.96f);
constexpr Color kPanelCard = rgbaHex(0x161E36, 0.96f);
constexpr Color kPanelBorder = rgbaHex(0x2B3863, 0.95f);
constexpr Color kTabBg = rgbaHex(0x0C1020, 0.98f);
constexpr Color kTabActiveBg = rgbaHex(0x222D54, 1.0f);
constexpr Color kEclipseGold = rgbaHex(0xF8C64A, 1.0f);
constexpr Color kEclipseAmber = rgbaHex(0xF29F3D, 1.0f);
constexpr Color kFluddCyan = rgbaHex(0x36D7FF, 1.0f);
constexpr Color kBlueCoinTint = rgbaHex(0x4DA3FF, 1.0f);
constexpr Color kRedCoinTint = rgbaHex(0xF2545B, 1.0f);
constexpr Color kHealthGreen = rgbaHex(0x4EE085, 1.0f);
constexpr Color kHealthLow = rgbaHex(0xFF4D5A, 1.0f);
constexpr Color kShadowPurple = rgbaHex(0xA66BFF, 1.0f);
constexpr Color kTextPrimary = rgbaHex(0xF1F5FF, 1.0f);
constexpr Color kTextMuted = rgbaHex(0x9AA9CC, 0.92f);
constexpr Color kTrackBg = rgbaHex(0x0A0E1B, 1.0f);

struct Vertex {
    float x, y;
    float u, v;
    float r, g, b, a;
};

// Compact 5x7 geometric fallback bitmap font used ONLY before the disc's gpSystemFont mounts.
// Zero copyrighted assets — basic geometric glyphs for ASCII digits/uppercase/punctuation.
uint8_t fallbackGlyphRow(char ch, int row) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    struct Entry {
        char ch;
        uint8_t rows[7];
    };
    static constexpr Entry kTable[] = {
        {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
        {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'2', {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F}},
        {'3', {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E}},
        {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
        {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
        {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
        {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
        {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
        {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
        {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
        {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
        {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
        {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
        {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
        {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
        {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
        {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
        {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
        {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
        {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
        {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
        {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
        {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
        {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
        {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
        {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
        {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
        {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
        {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
        {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
        {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
        {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
        {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
        {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
        {':', {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}},
        {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
        {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
        {'%', {0x19, 0x1A, 0x02, 0x04, 0x08, 0x0B, 0x13}},
        {'(', {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}},
        {')', {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}},
        {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
        {'\'', {0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00}},
        {'|', {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    };
    if (row < 0 || row >= 7) return 0;
    for (const auto& entry : kTable) {
        if (entry.ch == c) {
            return entry.rows[row];
        }
    }
    return 0;
}

const char* phaseLabel(GamePhase phase) {
    switch (phase) {
    case GamePhase::Boot:
        return "BOOTING ECLIPSE";
    case GamePhase::Title:
        return "TITLE SCREEN";
    case GamePhase::FileSelect:
        return "SELECT SAVE FILE";
    case GamePhase::EpisodeSelect:
        return "EPISODE SELECT";
    case GamePhase::InStage:
        return "IN STAGE";
    case GamePhase::Pause:
        return "PAUSED";
    case GamePhase::Cutscene:
        return "CUTSCENE";
    case GamePhase::Loading:
        return "LOADING";
    }
    return "ECLIPSE DS";
}

Rect computeContentCard(const CompanionLayout& layout) {
    const float pad = std::max(8.0f, 12.0f * layout.uiScale);
    return Rect{
        layout.content.x + pad,
        layout.content.y + pad * 0.5f,
        std::max(16.0f, layout.content.w - 2.0f * pad),
        std::max(16.0f, layout.content.h - pad),
    };
}

Color trackerRegionAccent(TrackerRegionId region) {
    switch (region) {
    case TrackerRegionId::IsleDelfino:
        return kEclipseGold;
    case TrackerRegionId::TransitAreas:
        return kFluddCyan;
    case TrackerRegionId::DaisyCruiser:
        return kShadowPurple;
    case TrackerRegionId::PeachsCastle:
        return kEclipseAmber;
    case TrackerRegionId::Count:
        break;
    }
    return kEclipseGold;
}

}  // namespace

struct CompanionRenderer::Impl {
    GlProcs gl{};
    bool initialized = false;

    GLuint program = 0;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLint locScreenSize = -1;
    GLint locTex = -1;
    GLuint whiteTex = 0;

    std::array<GLuint, static_cast<size_t>(DiscIconId::Count)> iconTex{};
    std::array<GLuint, kQuickDeckSaveSlots> slotThumbTex{};
    std::array<bool, kQuickDeckSaveSlots> slotHasThumb{};
    uint64_t uploadedSlotGen = 0;
    GLuint fontTex = 0;
    DiscFontAtlas fontMetrics{};
    bool hasFont = false;
    uint64_t uploadedAssetGen = 0;

    GLuint mapTex = 0;
    StageMapBounds mapBounds{};
    bool hasMapTex = false;
    bool mapFromCustom = false;
    uint64_t uploadedMapGen = 0;

    int surfaceWidth = 0;
    int surfaceHeight = 0;

    GLuint currentTex = 0;
    std::vector<Vertex> batch;

    GLuint compileShader(GLenum type, const char* src) {
        GLuint s = gl.CreateShader(type);
        gl.ShaderSource(s, 1, &src, nullptr);
        gl.CompileShader(s);
        GLint ok = 0;
        gl.GetShaderiv(s, kGL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512] = {};
            gl.GetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::fprintf(stderr, "[eclipse-ds] shader compile failed: %s\n", log);
            gl.DeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint uploadRgbaTexture(GLuint existing, uint32_t w, uint32_t h, const uint8_t* rgba) {
        GLuint tex = existing;
        if (tex == 0) {
            gl.GenTextures(1, &tex);
        }
        gl.BindTexture(kGL_TEXTURE_2D, tex);
        gl.TexParameteri(kGL_TEXTURE_2D, kGL_TEXTURE_MIN_FILTER, static_cast<GLint>(kGL_LINEAR));
        gl.TexParameteri(kGL_TEXTURE_2D, kGL_TEXTURE_MAG_FILTER, static_cast<GLint>(kGL_LINEAR));
        gl.TexParameteri(kGL_TEXTURE_2D, kGL_TEXTURE_WRAP_S, static_cast<GLint>(kGL_CLAMP_TO_EDGE));
        gl.TexParameteri(kGL_TEXTURE_2D, kGL_TEXTURE_WRAP_T, static_cast<GLint>(kGL_CLAMP_TO_EDGE));
        gl.TexImage2D(kGL_TEXTURE_2D, 0, static_cast<GLint>(kGL_RGBA),
                      static_cast<GLsizei>(w), static_cast<GLsizei>(h), 0,
                      kGL_RGBA, kGL_UNSIGNED_BYTE, rgba);
        return tex;
    }

    void syncDiscAssets(const DiscAssetStore& assets) {
        const uint64_t gen = assets.generation();
        if (gen == uploadedAssetGen) {
            return;
        }
        for (size_t i = 0; i < static_cast<size_t>(DiscIconId::Count); ++i) {
            RgbaImage img;
            if (assets.getIcon(static_cast<DiscIconId>(i), img)) {
                iconTex[i] = uploadRgbaTexture(iconTex[i], img.width, img.height, img.rgba.data());
            }
        }
        DiscFontAtlas font;
        if (assets.getFontAtlas(font)) {
            fontTex = uploadRgbaTexture(fontTex, font.atlas.width, font.atlas.height, font.atlas.rgba.data());
            fontMetrics = std::move(font);
            hasFont = true;
        }
        uploadedAssetGen = gen;
    }

    void syncSlotThumbnails(const QuickDeckSlotStore& slots) {
        const uint64_t gen = slots.generation();
        if (gen == uploadedSlotGen) {
            return;
        }
        for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
            QuickDeckSlotInfo info;
            const bool occupied = slots.getSlot(i, info);
            if (occupied && info.thumbnail.valid()) {
                slotThumbTex[static_cast<size_t>(i)] = uploadRgbaTexture(
                    slotThumbTex[static_cast<size_t>(i)],
                    info.thumbnail.width,
                    info.thumbnail.height,
                    info.thumbnail.rgba.data());
                slotHasThumb[static_cast<size_t>(i)] = true;
            } else {
                slotHasThumb[static_cast<size_t>(i)] = false;
            }
        }
        uploadedSlotGen = gen;
    }

    void syncStageMap(const StageMapStore& store) {
        const uint64_t gen = store.generation();
        if (gen == uploadedMapGen) {
            return;
        }
        BakedStageMap map;
        if (store.getActiveMap(map) && map.valid()) {
            mapTex = uploadRgbaTexture(mapTex, map.image.width, map.image.height, map.image.rgba.data());
            mapBounds = map.bounds;
            hasMapTex = (mapTex != 0);
            mapFromCustom = map.fromCustomOverride;
        } else {
            hasMapTex = false;
            mapFromCustom = false;
        }
        uploadedMapGen = gen;
    }

    void pushTri(float x0, float y0, float u0, float v0,
                 float x1, float y1, float u1, float v1,
                 float x2, float y2, float u2, float v2,
                 Color c) {
        if (c.a <= 0.0f) return;
        const Vertex v[3] = {
            {x0, y0, u0, v0, c.r, c.g, c.b, c.a},
            {x1, y1, u1, v1, c.r, c.g, c.b, c.a},
            {x2, y2, u2, v2, c.r, c.g, c.b, c.a},
        };
        batch.insert(batch.end(), v, v + 3);
    }

    void pushQuadPoints(float x0, float y0, float u0, float v0,
                        float x1, float y1, float u1, float v1,
                        float x2, float y2, float u2, float v2,
                        float x3, float y3, float u3, float v3,
                        Color c) {
        pushTri(x0, y0, u0, v0, x1, y1, u1, v1, x2, y2, u2, v2, c);
        pushTri(x0, y0, u0, v0, x2, y2, u2, v2, x3, y3, u3, v3, c);
    }

    void drawDiamond(float cx, float cy, float radius, Color fill, Color outline) {
        setTexture(whiteTex);
        const float outer = radius + 1.5f;
        pushQuadPoints(cx, cy - outer, 0, 0,
                       cx + outer, cy, 1, 0,
                       cx, cy + outer, 1, 1,
                       cx - outer, cy, 0, 1,
                       outline);
        pushQuadPoints(cx, cy - radius, 0, 0,
                       cx + radius, cy, 1, 0,
                       cx, cy + radius, 1, 1,
                       cx - radius, cy, 0, 1,
                       fill);
    }

    void drawPlayerArrow(float cx, float cy, float dx, float dy, float len, Color fill, Color outline) {
        setTexture(whiteTex);
        const float px = -dy;
        const float py = dx;
        for (int pass = 0; pass < 2; ++pass) {
            const float s = (pass == 0) ? 1.38f : 1.0f;
            const Color col = (pass == 0) ? outline : fill;
            const float tx = cx + dx * len * 0.65f * s;
            const float ty = cy + dy * len * 0.65f * s;
            const float nx = cx - dx * len * 0.18f * s;
            const float ny = cy - dy * len * 0.18f * s;
            const float lx = cx - dx * len * 0.50f * s + px * len * 0.50f * s;
            const float ly = cy - dy * len * 0.50f * s + py * len * 0.50f * s;
            const float rx = cx - dx * len * 0.50f * s - px * len * 0.50f * s;
            const float ry = cy - dy * len * 0.50f * s - py * len * 0.50f * s;
            pushTri(tx, ty, 0, 0, lx, ly, 0, 0, nx, ny, 0, 0, col);
            pushTri(tx, ty, 0, 0, nx, ny, 0, 0, rx, ry, 0, 0, col);
        }
    }

    void beginScissorRect(const Rect& r) {
        flush();
        if (!gl.Scissor || surfaceHeight <= 0) return;
        const int sx = std::max(0, static_cast<int>(std::floor(r.x)));
        const int syTop = std::max(0, static_cast<int>(std::floor(r.y)));
        const int sw = std::max(0, static_cast<int>(std::ceil(r.w)));
        const int sh = std::max(0, static_cast<int>(std::ceil(r.h)));
        const int syGl = std::max(0, surfaceHeight - (syTop + sh));
        gl.Enable(kGL_SCISSOR_TEST);
        gl.Scissor(sx, syGl, sw, sh);
    }

    void endScissorRect() {
        flush();
        gl.Disable(kGL_SCISSOR_TEST);
    }

    void drawInteractiveMapTab(const CompanionLayout& layout,
                               const CompanionSnapshot& snap,
                               const MapCameraState& cam) {
        const StageMapBounds bounds = hasMapTex ? mapBounds : StageMapBounds{};
        const MapRenderModel model = buildMapRenderModel(snap, cam, bounds, layout.content, layout.uiScale);
        const MapTabLayout& ml = model.layout;
        const float border = std::max(1.0f, 1.5f * layout.uiScale);

        // --- Compact Map Header Bar ---
        fillRect(ml.headerBar, kPanelCard);
        strokeRect(ml.headerBar, border, kPanelBorder);
        const float hdrFontH = std::max(10.0f, ml.headerBar.h * 0.54f);
        const std::string stageTitle = snap.stageName[0] != '\0'
            ? std::string(snap.stageName)
            : ("STAGE " + std::to_string(snap.stageId));
        drawText(stageTitle, ml.headerBar.x + 8.0f * layout.uiScale,
                 ml.headerBar.y + (ml.headerBar.h - hdrFontH) * 0.5f, hdrFontH, kEclipseGold);

        char statusBuf[64];
        std::snprintf(statusBuf, sizeof(statusBuf), "%s  %.1fX%s",
                      (cam.orientation == MapOrientation::NorthUp) ? "N-UP" : "HDG",
                      static_cast<double>(cam.zoom),
                      mapFromCustom ? "  HD" : "");
        const float statusW = measureTextWidth(statusBuf, hdrFontH * 0.85f);
        drawText(statusBuf, ml.headerBar.x + ml.headerBar.w - 8.0f * layout.uiScale - statusW,
                 ml.headerBar.y + (ml.headerBar.h - hdrFontH * 0.85f) * 0.5f,
                 hdrFontH * 0.85f, kFluddCyan);

        // --- Clipped Interactive Map Viewport ---
        fillRect(ml.mapViewport, kTrackBg);
        beginScissorRect(ml.mapViewport);

        if (hasMapTex && mapTex != 0 && bounds.valid()) {
            const ProjectedPoint tl = worldToMapScreen(bounds.minX, bounds.minZ, cam, bounds,
                                                       ml.mapViewport, snap.playerYawRad);
            const ProjectedPoint tr = worldToMapScreen(bounds.maxX, bounds.minZ, cam, bounds,
                                                       ml.mapViewport, snap.playerYawRad);
            const ProjectedPoint br = worldToMapScreen(bounds.maxX, bounds.maxZ, cam, bounds,
                                                       ml.mapViewport, snap.playerYawRad);
            const ProjectedPoint bl = worldToMapScreen(bounds.minX, bounds.maxZ, cam, bounds,
                                                       ml.mapViewport, snap.playerYawRad);
            setTexture(mapTex);
            pushQuadPoints(tl.screenX, tl.screenY, 0.0f, 0.0f,
                           tr.screenX, tr.screenY, 1.0f, 0.0f,
                           br.screenX, br.screenY, 1.0f, 1.0f,
                           bl.screenX, bl.screenY, 0.0f, 1.0f,
                           {1.0f, 1.0f, 1.0f, 1.0f});
        } else {
            // Clean twilight reference grid while waiting for collision bake.
            const float cx = ml.mapViewport.x + ml.mapViewport.w * 0.5f;
            const float cy = ml.mapViewport.y + ml.mapViewport.h * 0.5f;
            const float step = std::max(24.0f, 40.0f * layout.uiScale * cam.zoom);
            for (float gx = std::fmod(cx, step); gx < ml.mapViewport.x + ml.mapViewport.w; gx += step) {
                if (gx >= ml.mapViewport.x) {
                    fillRect({gx, ml.mapViewport.y, 1.0f, ml.mapViewport.h}, rgbaHex(0x2B3863, 0.35f));
                }
            }
            for (float gy = std::fmod(cy, step); gy < ml.mapViewport.y + ml.mapViewport.h; gy += step) {
                if (gy >= ml.mapViewport.y) {
                    fillRect({ml.mapViewport.x, gy, ml.mapViewport.w, 1.0f}, rgbaHex(0x2B3863, 0.35f));
                }
            }
        }

        // Draw spoiler-filtered stage pins (exits, collected pins, and optionally uncollected Shines/Blues).
        const float pinSize = std::max(12.0f, 18.0f * layout.uiScale);
        for (const MapVisiblePin& pin : model.visiblePins) {
            if (pin.screenX < ml.mapViewport.x - pinSize ||
                pin.screenX > ml.mapViewport.x + ml.mapViewport.w + pinSize ||
                pin.screenY < ml.mapViewport.y - pinSize ||
                pin.screenY > ml.mapViewport.y + ml.mapViewport.h + pinSize) {
                continue;
            }
            if (pin.kind == CollectibleKind::ExitPortal) {
                drawDiamond(pin.screenX, pin.screenY, pinSize * 0.38f, kFluddCyan, kTextPrimary);
            } else if (pin.kind == CollectibleKind::Shine) {
                const float sz = pin.collected ? pinSize * 0.85f : pinSize * 1.05f;
                const Color tint = pin.collected ? rgbaHex(0x88A8CC, 0.72f) : kEclipseGold;
                drawIcon(DiscIconId::Shine,
                         {pin.screenX - sz * 0.5f, pin.screenY - sz * 0.5f, sz, sz},
                         tint, tint);
            } else if (pin.kind == CollectibleKind::BlueCoin) {
                const float sz = pin.collected ? pinSize * 0.72f : pinSize * 0.88f;
                const Color tint = pin.collected ? rgbaHex(0x6D88B8, 0.62f) : kBlueCoinTint;
                drawIcon(DiscIconId::BlueCoin,
                         {pin.screenX - sz * 0.5f, pin.screenY - sz * 0.5f, sz, sz},
                         tint, tint);
            }
        }

        // Draw live player marker + directional facing arrow on top of all pins.
        const float arrowLen = std::max(13.0f, 19.0f * layout.uiScale);
        drawPlayerArrow(model.playerPos.screenX, model.playerPos.screenY,
                        model.playerArrowDirX, model.playerArrowDirY,
                        arrowLen, kRedCoinTint, kTextPrimary);

        // Compact North compass indicator in top-right corner of viewport.
        const float compR = std::max(12.0f, 16.0f * layout.uiScale);
        const float compCx = ml.mapViewport.x + ml.mapViewport.w - compR - 6.0f;
        const float compCy = ml.mapViewport.y + compR + 6.0f;
        fillRect({compCx - compR, compCy - compR, compR * 2.0f, compR * 2.0f}, rgbaHex(0x0B1020, 0.82f));
        strokeRect({compCx - compR, compCy - compR, compR * 2.0f, compR * 2.0f}, 1.0f, kPanelBorder);
        // World North vector (0, -1) transformed into screen space: (mapRotSin, -mapRotCos).
        const float northDx = model.mapRotSin;
        const float northDy = -model.mapRotCos;
        drawPlayerArrow(compCx, compCy, northDx, northDy, compR * 0.95f, kEclipseGold, kBgOled);

        endScissorRect();
        strokeRect(ml.mapViewport, border, kPanelBorder);

        // --- Interactive Map Toolbar (Recenter, Orientation, Shine Radar, Blue Coin Radar) ---
        const float btnFontH = std::max(9.0f, ml.toolbar.h * 0.34f);
        struct MapBtn {
            Rect rect;
            const char* label;
            bool active;
            Color accent;
        };
        const MapBtn buttons[4] = {
            {ml.btnRecenter, cam.followPlayer ? "CENTERED" : "RECENTER", !cam.followPlayer, kFluddCyan},
            {ml.btnOrientation, cam.orientation == MapOrientation::NorthUp ? "NORTH-UP" : "HEAD-UP",
             cam.orientation == MapOrientation::HeadingUp, kEclipseAmber},
            {ml.btnSpoilerShines, cam.showUncollectedShines ? "SHINES:ON" : "SHINES",
             cam.showUncollectedShines, kEclipseGold},
            {ml.btnSpoilerBlues, cam.showUncollectedBlueCoins ? "BLUES:ON" : "BLUES",
             cam.showUncollectedBlueCoins, kBlueCoinTint},
        };
        for (const auto& btn : buttons) {
            fillRect(btn.rect, btn.active ? kTabActiveBg : kPanelCard);
            strokeRect(btn.rect, btn.active ? 2.0f : 1.0f, btn.active ? btn.accent : kPanelBorder);
            drawTextCentered(btn.label, btn.rect, btnFontH, btn.active ? btn.accent : kTextMuted);
        }
    }

    void flush() {
        if (batch.empty()) {
            return;
        }
        gl.ActiveTexture(kGL_TEXTURE0);
        gl.BindTexture(kGL_TEXTURE_2D, currentTex ? currentTex : whiteTex);
        gl.BindVertexArray(vao);
        gl.BindBuffer(kGL_ARRAY_BUFFER, vbo);
        gl.BufferData(kGL_ARRAY_BUFFER,
                      static_cast<GLsizeiptr>(batch.size() * sizeof(Vertex)),
                      batch.data(),
                      kGL_DYNAMIC_DRAW);
        gl.DrawArrays(kGL_TRIANGLES, 0, static_cast<GLsizei>(batch.size()));
        batch.clear();
    }

    void setTexture(GLuint tex) {
        const GLuint target = tex ? tex : whiteTex;
        if (currentTex != target) {
            flush();
            currentTex = target;
        }
    }

    void pushQuad(float x, float y, float w, float h,
                  float u0, float v0, float u1, float v1,
                  Color c) {
        if (w <= 0.0f || h <= 0.0f || c.a <= 0.0f) return;
        const Vertex v[6] = {
            {x, y, u0, v0, c.r, c.g, c.b, c.a},
            {x + w, y, u1, v0, c.r, c.g, c.b, c.a},
            {x + w, y + h, u1, v1, c.r, c.g, c.b, c.a},
            {x, y, u0, v0, c.r, c.g, c.b, c.a},
            {x + w, y + h, u1, v1, c.r, c.g, c.b, c.a},
            {x, y + h, u0, v1, c.r, c.g, c.b, c.a},
        };
        batch.insert(batch.end(), v, v + 6);
    }

    void fillRect(const Rect& r, Color c) {
        setTexture(whiteTex);
        pushQuad(r.x, r.y, r.w, r.h, 0.0f, 0.0f, 1.0f, 1.0f, c);
    }

    void strokeRect(const Rect& r, float thickness, Color c) {
        fillRect({r.x, r.y, r.w, thickness}, c);
        fillRect({r.x, r.y + r.h - thickness, r.w, thickness}, c);
        fillRect({r.x, r.y, thickness, r.h}, c);
        fillRect({r.x + r.w - thickness, r.y, thickness, r.h}, c);
    }

    void drawIcon(DiscIconId id, const Rect& r, Color tint, Color fallbackColor) {
        const GLuint tex = iconTex[static_cast<size_t>(id)];
        if (tex != 0) {
            setTexture(tex);
            pushQuad(r.x, r.y, r.w, r.h, 0.0f, 0.0f, 1.0f, 1.0f, tint);
            return;
        }
        // Clean geometric fallback when disc archive hasn't mounted yet (e.g., Boot).
        const float cx = r.x + r.w * 0.5f;
        const float cy = r.y + r.h * 0.5f;
        const float rad = std::min(r.w, r.h) * 0.36f;
        fillRect({cx - rad, cy - rad, rad * 2.0f, rad * 2.0f}, fallbackColor);
        strokeRect({cx - rad, cy - rad, rad * 2.0f, rad * 2.0f}, std::max(1.0f, rad * 0.2f), kTextPrimary);
    }

    float measureTextWidth(const std::string& text, float height) const {
        if (text.empty()) return 0.0f;
        if (hasFont && fontTex != 0 && fontMetrics.lineHeight > 0.0f) {
            const float scale = height / fontMetrics.lineHeight;
            float w = 0.0f;
            for (char ch : text) {
                const int code = static_cast<unsigned char>(ch);
                if (code >= 0x20 && code <= 0x7E) {
                    const auto& g = fontMetrics.glyphs[static_cast<size_t>(code - 0x20)];
                    w += (g.advance > 0.0f ? g.advance : fontMetrics.cellWidth * 0.55f) * scale;
                } else {
                    w += fontMetrics.cellWidth * 0.5f * scale;
                }
            }
            return w;
        }
        return static_cast<float>(text.size()) * (height * 0.62f);
    }

    void drawText(const std::string& text, float x, float y, float height, Color c) {
        if (text.empty() || height <= 1.0f) return;
        if (hasFont && fontTex != 0 && fontMetrics.lineHeight > 0.0f) {
            const float scale = height / fontMetrics.lineHeight;
            const float gw = fontMetrics.cellWidth * scale;
            const float gh = fontMetrics.cellHeight * scale;
            setTexture(fontTex);
            float cursorX = x;
            for (char ch : text) {
                const int code = static_cast<unsigned char>(ch);
                if (code >= 0x20 && code <= 0x7E) {
                    const auto& g = fontMetrics.glyphs[static_cast<size_t>(code - 0x20)];
                    if (g.valid) {
                        const float gx = cursorX - g.leftBearing * scale;
                        pushQuad(gx, y, gw, gh, g.u0, g.v0, g.u1, g.v1, c);
                    }
                    cursorX += (g.advance > 0.0f ? g.advance : fontMetrics.cellWidth * 0.55f) * scale;
                } else {
                    cursorX += fontMetrics.cellWidth * 0.5f * scale;
                }
            }
            return;
        }

        // Crisp fallback pixel-stroke glyphs before gpSystemFont mounts.
        setTexture(whiteTex);
        const float px = std::max(1.0f, height / 7.0f);
        const float stepX = px * 6.0f;
        float cursorX = x;
        for (char ch : text) {
            if (ch != ' ') {
                for (int row = 0; row < 7; ++row) {
                    const uint8_t bits = fallbackGlyphRow(ch, row);
                    for (int col = 0; col < 5; ++col) {
                        if (bits & (1u << (4 - col))) {
                            pushQuad(cursorX + col * px, y + row * px, px * 0.92f, px * 0.92f,
                                     0.0f, 0.0f, 1.0f, 1.0f, c);
                        }
                    }
                }
            }
            cursorX += stepX;
        }
    }

    void drawTextCentered(const std::string& text, const Rect& box, float height, Color c) {
        const float tw = measureTextWidth(text, height);
        const float tx = box.x + (box.w - tw) * 0.5f;
        const float ty = box.y + (box.h - height) * 0.5f;
        drawText(text, tx, ty, height, c);
    }

    void drawNozzleOrAbilityBadge(const HudStripModel& hud, const Rect& r, Color accent) {
        const GLuint tex = iconTex[static_cast<size_t>(hud.abilityIcon)];
        if (tex != 0) {
            setTexture(tex);
            pushQuad(r.x, r.y, r.w, r.h, 0.0f, 0.0f, 1.0f, 1.0f, kTextPrimary);
            return;
        }
        // Crisp dedicated geometric fallback emblem per nozzle/ability before disc archive mounts.
        const float cx = r.x + r.w * 0.5f;
        const float cy = r.y + r.h * 0.5f;
        const float s = std::min(r.w, r.h);
        fillRect(r, rgbaHex(0x0B1020, 0.90f));
        strokeRect(r, 1.2f, accent);
        setTexture(whiteTex);
        if (hud.abilityIcon == DiscIconId::NozzleRocket) {
            // Upward rocket nosecone + thruster base
            pushTri(cx, r.y + s * 0.14f, 0, 0,
                    cx + s * 0.28f, cy + s * 0.16f, 0, 0,
                    cx - s * 0.28f, cy + s * 0.16f, 0, 0, accent);
            fillRect({cx - s * 0.16f, cy + s * 0.16f, s * 0.32f, s * 0.22f}, kTextPrimary);
        } else if (hud.abilityIcon == DiscIconId::NozzleTurbo) {
            // Double forward speed chevrons
            pushTri(r.x + s * 0.20f, r.y + s * 0.22f, 0, 0,
                    cx + s * 0.06f, cy, 0, 0,
                    r.x + s * 0.20f, r.y + s * 0.78f, 0, 0, accent);
            pushTri(cx, r.y + s * 0.22f, 0, 0,
                    r.x + s * 0.84f, cy, 0, 0,
                    cx, r.y + s * 0.78f, 0, 0, kTextPrimary);
        } else if (hud.abilityIcon == DiscIconId::NozzleHover) {
            // Twin downward hover jets + manifold bar
            fillRect({r.x + s * 0.18f, r.y + s * 0.22f, s * 0.64f, s * 0.18f}, accent);
            pushTri(r.x + s * 0.22f, r.y + s * 0.44f, 0, 0,
                    r.x + s * 0.44f, r.y + s * 0.44f, 0, 0,
                    r.x + s * 0.33f, r.y + s * 0.84f, 0, 0, kTextPrimary);
            pushTri(r.x + s * 0.56f, r.y + s * 0.44f, 0, 0,
                    r.x + s * 0.78f, r.y + s * 0.44f, 0, 0,
                    r.x + s * 0.67f, r.y + s * 0.84f, 0, 0, kTextPrimary);
        } else if (hud.abilityIcon == DiscIconId::AbilityBalloon) {
            // Water balloon droplet emblem
            drawDiamond(cx, cy + s * 0.06f, s * 0.28f, accent, kTextPrimary);
        } else if (hud.abilityIcon == DiscIconId::AbilityBrush) {
            // Diagonal Magic Brush stroke + tip
            pushQuadPoints(r.x + s * 0.22f, r.y + s * 0.72f, 0, 0,
                           r.x + s * 0.66f, r.y + s * 0.20f, 0, 0,
                           r.x + s * 0.80f, r.y + s * 0.32f, 0, 0,
                           r.x + s * 0.36f, r.y + s * 0.84f, 0, 0, accent);
        } else {
            // Standard Spray nozzle stream bar
            fillRect({r.x + s * 0.20f, cy - s * 0.12f, s * 0.42f, s * 0.24f}, accent);
            pushTri(cx + s * 0.14f, cy - s * 0.20f, 0, 0,
                    r.x + s * 0.84f, cy, 0, 0,
                    cx + s * 0.14f, cy + s * 0.20f, 0, 0, kTextPrimary);
        }
    }

    void drawHudStrip(const CompanionLayout& layout, const HudStripModel& hud) {
        fillRect(layout.hudStrip, kPanelBg);
        fillRect({layout.hudStrip.x, layout.hudStrip.y + layout.hudStrip.h - 2.0f,
                  layout.hudStrip.w, 2.0f}, kPanelBorder);

        const float pad = std::max(4.0f, 6.0f * layout.uiScale);
        const float border = std::max(1.0f, 1.5f * layout.uiScale);

        // --- Cluster 1: Health Sun Meter + Character Icon & Lives ---
        {
            const Rect& box = layout.hudHealthLives;
            fillRect(box, kPanelCard);
            strokeRect(box, border, kPanelBorder);

            // Top row: Character icon + lives count
            const float iconSize = std::min(box.h * 0.42f, box.w * 0.26f);
            const CharacterMeta& cm = characterMeta(hud.character);
            drawIcon(cm.icon, {box.x + pad, box.y + pad * 0.7f, iconSize, iconSize},
                     kTextPrimary, rgbaHex(cm.accentHex, 1.0f));
            const float livesFontH = std::max(10.0f, iconSize * 0.78f);
            drawText(hud.livesText, box.x + pad + iconSize + pad * 0.6f,
                     box.y + pad * 0.7f + (iconSize - livesFontH) * 0.5f,
                     livesFontH, kTextPrimary);

            // Bottom row: 8-segment Sunshine health bar
            const float barX = box.x + pad;
            const float barW = std::max(8.0f, box.w - 2.0f * pad);
            const float barH = std::max(8.0f, box.h * 0.24f);
            const float barY = box.y + box.h - pad - barH;
            const float segGap = std::max(1.5f, 2.5f * layout.uiScale);
            const float segW = std::max(2.0f, (barW - segGap * 7.0f) / 8.0f);
            const Color activeHealth = (hud.health <= 2) ? kHealthLow
                                     : (hud.health <= 4) ? kEclipseAmber
                                                         : kHealthGreen;
            for (int i = 0; i < hud.maxHealth; ++i) {
                const Rect seg{barX + i * (segW + segGap), barY, segW, barH};
                fillRect(seg, i < hud.health ? activeHealth : kTrackBg);
            }
        }

        // --- Cluster 2: FLUDD / Character Ability Tank & Active Nozzle Icon ---
        {
            const Rect& box = layout.hudAbility;
            fillRect(box, kPanelCard);
            strokeRect(box, border, kPanelBorder);

            const float iconSz = std::min(box.h * 0.42f, box.w * 0.24f);
            const float titleH = std::max(9.5f, box.h * 0.22f);
            Color accent = kFluddCyan;
            if (hud.character == CharacterId::ShadowMario && !hud.usingFludd) accent = kShadowPurple;
            else if (hud.character == CharacterId::Piantissimo && !hud.usingFludd) accent = kFluddCyan;
            else if (hud.nozzle == NozzleKind::Rocket) accent = kRedCoinTint;
            else if (hud.nozzle == NozzleKind::Turbo) accent = kEclipseAmber;
            else if (hud.nozzle == NozzleKind::Yoshi) accent = kHealthGreen;

            const Rect badgeR{box.x + pad, box.y + pad * 0.65f, iconSz, iconSz};
            drawNozzleOrAbilityBadge(hud, badgeR, accent);

            const float labelX = badgeR.x + badgeR.w + pad * 0.55f;
            const float labelY = badgeR.y + (badgeR.h - titleH) * 0.5f;
            drawText(hud.abilityLabel, labelX, labelY, titleH, accent);

            // Water / Ability tank gauge
            const float tankX = box.x + pad;
            const float tankW = std::max(8.0f, box.w - 2.0f * pad);
            const float tankH = std::max(10.0f, box.h * 0.28f);
            const float tankY = box.y + box.h - pad - tankH;
            fillRect({tankX, tankY, tankW, tankH}, kTrackBg);
            fillRect({tankX + 1.0f, tankY + 1.0f,
                      std::max(0.0f, (tankW - 2.0f) * hud.abilityRatio),
                      std::max(1.0f, tankH - 2.0f)},
                     accent);
            strokeRect({tankX, tankY, tankW, tankH}, 1.0f, kPanelBorder);

            char pctBuf[16];
            if (!hud.usingFludd && hud.character == CharacterId::ShadowMario) {
                std::snprintf(pctBuf, sizeof(pctBuf), "%s", hud.abilityRatio >= 0.5f ? "RDY" : "CD");
            } else if (!hud.usingFludd && hud.character == CharacterId::Piantissimo && hud.abilityCount > 0) {
                std::snprintf(pctBuf, sizeof(pctBuf), "x%u", static_cast<unsigned>(hud.abilityCount));
            } else {
                std::snprintf(pctBuf, sizeof(pctBuf), "%d%%", static_cast<int>(hud.abilityRatio * 100.0f + 0.5f));
            }
            const float pctH = std::max(9.0f, titleH * 0.85f);
            const float pctW = measureTextWidth(pctBuf, pctH);
            drawText(pctBuf, box.x + box.w - pad - pctW, labelY, pctH, kTextMuted);
        }

        // --- Cluster 3: Yellow Coins + Active Red Coins ---
        {
            const Rect& box = layout.hudCoins;
            fillRect(box, kPanelCard);
            strokeRect(box, border, kPanelBorder);

            const float iconSize = std::min(box.h * 0.36f, box.w * 0.26f);
            const float textH = std::max(10.0f, iconSize * 0.85f);
            const float row1Y = box.y + pad * 0.7f;
            drawIcon(DiscIconId::Coin, {box.x + pad, row1Y, iconSize, iconSize},
                     kTextPrimary, kEclipseGold);
            drawText(hud.coinsText, box.x + pad + iconSize + pad * 0.5f,
                     row1Y + (iconSize - textH) * 0.5f, textH, kEclipseGold);

            if (hud.showRedCoins) {
                const float row2Y = box.y + box.h - pad * 0.7f - iconSize;
                const DiscIconId redIcon = (iconTex[static_cast<size_t>(DiscIconId::RedCoin)] != 0)
                    ? DiscIconId::RedCoin
                    : DiscIconId::Coin;
                const Color redTint = (redIcon == DiscIconId::RedCoin) ? kTextPrimary : kRedCoinTint;
                drawIcon(redIcon, {box.x + pad, row2Y, iconSize, iconSize},
                         redTint, kRedCoinTint);
                drawText(hud.redCoinsText, box.x + pad + iconSize + pad * 0.5f,
                         row2Y + (iconSize - textH) * 0.5f, textH, kRedCoinTint);
            } else {
                const float subH = std::max(9.0f, box.h * 0.18f);
                drawText("COINS", box.x + pad, box.y + box.h - pad - subH, subH, kTextMuted);
            }
        }

        // --- Cluster 4: Stage Shines/Blue Coins & Eclipse 240/420 Totals ---
        {
            const Rect& box = layout.hudTotals;
            fillRect(box, kPanelCard);
            if (iconTex[static_cast<size_t>(DiscIconId::BrushStroke)] != 0) {
                setTexture(iconTex[static_cast<size_t>(DiscIconId::BrushStroke)]);
                pushQuad(box.x + 2.0f, box.y + 2.0f, box.w - 4.0f, box.h - 4.0f,
                         0.0f, 0.0f, 1.0f, 1.0f, rgbaHex(0x2A3970, 0.35f));
            }
            strokeRect(box, border, kEclipseGold);

            const float iconSize = std::min(box.h * 0.35f, box.w * 0.18f);
            const float mainH = std::max(10.0f, iconSize * 0.82f);
            const float subH = std::max(9.0f, mainH * 0.78f);

            // Row 1: Shines (Total X/240 + Stage got/total)
            const float r1Y = box.y + pad * 0.65f;
            drawIcon(DiscIconId::Shine, {box.x + pad, r1Y, iconSize, iconSize},
                     kTextPrimary, kEclipseGold);
            drawText(hud.totalShinesText, box.x + pad + iconSize + pad * 0.5f,
                     r1Y + (iconSize - mainH) * 0.5f, mainH, kEclipseGold);
            if (hud.stageShineTotal > 0) {
                const float stW = measureTextWidth(hud.stageShinesText, subH);
                drawText(hud.stageShinesText, box.x + box.w - pad - stW,
                         r1Y + (iconSize - subH) * 0.5f, subH, kTextMuted);
            }

            // Row 2: Blue Coins (Total Y/420 + Stage got/total)
            const float r2Y = box.y + box.h - pad * 0.65f - iconSize;
            drawIcon(DiscIconId::BlueCoin, {box.x + pad, r2Y, iconSize, iconSize},
                     kTextPrimary, kBlueCoinTint);
            drawText(hud.totalBlueCoinsText, box.x + pad + iconSize + pad * 0.5f,
                     r2Y + (iconSize - mainH) * 0.5f, mainH, kBlueCoinTint);
            if (hud.stageBlueTotal > 0) {
                const float sbW = measureTextWidth(hud.stageBlueCoinsText, subH);
                drawText(hud.stageBlueCoinsText, box.x + box.w - pad - sbW,
                         r2Y + (iconSize - subH) * 0.5f, subH, kTextMuted);
            }
        }
    }

    void drawTrackerShineSlot(const Rect& slotRect, const TrackerShineSlotState& slot, float uiScale) {
        Color border = kPanelBorder;
        Color collectedTint = kEclipseGold;
        Color fallbackColor = kEclipseGold;

        if (slot.isBlueCoinTrade) {
            border = slot.collected ? kBlueCoinTint : rgbaHex(0x28436E, 0.90f);
            collectedTint = rgbaHex(0xB8E4FF, 1.0f);
            fallbackColor = kBlueCoinTint;
        } else if (slot.category == ShineCategory::Coin100) {
            border = slot.collected ? kEclipseAmber : rgbaHex(0x634824, 0.90f);
            collectedTint = rgbaHex(0xFFE07A, 1.0f);
            fallbackColor = kEclipseAmber;
        } else if (slot.category == ShineCategory::Hidden) {
            border = slot.collected ? kShadowPurple : rgbaHex(0x473369, 0.90f);
            collectedTint = rgbaHex(0xFFF0A8, 1.0f);
            fallbackColor = kShadowPurple;
        } else {
            border = slot.collected ? kEclipseGold : rgbaHex(0x2B3863, 0.85f);
            collectedTint = kTextPrimary;
            fallbackColor = kEclipseGold;
        }

        const Color bg = slot.collected ? rgbaHex(0x262B47, 0.95f) : rgbaHex(0x0B0F1E, 0.95f);
        fillRect(slotRect, bg);
        strokeRect(slotRect, std::max(1.0f, 1.0f * uiScale), border);

        const float inset = std::max(1.0f, 1.5f * uiScale);
        const Rect iconRect{
            slotRect.x + inset,
            slotRect.y + inset,
            std::max(2.0f, slotRect.w - 2.0f * inset),
            std::max(2.0f, slotRect.h - 2.0f * inset),
        };
        if (slot.collected) {
            drawIcon(DiscIconId::Shine, iconRect, collectedTint, fallbackColor);
        } else {
            const GLuint tex = iconTex[static_cast<size_t>(DiscIconId::Shine)];
            if (tex != 0) {
                setTexture(tex);
                pushQuad(iconRect.x, iconRect.y, iconRect.w, iconRect.h,
                         0.0f, 0.0f, 1.0f, 1.0f, rgbaHex(0x52618A, 0.24f));
            }
        }
    }

    void drawTrackerTab(const CompanionLayout& layout,
                        int surfaceHeight,
                        const Rect& card,
                        const CompanionSnapshot& snap,
                        TrackerTabController& trackerTab) {
        trackerTab.syncSnapshot(snap, card, layout.uiScale);
        const TrackerProgressSnapshot progress = buildTrackerProgress(snap);
        const TrackerTabLayout tabLayout = trackerTab.computeLayout(card, layout.uiScale, progress);

        const float uiScale = layout.uiScale;
        const float pad = std::max(6.0f, 8.0f * uiScale);

        // --- Pinned Global Summary Header (240 Shines / 420 Blue Coins) ---
        {
            const Rect& hdr = tabLayout.headerRect;
            fillRect(hdr, kPanelCard);
            strokeRect(hdr, std::max(1.0f, 1.5f * uiScale), kEclipseGold);

            const float titleH = std::max(11.0f, hdr.h * 0.34f);
            const float legendH = std::max(8.5f, hdr.h * 0.22f);
            drawText("ECLIPSE TRACKER", hdr.x + pad, hdr.y + pad * 0.45f, titleH, kEclipseGold);
            drawText("EP  |  100C  |  HIDDEN", hdr.x + pad,
                     hdr.y + pad * 0.45f + titleH + std::max(2.0f, 3.0f * uiScale),
                     legendH, kTextMuted);

            char shineBuf[32];
            char blueBuf[32];
            std::snprintf(shineBuf, sizeof(shineBuf), "%u/%u",
                          static_cast<unsigned>(progress.totalShinesGot),
                          static_cast<unsigned>(progress.totalShinesMax));
            std::snprintf(blueBuf, sizeof(blueBuf), "%u/%u",
                          static_cast<unsigned>(progress.totalBlueCoinsGot),
                          static_cast<unsigned>(progress.totalBlueCoinsMax));

            const float statH = std::max(10.0f, hdr.h * 0.32f);
            const float iconSz = std::max(11.0f, statH * 1.15f);
            const float blueW = measureTextWidth(blueBuf, statH);
            const float shineW = measureTextWidth(shineBuf, statH);
            const float statY = hdr.y + (hdr.h - iconSz) * 0.42f;

            const float blueTextX = hdr.x + hdr.w - pad - blueW;
            const float blueIconX = blueTextX - iconSz - pad * 0.35f;
            drawIcon(DiscIconId::BlueCoin, {blueIconX, statY, iconSz, iconSz},
                     kTextPrimary, kBlueCoinTint);
            drawText(blueBuf, blueTextX, statY + (iconSz - statH) * 0.5f, statH, kBlueCoinTint);

            const float shineTextX = blueIconX - pad * 1.4f - shineW;
            const float shineIconX = shineTextX - iconSz - pad * 0.35f;
            drawIcon(DiscIconId::Shine, {shineIconX, statY, iconSz, iconSz},
                     kTextPrimary, kEclipseGold);
            drawText(shineBuf, shineTextX, statY + (iconSz - statH) * 0.5f, statH, kEclipseGold);

            // Slim dual progress bar along bottom edge of header
            const float barH = std::max(2.5f, 3.0f * uiScale);
            const float barY = hdr.y + hdr.h - barH - 2.0f;
            const float halfW = std::max(4.0f, (hdr.w - 2.0f * pad - pad * 0.5f) * 0.5f);
            const float shineFrac = progress.totalShinesMax > 0
                ? static_cast<float>(progress.totalShinesGot) / static_cast<float>(progress.totalShinesMax)
                : 0.0f;
            const float blueFrac = progress.totalBlueCoinsMax > 0
                ? static_cast<float>(progress.totalBlueCoinsGot) / static_cast<float>(progress.totalBlueCoinsMax)
                : 0.0f;
            fillRect({hdr.x + pad, barY, halfW, barH}, kTrackBg);
            fillRect({hdr.x + pad, barY, halfW * shineFrac, barH}, kEclipseGold);
            const float bar2X = hdr.x + pad + halfW + pad * 0.5f;
            fillRect({bar2X, barY, halfW, barH}, kTrackBg);
            fillRect({bar2X, barY, halfW * blueFrac, barH}, kBlueCoinTint);
        }

        // --- Clipped Scrollable Region & Stage Checklist ---
        const Rect& vp = tabLayout.viewportRect;
        fillRect(vp, kTrackBg);

        flush();
        if (gl.Scissor) {
            const GLint scX = std::max(0, static_cast<GLint>(std::floor(vp.x)));
            const GLint scY = std::max(0, surfaceHeight - static_cast<GLint>(std::ceil(vp.y + vp.h)));
            const GLsizei scW = std::max(0, static_cast<GLsizei>(std::ceil(vp.w)));
            const GLsizei scH = std::max(0, static_cast<GLsizei>(std::ceil(vp.h)));
            gl.Enable(kGL_SCISSOR_TEST);
            gl.Scissor(scX, scY, scW, scH);
        }

        const float scrollY = trackerTab.scrollY();
        const float innerPad = std::max(6.0f, 8.0f * uiScale);
        const float stageTopRowH = std::max(18.0f, 22.0f * uiScale);
        const float slotSize = std::max(12.0f, 15.0f * uiScale);
        const float slotGap = std::max(2.0f, 3.0f * uiScale);
        const float slotRowH = slotSize + std::max(4.0f, 5.0f * uiScale);

        for (const auto& row : tabLayout.rows) {
            const float screenY = vp.y + row.contentY - scrollY;
            if (screenY + row.height < vp.y - 2.0f || screenY > vp.y + vp.h + 2.0f) {
                continue;
            }
            const Rect rowRect{vp.x + 2.0f, screenY, std::max(8.0f, vp.w - 4.0f), row.height};

            if (row.kind == TrackerRowLayout::Kind::RegionHeader) {
                const auto& region = progress.regions[static_cast<size_t>(row.region)];
                const Color accent = trackerRegionAccent(row.region);
                fillRect(rowRect, rgbaHex(0x131B32, 0.98f));
                fillRect({rowRect.x, rowRect.y, std::max(3.0f, 4.0f * uiScale), rowRect.h}, accent);
                fillRect({rowRect.x, rowRect.y + rowRect.h - 1.0f, rowRect.w, 1.0f}, kPanelBorder);

                const float regFontH = std::max(10.0f, row.height * 0.46f);
                drawText(region.name, rowRect.x + innerPad + 3.0f * uiScale,
                         rowRect.y + (rowRect.h - regFontH) * 0.5f, regFontH, accent);

                char regTotals[64];
                if (region.blueCoinsTotal > 0) {
                    std::snprintf(regTotals, sizeof(regTotals), "SHINES %u/%u   BLUE %u/%u",
                                  static_cast<unsigned>(region.shinesGot),
                                  static_cast<unsigned>(region.shinesTotal),
                                  static_cast<unsigned>(region.blueCoinsGot),
                                  static_cast<unsigned>(region.blueCoinsTotal));
                } else if (region.shinesTotal > 0) {
                    std::snprintf(regTotals, sizeof(regTotals), "SHINES %u/%u",
                                  static_cast<unsigned>(region.shinesGot),
                                  static_cast<unsigned>(region.shinesTotal));
                } else {
                    std::snprintf(regTotals, sizeof(regTotals), "POSTGAME HUB");
                }
                const float totH = std::max(8.5f, regFontH * 0.82f);
                const float totW = measureTextWidth(regTotals, totH);
                drawText(regTotals, rowRect.x + rowRect.w - innerPad - totW,
                         rowRect.y + (rowRect.h - totH) * 0.5f, totH, kTextMuted);
                continue;
            }

            // StageCard row
            const auto& region = progress.regions[static_cast<size_t>(row.region)];
            if (row.stageIndexInRegion >= region.stages.size()) {
                continue;
            }
            const auto& stage = region.stages[row.stageIndexInRegion];
            const bool complete = (stage.shinesGot == stage.shinesTotal) &&
                                  (stage.blueCoinsGot == stage.blueCoinsTotal) &&
                                  (stage.shinesTotal > 0 || stage.blueCoinsTotal > 0);

            fillRect(rowRect, stage.isCurrentStage ? kTabActiveBg : kPanelCard);
            strokeRect(rowRect,
                       stage.isCurrentStage ? std::max(1.5f, 2.0f * uiScale) : 1.0f,
                       stage.isCurrentStage ? kEclipseGold
                                            : (complete ? kHealthGreen : kPanelBorder));
            if (stage.isCurrentStage) {
                fillRect({rowRect.x, rowRect.y, std::max(3.5f, 4.5f * uiScale), rowRect.h}, kEclipseGold);
            }

            // Stage top line: Name (+ HERE badge) on left, Shine & Blue Coin counts on right
            const float topY = rowRect.y + innerPad * 0.65f;
            const float nameH = std::max(10.0f, stageTopRowH * 0.62f);
            float nameX = rowRect.x + innerPad + (stage.isCurrentStage ? 3.0f * uiScale : 0.0f);
            if (stage.isCurrentStage) {
                const float badgeH = std::max(9.0f, nameH * 0.82f);
                const float badgeW = measureTextWidth("HERE", badgeH) + 6.0f * uiScale;
                const Rect badgeRect{nameX, topY + (stageTopRowH - badgeH - 2.0f) * 0.5f,
                                     badgeW, badgeH + 2.0f};
                fillRect(badgeRect, kEclipseGold);
                drawTextCentered("HERE", badgeRect, badgeH * 0.82f, kBgOled);
                nameX += badgeW + innerPad * 0.6f;
            }
            drawText(stage.name, nameX, topY + (stageTopRowH - nameH) * 0.5f,
                     nameH, stage.isCurrentStage ? kEclipseGold : kTextPrimary);

            const float countH = std::max(9.5f, stageTopRowH * 0.54f);
            const float smallIcon = std::max(10.0f, countH * 1.15f);
            float rightCursor = rowRect.x + rowRect.w - innerPad;

            if (stage.blueCoinsTotal > 0) {
                char bcBuf[24];
                std::snprintf(bcBuf, sizeof(bcBuf), "%u/%u",
                              static_cast<unsigned>(stage.blueCoinsGot),
                              static_cast<unsigned>(stage.blueCoinsTotal));
                const float bcW = measureTextWidth(bcBuf, countH);
                rightCursor -= bcW;
                const Color bcColor = (stage.blueCoinsGot == stage.blueCoinsTotal)
                    ? kHealthGreen
                    : kBlueCoinTint;
                drawText(bcBuf, rightCursor, topY + (stageTopRowH - countH) * 0.5f, countH, bcColor);
                rightCursor -= smallIcon + 3.0f * uiScale;
                drawIcon(DiscIconId::BlueCoin,
                         {rightCursor, topY + (stageTopRowH - smallIcon) * 0.5f, smallIcon, smallIcon},
                         kTextPrimary, kBlueCoinTint);
                rightCursor -= innerPad * 0.9f;
            }

            if (stage.shinesTotal > 0) {
                char shBuf[24];
                std::snprintf(shBuf, sizeof(shBuf), "%u/%u",
                              static_cast<unsigned>(stage.shinesGot),
                              static_cast<unsigned>(stage.shinesTotal));
                const float shW = measureTextWidth(shBuf, countH);
                rightCursor -= shW;
                const Color shColor = (stage.shinesGot == stage.shinesTotal)
                    ? kHealthGreen
                    : kEclipseGold;
                drawText(shBuf, rightCursor, topY + (stageTopRowH - countH) * 0.5f, countH, shColor);
                rightCursor -= smallIcon + 3.0f * uiScale;
                drawIcon(DiscIconId::Shine,
                         {rightCursor, topY + (stageTopRowH - smallIcon) * 0.5f, smallIcon, smallIcon},
                         kTextPrimary, kEclipseGold);
            } else if (stage.blueCoinsTotal == 0) {
                const float hubW = measureTextWidth("HUB / PAINTINGS", countH * 0.85f);
                drawText("HUB / PAINTINGS", rightCursor - hubW,
                         topY + (stageTopRowH - countH * 0.85f) * 0.5f,
                         countH * 0.85f, kTextMuted);
            }

            // Individual Shine Slots (Episode | 100-Coin | Hidden, plus Trade rows for Delfino Plaza)
            if (!stage.shineSlots.empty()) {
                const float slotsStartX = rowRect.x + innerPad + (stage.isCurrentStage ? 3.0f * uiScale : 0.0f);
                float slotY = topY + stageTopRowH + innerPad * 0.35f;
                const uint16_t perRow = std::max<uint16_t>(1, row.shineSlotsPerRow);

                auto drawGroup = [&](bool tradeOnly) {
                    uint16_t col = 0;
                    bool hadAny = false;
                    ShineCategory prevCat = ShineCategory::Episode;
                    float xCursor = slotsStartX;
                    for (const auto& slot : stage.shineSlots) {
                        if (slot.isBlueCoinTrade != tradeOnly) {
                            continue;
                        }
                        if (col >= perRow) {
                            col = 0;
                            slotY += slotRowH;
                            xCursor = slotsStartX;
                        } else if (hadAny && col > 0 && !tradeOnly && slot.category != prevCat) {
                            // Subtle vertical divider between Episode | 100-Coin | Hidden groups
                            fillRect({xCursor + 1.0f * uiScale, slotY + 2.0f * uiScale,
                                      1.0f, std::max(4.0f, slotSize - 4.0f * uiScale)},
                                     kPanelBorder);
                            xCursor += std::max(4.0f, 5.0f * uiScale);
                        }
                        drawTrackerShineSlot({xCursor, slotY, slotSize, slotSize}, slot, uiScale);
                        xCursor += slotSize + slotGap;
                        prevCat = slot.category;
                        hadAny = true;
                        ++col;
                    }
                    if (hadAny) {
                        slotY += slotRowH;
                    }
                };

                drawGroup(false);
                drawGroup(true);
            }
        }

        flush();
        if (gl.Scissor) {
            gl.Disable(kGL_SCISSOR_TEST);
        }

        // Scrollbar track & thumb
        fillRect(tabLayout.scrollbarTrackRect, kTrackBg);
        fillRect(tabLayout.scrollbarThumbRect,
                 trackerTab.isDragging() ? kEclipseGold : kPanelBorder);
    }

    void drawStatusToast(const Rect& card, float uiScale, const QuickDeckController& deck) {
        const float alpha = deck.statusToastAlpha();
        if (alpha <= 0.01f || deck.statusMessage().empty()) {
            return;
        }
        const float fontH = std::max(10.0f, 12.5f * uiScale);
        const float padX = std::max(10.0f, 14.0f * uiScale);
        const float toastH = std::max(24.0f, fontH * 2.0f);
        const float textW = measureTextWidth(deck.statusMessage(), fontH);
        const float toastW = std::min(card.w - 16.0f * uiScale, std::max(120.0f, textW + 2.0f * padX));
        const Rect toast{
            card.x + (card.w - toastW) * 0.5f,
            card.y + card.h - toastH - std::max(8.0f, 10.0f * uiScale),
            toastW,
            toastH,
        };
        fillRect(toast, rgbaHex(0x0B1022, 0.94f * alpha));
        strokeRect(toast, std::max(1.2f, 1.6f * uiScale), rgbaHex(0x36D7FF, 0.95f * alpha));
        drawTextCentered(deck.statusMessage(), toast, fontH, rgbaHex(0xF1F5FF, alpha));
    }

    void drawSettingsOverlay(const CompanionLayout& layout,
                             const Rect& card,
                             const CompanionSnapshot& snap,
                             const QuickDeckController& deck,
                             AutoDimPreset dimPreset,
                             MapOrientation mapOrientation) {
        const float uiScale = layout.uiScale;
        const float border = std::max(1.2f, 1.6f * uiScale);
        const SettingsOverlayLayout sl = deck.computeSettingsLayout(card, uiScale);

        fillRect(sl.card, rgbaHex(0x0D1324, 0.98f));
        strokeRect(sl.card, std::max(1.5f, 2.0f * uiScale), kEclipseGold);

        // Header Bar + Close Button
        fillRect(sl.headerBar, kPanelCard);
        strokeRect(sl.headerBar, border, kPanelBorder);
        const float hdrFont = std::max(11.0f, sl.headerBar.h * 0.42f);
        drawText("COMPANION SETTINGS",
                 sl.headerBar.x + std::max(8.0f, 10.0f * uiScale),
                 sl.headerBar.y + (sl.headerBar.h - hdrFont) * 0.5f,
                 hdrFont, kEclipseGold);

        const float btnFont = std::max(9.5f, sl.closeButton.h * 0.42f);
        fillRect(sl.closeButton, kTabActiveBg);
        strokeRect(sl.closeButton, border, kFluddCyan);
        drawTextCentered("CLOSE", sl.closeButton, btnFont, kFluddCyan);

        auto drawSettingRow = [&](const Rect& r, const char* label, const char* value, bool active, Color accent) {
            fillRect(r, active ? kTabActiveBg : kPanelCard);
            strokeRect(r, border, active ? accent : kPanelBorder);
            const float pad = std::max(8.0f, 10.0f * uiScale);
            const float rowFont = std::max(10.0f, r.h * 0.36f);
            drawText(label, r.x + pad, r.y + (r.h - rowFont) * 0.5f, rowFont, kTextPrimary);
            const float valW = measureTextWidth(value, rowFont);
            drawText(value, r.x + r.w - pad - valW, r.y + (r.h - rowFont) * 0.5f, rowFont, accent);
        };

        const bool isClean = (snap.effectiveTopHud == TopHudMode::CleanTop);
        drawSettingRow(sl.hudModeButton, "TOP HUD MODE",
                       isClean ? "CLEAN TOP (WII U)" : "CLASSIC TOP (3DS)",
                       isClean, isClean ? kFluddCyan : kEclipseAmber);

        const bool dimOn = (dimPreset != AutoDimPreset::Off);
        drawSettingRow(sl.autoDimButton, "AUTO-DIM TIMER", autoDimPresetLabel(dimPreset),
                       dimOn, dimOn ? kFluddCyan : kTextMuted);

        const bool headUp = (mapOrientation == MapOrientation::HeadingUp);
        drawSettingRow(sl.mapRotationButton, "MAP DEFAULT ROTATION",
                       headUp ? "HEADING-UP" : "NORTH-UP",
                       headUp, headUp ? kEclipseAmber : kFluddCyan);

        const bool expOn = deck.isExperimentalExactStatesEnabled();
        drawSettingRow(sl.experimentalExactButton, "EXPERIMENTAL EXACT SAVE STATES",
                       expOn ? "ENABLED [EXP]" : "OFF (PORTABLE ONLY)",
                       expOn, expOn ? kRedCoinTint : kTextMuted);

        // Prominent warning banner explaining risks of full-RAM Exact Save States
        fillRect(sl.experimentalWarningBanner, expOn ? rgbaHex(0x3D1A22, 0.96f) : rgbaHex(0x281D12, 0.94f));
        strokeRect(sl.experimentalWarningBanner, border, expOn ? kRedCoinTint : kEclipseAmber);
        const float warnFont = std::max(8.5f, sl.experimentalWarningBanner.h * 0.24f);
        const Rect warnTop{sl.experimentalWarningBanner.x, sl.experimentalWarningBanner.y + sl.experimentalWarningBanner.h * 0.14f,
                           sl.experimentalWarningBanner.w, sl.experimentalWarningBanner.h * 0.36f};
        const Rect warnBot{sl.experimentalWarningBanner.x, sl.experimentalWarningBanner.y + sl.experimentalWarningBanner.h * 0.52f,
                           sl.experimentalWarningBanner.w, sl.experimentalWarningBanner.h * 0.36f};
        drawTextCentered("WARNING: FULL-RAM EXACT STATES ARE EXPERIMENTAL ON ECLIPSE",
                         warnTop, warnFont, expOn ? kRedCoinTint : kEclipseAmber);
        drawTextCentered("MAY CAUSE AUDIO GLITCHES OR CRASHES - PORTABLE STATES RECOMMENDED",
                         warnBot, std::max(7.5f, warnFont * 0.88f), kTextMuted);

        drawStatusToast(card, uiScale, deck);
    }

    void drawQuickDeckTab(const CompanionLayout& layout,
                          const Rect& card,
                          const CompanionSnapshot& snap,
                          const QuickDeckController& deck,
                          AutoDimPreset dimPreset,
                          MapOrientation mapOrientation,
                          const QuickDeckSlotStore& slots) {
        if (deck.isSettingsOpen()) {
            drawSettingsOverlay(layout, card, snap, deck, dimPreset, mapOrientation);
            return;
        }

        const float uiScale = layout.uiScale;
        const float border = std::max(1.0f, 1.5f * uiScale);
        const QuickDeckLayout ql = deck.computeLayout(card, uiScale);

        // --- Row 1: Top HUD Mode | Auto-Dim | Settings ---
        {
            const bool isClean = (snap.effectiveTopHud == TopHudMode::CleanTop);
            fillRect(ql.hudModeButton, isClean ? kTabActiveBg : kPanelCard);
            strokeRect(ql.hudModeButton, border, isClean ? kFluddCyan : kEclipseAmber);
            const float r1Font = std::max(9.0f, ql.hudModeButton.h * 0.34f);
            drawTextCentered(isClean ? "HUD: CLEAN TOP" : "HUD: CLASSIC TOP",
                             ql.hudModeButton, r1Font, isClean ? kFluddCyan : kEclipseAmber);

            const bool dimOn = (dimPreset != AutoDimPreset::Off);
            fillRect(ql.autoDimButton, dimOn ? kTabActiveBg : kPanelCard);
            strokeRect(ql.autoDimButton, border, dimOn ? kFluddCyan : kPanelBorder);
            drawTextCentered(autoDimPresetLabel(dimPreset),
                             ql.autoDimButton, r1Font, dimOn ? kFluddCyan : kTextMuted);

            fillRect(ql.portSettingsButton, kPanelCard);
            strokeRect(ql.portSettingsButton, border, kEclipseGold);
            drawTextCentered("SETTINGS", ql.portSettingsButton, r1Font, kTextPrimary);
        }

        // --- Row 2: Reset Area | Return to Delfino Plaza (or inline Confirm / Cancel) ---
        if (deck.isHubConfirmPending()) {
            const Rect& banner = ql.hubConfirmBanner;
            fillRect(banner, rgbaHex(0x2D1622, 0.98f));
            strokeRect(banner, std::max(1.5f, 2.0f * uiScale), kRedCoinTint);

            const float pad = std::max(6.0f, 8.0f * uiScale);
            const float msgH = std::max(9.5f, banner.h * 0.34f);
            drawText("EXIT TO DELFINO PLAZA?",
                     banner.x + pad,
                     banner.y + (banner.h - msgH) * 0.5f,
                     msgH, kEclipseGold);

            const float btnFont = std::max(9.0f, ql.hubConfirmYesButton.h * 0.40f);
            fillRect(ql.hubConfirmYesButton, rgbaHex(0x9E2632, 1.0f));
            strokeRect(ql.hubConfirmYesButton, border, kRedCoinTint);
            drawTextCentered("CONFIRM", ql.hubConfirmYesButton, btnFont, kTextPrimary);

            fillRect(ql.hubConfirmCancelButton, kPanelCard);
            strokeRect(ql.hubConfirmCancelButton, border, kPanelBorder);
            drawTextCentered("CANCEL", ql.hubConfirmCancelButton, btnFont, kTextMuted);
        } else {
            const float r2Font = std::max(10.0f, ql.resetAreaButton.h * 0.34f);
            fillRect(ql.resetAreaButton, kPanelCard);
            strokeRect(ql.resetAreaButton, border, kEclipseAmber);
            drawTextCentered("RESET AREA", ql.resetAreaButton, r2Font, kEclipseAmber);

            fillRect(ql.returnHubButton, kPanelCard);
            strokeRect(ql.returnHubButton, border, kFluddCyan);
            drawTextCentered("RETURN TO PLAZA", ql.returnHubButton, r2Font, kFluddCyan);
        }

        // --- Row 3: Unlocked Character Switcher (or inline stage-reload confirmation) ---
        if (deck.isCharSwapConfirmPending()) {
            const Rect& banner = ql.charSwapConfirmBanner;
            const CharacterMeta& targetMeta = characterMeta(deck.pendingSwapCharacter());
            const Color accent = rgbaHex(targetMeta.accentHex, 1.0f);
            fillRect(banner, rgbaHex(0x261B36, 0.98f));
            strokeRect(banner, std::max(1.5f, 2.0f * uiScale), accent);

            const float pad = std::max(6.0f, 8.0f * uiScale);
            const float msgH = std::max(9.5f, banner.h * 0.34f);
            const std::string prompt = std::string("RELOAD STAGE AS ") + targetMeta.shortLabel + "?";
            drawText(prompt,
                     banner.x + pad,
                     banner.y + (banner.h - msgH) * 0.5f,
                     msgH, kEclipseGold);

            const float btnFont = std::max(9.0f, ql.charSwapConfirmYesButton.h * 0.40f);
            fillRect(ql.charSwapConfirmYesButton, rgbaHex(0x1C3B56, 1.0f));
            strokeRect(ql.charSwapConfirmYesButton, border, accent);
            drawTextCentered("CONFIRM", ql.charSwapConfirmYesButton, btnFont, kTextPrimary);

            fillRect(ql.charSwapConfirmCancelButton, kPanelCard);
            strokeRect(ql.charSwapConfirmCancelButton, border, kPanelBorder);
            drawTextCentered("CANCEL", ql.charSwapConfirmCancelButton, btnFont, kTextMuted);
        } else {
            const auto chars = buildQuickDeckCharacters(snap);
            for (int i = 0; i < kQuickDeckCharacterCount; ++i) {
                const Rect& box = ql.characterButtons[static_cast<size_t>(i)];
                const auto& entry = chars[static_cast<size_t>(i)];
                const CharacterMeta& cm = characterMeta(entry.id);
                const Color accent = rgbaHex(cm.accentHex, 1.0f);
                const Color bg = !entry.unlocked ? rgbaHex(0x0B0F1D, 0.90f)
                               : entry.active    ? kTabActiveBg
                                                 : kPanelCard;
                const Color brd = !entry.unlocked ? rgbaHex(0x1F2740, 0.85f)
                                : entry.active    ? accent
                                                  : kPanelBorder;
                fillRect(box, bg);
                strokeRect(box, entry.active ? std::max(1.5f, 2.0f * uiScale) : border, brd);

                const float pad = std::max(4.0f, 5.0f * uiScale);
                const float iconSz = std::min(box.h * 0.64f, box.w * 0.28f);
                const Rect iconR{box.x + pad, box.y + (box.h - iconSz) * 0.5f, iconSz, iconSz};
                const Color tint = entry.unlocked ? kTextPrimary : rgbaHex(0x556080, 0.35f);
                drawIcon(cm.icon, iconR, tint, entry.unlocked ? accent : rgbaHex(0x36405C, 0.5f));

                const Rect textBox{
                    iconR.x + iconR.w + pad * 0.5f,
                    box.y,
                    std::max(8.0f, box.w - iconR.w - pad * 2.0f),
                    box.h,
                };
                const float labelH = std::max(8.5f, box.h * 0.30f);
                drawTextCentered(entry.unlocked ? entry.shortLabel : "LOCKED",
                                 textBox, labelH,
                                 !entry.unlocked ? rgbaHex(0x5E6C8F, 0.78f)
                                 : entry.active  ? accent
                                                 : kTextPrimary);
            }
        }

        // --- Row 4: 3 Portable Save State Slots (with live screenshot thumbnails) ---
        for (int i = 0; i < kQuickDeckSaveSlots; ++i) {
            const QuickDeckSlotLayout& sl = ql.slots[static_cast<size_t>(i)];
            QuickDeckSlotInfo info;
            const bool occupied = slots.getSlot(i, info);

            fillRect(sl.card, kPanelCard);
            strokeRect(sl.card, border, occupied ? kEclipseGold : kPanelBorder);

            // Live screenshot thumbnail or clean empty frame
            fillRect(sl.thumbnailRect, kTrackBg);
            if (occupied && slotHasThumb[static_cast<size_t>(i)] && slotThumbTex[static_cast<size_t>(i)] != 0) {
                setTexture(slotThumbTex[static_cast<size_t>(i)]);
                pushQuad(sl.thumbnailRect.x + 1.0f, sl.thumbnailRect.y + 1.0f,
                         std::max(1.0f, sl.thumbnailRect.w - 2.0f),
                         std::max(1.0f, sl.thumbnailRect.h - 2.0f),
                         0.0f, 0.0f, 1.0f, 1.0f, kTextPrimary);
            } else {
                char slotLbl[24];
                std::snprintf(slotLbl, sizeof(slotLbl), occupied ? "SLOT %d" : "SLOT %d EMPTY", i + 1);
                drawTextCentered(slotLbl, sl.thumbnailRect,
                                 std::max(8.5f, sl.thumbnailRect.h * 0.22f),
                                 occupied ? kEclipseGold : kTextMuted);
            }
            strokeRect(sl.thumbnailRect, 1.0f, kPanelBorder);

            // Stage + timestamp metadata
            const float metaH = std::max(8.0f, sl.metaRect.h * 0.42f);
            if (occupied) {
                const std::string title = !info.stageName.empty()
                    ? info.stageName
                    : ("STAGE " + std::to_string(info.stageId));
                drawText(title, sl.metaRect.x, sl.metaRect.y, metaH, kTextPrimary);
                if (!info.timestampText.empty()) {
                    drawText(info.timestampText, sl.metaRect.x,
                             sl.metaRect.y + metaH + 1.0f, metaH * 0.85f, kTextMuted);
                }
            } else {
                drawText("PORTABLE SLOT", sl.metaRect.x, sl.metaRect.y, metaH, kTextMuted);
            }

            // Portable Save & Load buttons
            const float btnFont = std::max(8.5f, sl.saveButton.h * 0.42f);
            fillRect(sl.saveButton, kTabActiveBg);
            strokeRect(sl.saveButton, 1.0f, kEclipseGold);
            drawTextCentered("SAVE", sl.saveButton, btnFont, kEclipseGold);

            fillRect(sl.loadButton, occupied ? rgbaHex(0x163042, 1.0f) : kTrackBg);
            strokeRect(sl.loadButton, 1.0f, occupied ? kFluddCyan : rgbaHex(0x222A44, 0.8f));
            drawTextCentered("LOAD", sl.loadButton, btnFont,
                             occupied ? kFluddCyan : rgbaHex(0x52618A, 0.65f));

            // Experimental Exact Save/Load buttons ONLY when explicitly opted in via Settings
            if (deck.isExperimentalExactStatesEnabled() && sl.exactSaveButton.w > 0.0f) {
                const float exFont = std::max(7.5f, sl.exactSaveButton.h * 0.42f);
                fillRect(sl.exactSaveButton, rgbaHex(0x3A2116, 0.96f));
                strokeRect(sl.exactSaveButton, 1.0f, kEclipseAmber);
                drawTextCentered("EX SAVE", sl.exactSaveButton, exFont, kEclipseAmber);

                const bool exactReady = occupied && info.hasExact;
                fillRect(sl.exactLoadButton, exactReady ? rgbaHex(0x3D1B24, 0.96f) : kTrackBg);
                strokeRect(sl.exactLoadButton, 1.0f, exactReady ? kRedCoinTint : rgbaHex(0x222A44, 0.8f));
                drawTextCentered("EX LOAD", sl.exactLoadButton, exFont,
                                 exactReady ? kRedCoinTint : rgbaHex(0x52618A, 0.65f));
            }
        }

        // Compact warning strip ONLY when Experimental Exact Save States are enabled in Settings
        if (deck.isExperimentalExactStatesEnabled() && ql.experimentalWarningBanner.w > 0.0f) {
            const float rowFont = std::max(8.0f, ql.experimentalWarningBanner.h * 0.36f);
            fillRect(ql.experimentalWarningBanner, rgbaHex(0x382311, 0.96f));
            strokeRect(ql.experimentalWarningBanner, border, kEclipseAmber);
            drawTextCentered("EXPERIMENTAL EXACT STATES ACTIVE (DISABLE IN SETTINGS)",
                             ql.experimentalWarningBanner, rowFont, kEclipseAmber);
        }

        drawStatusToast(card, uiScale, deck);
    }

    void drawContentPane(const CompanionLayout& layout,
                         int surfH,
                         const CompanionSnapshot& snap,
                         const HudStripModel& hud,
                         CompanionTab activeTab,
                         const MapCameraState& mapCam,
                         TrackerTabController& trackerTab,
                         const QuickDeckController& quickDeck,
                         AutoDimPreset dimPreset,
                         const QuickDeckSlotStore& slots) {
        const float pad = std::max(8.0f, 12.0f * layout.uiScale);
        const Rect card = computeContentCard(layout);

        const float titleH = std::max(14.0f, 20.0f * layout.uiScale);
        const float bodyH = std::max(11.0f, 14.0f * layout.uiScale);

        // Context-aware overrides on Boot, Title, and File Select.
        if (snap.phase == GamePhase::Boot || snap.phase == GamePhase::Title) {
            fillRect(card, kPanelBg);
            strokeRect(card, std::max(1.0f, 1.5f * layout.uiScale), kPanelBorder);
            const float iconSize = std::min(card.w, card.h) * 0.22f;
            drawIcon(DiscIconId::Shine,
                     {card.x + (card.w - iconSize) * 0.5f, card.y + card.h * 0.22f, iconSize, iconSize},
                     kTextPrimary, kEclipseGold);
            drawTextCentered("SUPER MARIO ECLIPSE DS",
                             {card.x, card.y + card.h * 0.50f, card.w, titleH * 1.4f},
                             titleH, kEclipseGold);
            drawTextCentered(phaseLabel(snap.phase),
                             {card.x, card.y + card.h * 0.64f, card.w, bodyH * 1.4f},
                             bodyH, kTextMuted);
            return;
        }

        if (snap.phase == GamePhase::FileSelect) {
            fillRect(card, kPanelBg);
            strokeRect(card, std::max(1.0f, 1.5f * layout.uiScale), kPanelBorder);
            drawText("SAVE FILE SUMMARY", card.x + pad, card.y + pad, titleH, kEclipseGold);
            const float slotGap = pad * 0.7f;
            const float slotTop = card.y + pad + titleH + pad;
            const float slotH = std::max(24.0f, (card.y + card.h - pad - slotTop - 2.0f * slotGap) / 3.0f);
            for (size_t i = 0; i < kSaveSlotCount; ++i) {
                const Rect slotRect{card.x + pad, slotTop + i * (slotH + slotGap),
                                    card.w - 2.0f * pad, slotH};
                fillRect(slotRect, kPanelCard);
                strokeRect(slotRect, 1.5f, kPanelBorder);
                char line[96];
                if (snap.saveSlots[i].present) {
                    std::snprintf(line, sizeof(line), "FILE %u   SHINES %u/240   BLUE %u/420",
                                  static_cast<unsigned>(i + 1),
                                  static_cast<unsigned>(snap.saveSlots[i].totalShines),
                                  static_cast<unsigned>(snap.saveSlots[i].totalBlueCoins));
                } else {
                    std::snprintf(line, sizeof(line), "FILE %u   NEW ADVENTURE",
                                  static_cast<unsigned>(i + 1));
                }
                drawText(line, slotRect.x + pad, slotRect.y + (slotRect.h - bodyH) * 0.5f,
                         bodyH, kTextPrimary);
            }
            return;
        }

        if (activeTab == CompanionTab::Map) {
            drawInteractiveMapTab(layout, snap, mapCam);
            return;
        }
        if (activeTab == CompanionTab::QuickDeck) {
            drawQuickDeckTab(layout, card, snap, quickDeck, dimPreset, mapCam.orientation, slots);
            return;
        }

        fillRect(card, kPanelBg);
        strokeRect(card, std::max(1.0f, 1.5f * layout.uiScale), kPanelBorder);

        if (activeTab == CompanionTab::Tracker) {
            drawTrackerTab(layout, surfH, card, snap, trackerTab);
            return;
        }

        const char* tabTitle = "QUICK DECK";
        drawText(tabTitle, card.x + pad, card.y + pad, titleH, kEclipseGold);

        const std::string stageTitle = snap.stageName[0] != '\0'
            ? std::string(snap.stageName)
            : ("STAGE " + std::to_string(snap.stageId));
        drawText(stageTitle, card.x + pad, card.y + pad + titleH + pad * 0.6f, bodyH, kTextPrimary);

        const bool isClean = (snap.effectiveTopHud == TopHudMode::CleanTop);
        const Rect& toggleBox = layout.quickDeckHudToggle;
        fillRect(toggleBox, isClean ? kTabActiveBg : kPanelCard);
        strokeRect(toggleBox, 2.0f, isClean ? kFluddCyan : kEclipseAmber);
        const std::string hudModeStr = isClean
            ? "TOP HUD: CLEAN TOP (WII U)  [TAP]"
            : "TOP HUD: CLASSIC TOP (3DS)  [TAP]";
        drawTextCentered(hudModeStr, toggleBox, std::max(10.0f, bodyH * 0.95f),
                         isClean ? kFluddCyan : kEclipseAmber);
        drawText("CHARACTER: " + hud.characterName, card.x + pad,
                 toggleBox.y + toggleBox.h + pad, bodyH, kTextPrimary);
    }

    void drawTabBar(const CompanionLayout& layout, CompanionTab activeTab) {
        fillRect(layout.tabBar, kTabBg);
        fillRect({layout.tabBar.x, layout.tabBar.y, layout.tabBar.w, 2.0f}, kPanelBorder);

        const float fontH = std::max(11.0f, layout.tabMap.h * 0.34f);
        struct TabDef {
            Rect rect;
            const char* label;
            bool active;
            Color accent;
        };
        const TabDef tabs[4] = {
            {layout.tabMap, "MAP", activeTab == CompanionTab::Map, kEclipseGold},
            {layout.tabTracker, "TRACKER", activeTab == CompanionTab::Tracker, kEclipseGold},
            {layout.tabQuickDeck, "DECK", activeTab == CompanionTab::QuickDeck, kEclipseGold},
            {layout.tabOledOff, "OLED", false, kTextMuted},
        };
        for (const auto& t : tabs) {
            fillRect(t.rect, t.active ? kTabActiveBg : kPanelCard);
            strokeRect(t.rect, t.active ? 2.0f : 1.0f, t.active ? t.accent : kPanelBorder);
            if (t.active) {
                fillRect({t.rect.x + 6.0f, t.rect.y + t.rect.h - 4.0f,
                          std::max(2.0f, t.rect.w - 12.0f), 3.0f}, t.accent);
            }
            drawTextCentered(t.label, t.rect, fontH, t.active ? t.accent : kTextPrimary);
        }
    }

    struct CanvasAdapter final : ContextCanvas {
        Impl* impl;
        explicit CanvasAdapter(Impl* p) : impl(p) {}
        void fillRect(const Rect& r, ContextColor c) override {
            impl->fillRect(r, {c.r, c.g, c.b, c.a});
        }
        void strokeRect(const Rect& r, float thickness, ContextColor c) override {
            impl->strokeRect(r, thickness, {c.r, c.g, c.b, c.a});
        }
        void drawIcon(DiscIconId id, const Rect& r, ContextColor tint, ContextColor fallbackColor) override {
            impl->drawIcon(id, r, {tint.r, tint.g, tint.b, tint.a},
                           {fallbackColor.r, fallbackColor.g, fallbackColor.b, fallbackColor.a});
        }
        float measureTextWidth(const std::string& text, float height) const override {
            return impl->measureTextWidth(text, height);
        }
        void drawText(const std::string& text, float x, float y, float height, ContextColor c) override {
            impl->drawText(text, x, y, height, {c.r, c.g, c.b, c.a});
        }
        void drawTextCentered(const std::string& text, const Rect& box, float height, ContextColor c) override {
            impl->drawTextCentered(text, box, height, {c.r, c.g, c.b, c.a});
        }
    };
};

CompanionRenderer::CompanionRenderer() : impl_(new Impl()) {}

CompanionRenderer::~CompanionRenderer() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool CompanionRenderer::init(GlGetProcFn getProc) {
    if (!getProc) return false;
    if (impl_->initialized) return true;

    GlProcs& g = impl_->gl;
    bool ok = true;
    ok &= loadProc(getProc, "glViewport", g.Viewport);
    ok &= loadProc(getProc, "glScissor", g.Scissor);
    ok &= loadProc(getProc, "glClearColor", g.ClearColor);
    ok &= loadProc(getProc, "glClear", g.Clear);
    ok &= loadProc(getProc, "glEnable", g.Enable);
    ok &= loadProc(getProc, "glDisable", g.Disable);
    ok &= loadProc(getProc, "glBlendFunc", g.BlendFunc);
    ok &= loadProc(getProc, "glCreateShader", g.CreateShader);
    ok &= loadProc(getProc, "glShaderSource", g.ShaderSource);
    ok &= loadProc(getProc, "glCompileShader", g.CompileShader);
    ok &= loadProc(getProc, "glGetShaderiv", g.GetShaderiv);
    ok &= loadProc(getProc, "glGetShaderInfoLog", g.GetShaderInfoLog);
    ok &= loadProc(getProc, "glDeleteShader", g.DeleteShader);
    ok &= loadProc(getProc, "glCreateProgram", g.CreateProgram);
    ok &= loadProc(getProc, "glAttachShader", g.AttachShader);
    ok &= loadProc(getProc, "glLinkProgram", g.LinkProgram);
    ok &= loadProc(getProc, "glGetProgramiv", g.GetProgramiv);
    ok &= loadProc(getProc, "glGetProgramInfoLog", g.GetProgramInfoLog);
    ok &= loadProc(getProc, "glUseProgram", g.UseProgram);
    ok &= loadProc(getProc, "glDeleteProgram", g.DeleteProgram);
    ok &= loadProc(getProc, "glGetUniformLocation", g.GetUniformLocation);
    ok &= loadProc(getProc, "glUniform2f", g.Uniform2f);
    ok &= loadProc(getProc, "glUniform1i", g.Uniform1i);
    ok &= loadProc(getProc, "glGenVertexArrays", g.GenVertexArrays);
    ok &= loadProc(getProc, "glBindVertexArray", g.BindVertexArray);
    ok &= loadProc(getProc, "glDeleteVertexArrays", g.DeleteVertexArrays);
    ok &= loadProc(getProc, "glGenBuffers", g.GenBuffers);
    ok &= loadProc(getProc, "glBindBuffer", g.BindBuffer);
    ok &= loadProc(getProc, "glBufferData", g.BufferData);
    ok &= loadProc(getProc, "glDeleteBuffers", g.DeleteBuffers);
    ok &= loadProc(getProc, "glEnableVertexAttribArray", g.EnableVertexAttribArray);
    ok &= loadProc(getProc, "glVertexAttribPointer", g.VertexAttribPointer);
    ok &= loadProc(getProc, "glGenTextures", g.GenTextures);
    ok &= loadProc(getProc, "glBindTexture", g.BindTexture);
    ok &= loadProc(getProc, "glTexParameteri", g.TexParameteri);
    ok &= loadProc(getProc, "glTexImage2D", g.TexImage2D);
    ok &= loadProc(getProc, "glActiveTexture", g.ActiveTexture);
    ok &= loadProc(getProc, "glDeleteTextures", g.DeleteTextures);
    ok &= loadProc(getProc, "glDrawArrays", g.DrawArrays);
    if (!ok) {
        std::fprintf(stderr, "[eclipse-ds] failed to resolve required GL 3.3 / GLES 3.1 functions\n");
        return false;
    }

#if defined(__ANDROID__) || defined(ECLIPSE_DS_GLES)
    static const char* kVertSrc =
        "#version 310 es\n"
        "layout(location = 0) in vec2 aPos;\n"
        "layout(location = 1) in vec2 aUv;\n"
        "layout(location = 2) in vec4 aCol;\n"
        "uniform vec2 uScreen;\n"
        "out vec2 vUv;\n"
        "out vec4 vCol;\n"
        "void main() {\n"
        "  vec2 ndc = (aPos / uScreen) * 2.0 - 1.0;\n"
        "  gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);\n"
        "  vUv = aUv;\n"
        "  vCol = aCol;\n"
        "}\n";
    static const char* kFragSrc =
        "#version 310 es\n"
        "precision mediump float;\n"
        "in vec2 vUv;\n"
        "in vec4 vCol;\n"
        "uniform sampler2D uTex;\n"
        "out vec4 oColor;\n"
        "void main() {\n"
        "  oColor = texture(uTex, vUv) * vCol;\n"
        "}\n";
#else
    static const char* kVertSrc =
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPos;\n"
        "layout(location = 1) in vec2 aUv;\n"
        "layout(location = 2) in vec4 aCol;\n"
        "uniform vec2 uScreen;\n"
        "out vec2 vUv;\n"
        "out vec4 vCol;\n"
        "void main() {\n"
        "  vec2 ndc = (aPos / uScreen) * 2.0 - 1.0;\n"
        "  gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);\n"
        "  vUv = aUv;\n"
        "  vCol = aCol;\n"
        "}\n";
    static const char* kFragSrc =
        "#version 330 core\n"
        "in vec2 vUv;\n"
        "in vec4 vCol;\n"
        "uniform sampler2D uTex;\n"
        "out vec4 oColor;\n"
        "void main() {\n"
        "  oColor = texture(uTex, vUv) * vCol;\n"
        "}\n";
#endif

    GLuint vs = impl_->compileShader(kGL_VERTEX_SHADER, kVertSrc);
    GLuint fs = impl_->compileShader(kGL_FRAGMENT_SHADER, kFragSrc);
    if (!vs || !fs) {
        if (vs) g.DeleteShader(vs);
        if (fs) g.DeleteShader(fs);
        return false;
    }

    GLuint prog = g.CreateProgram();
    g.AttachShader(prog, vs);
    g.AttachShader(prog, fs);
    g.LinkProgram(prog);
    g.DeleteShader(vs);
    g.DeleteShader(fs);

    GLint linked = 0;
    g.GetProgramiv(prog, kGL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512] = {};
        g.GetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[eclipse-ds] shader link failed: %s\n", log);
        g.DeleteProgram(prog);
        return false;
    }

    impl_->program = prog;
    impl_->locScreenSize = g.GetUniformLocation(prog, "uScreen");
    impl_->locTex = g.GetUniformLocation(prog, "uTex");

    g.GenVertexArrays(1, &impl_->vao);
    g.BindVertexArray(impl_->vao);
    g.GenBuffers(1, &impl_->vbo);
    g.BindBuffer(kGL_ARRAY_BUFFER, impl_->vbo);
    g.EnableVertexAttribArray(0);
    g.VertexAttribPointer(0, 2, kGL_FLOAT, kGL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, x)));
    g.EnableVertexAttribArray(1);
    g.VertexAttribPointer(1, 2, kGL_FLOAT, kGL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, u)));
    g.EnableVertexAttribArray(2);
    g.VertexAttribPointer(2, 4, kGL_FLOAT, kGL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, r)));
    g.BindVertexArray(0);

    static const uint8_t kWhitePixel[4] = {255, 255, 255, 255};
    impl_->whiteTex = impl_->uploadRgbaTexture(0, 1, 1, kWhitePixel);
    impl_->initialized = true;
    return true;
}

void CompanionRenderer::shutdown() {
    if (!impl_ || !impl_->initialized) return;
    GlProcs& g = impl_->gl;
    if (impl_->whiteTex) {
        g.DeleteTextures(1, &impl_->whiteTex);
        impl_->whiteTex = 0;
    }
    for (GLuint& t : impl_->iconTex) {
        if (t) {
            g.DeleteTextures(1, &t);
            t = 0;
        }
    }
    for (GLuint& t : impl_->slotThumbTex) {
        if (t) {
            g.DeleteTextures(1, &t);
            t = 0;
        }
    }
    impl_->slotHasThumb.fill(false);
    impl_->uploadedSlotGen = 0;
    if (impl_->fontTex) {
        g.DeleteTextures(1, &impl_->fontTex);
        impl_->fontTex = 0;
    }
    if (impl_->mapTex) {
        g.DeleteTextures(1, &impl_->mapTex);
        impl_->mapTex = 0;
    }
    impl_->hasMapTex = false;
    impl_->mapFromCustom = false;
    impl_->uploadedMapGen = 0;
    if (impl_->vbo) {
        g.DeleteBuffers(1, &impl_->vbo);
        impl_->vbo = 0;
    }
    if (impl_->vao) {
        g.DeleteVertexArrays(1, &impl_->vao);
        impl_->vao = 0;
    }
    if (impl_->program) {
        g.DeleteProgram(impl_->program);
        impl_->program = 0;
    }
    impl_->hasFont = false;
    impl_->uploadedAssetGen = 0;
    impl_->initialized = false;
}

bool CompanionRenderer::isInitialized() const {
    return impl_ && impl_->initialized;
}

void CompanionRenderer::syncSnapshotState(const CompanionSnapshot& snapshot, float dtSeconds) {
    if (!hasSyncedPersistedSettings_) {
        hasSyncedPersistedSettings_ = true;
        const HudModeController& cfg = globalHudModeController();
        if (!cfg.configPath().empty()) {
            if (powerCtrl_.autoDimPreset() == AutoDimPreset::Off &&
                cfg.autoDimPreset() != AutoDimPreset::Off) {
                powerCtrl_.setAutoDimPreset(cfg.autoDimPreset());
            }
            mapCamera_.orientation = cfg.mapDefaultOrientation();
            if (cfg.experimentalExactStates() != quickDeck_.isExperimentalExactStatesEnabled()) {
                quickDeck_.setExperimentalExactStates(cfg.experimentalExactStates(), nullptr, nullptr);
            }
        }
    }
    hasSyncedSnapshot_ = true;
    lastRoute_ = routeContextView(snapshot);
    if (uiState_.oledOff != powerCtrl_.isOledOff()) {
        powerCtrl_.setOledOff(uiState_.oledOff);
    }
    powerCtrl_.update(snapshot, dtSeconds);
    uiState_.oledOff = powerCtrl_.isOledOff();
    quickDeck_.syncSnapshot(snapshot);
    quickDeck_.tick(dtSeconds);
}

void CompanionRenderer::render(int width, int height,
                               const CompanionSnapshot& snapshot,
                               const DiscAssetStore& assets) {
    render(width, height, snapshot, assets, globalStageMapStore());
}

void CompanionRenderer::render(int width, int height,
                               const CompanionSnapshot& snapshot,
                               const DiscAssetStore& assets,
                               const StageMapStore& mapStore) {
    if (!impl_ || !impl_->initialized || width <= 0 || height <= 0) return;

    impl_->surfaceWidth = width;
    impl_->surfaceHeight = height;

    const auto now = std::chrono::steady_clock::now();
    float dtSeconds = 1.0f / 60.0f;
    if (hasRenderTimestamp_) {
        const std::chrono::duration<float> elapsed = now - lastRenderTime_;
        dtSeconds = std::clamp(elapsed.count(), 0.0f, 0.1f);
    }
    lastRenderTime_ = now;
    hasRenderTimestamp_ = true;

    syncSnapshotState(snapshot, dtSeconds);

    GlProcs& g = impl_->gl;
    g.Viewport(0, 0, width, height);
    g.Disable(kGL_DEPTH_TEST);
    g.Disable(kGL_SCISSOR_TEST);
    g.Disable(kGL_CULL_FACE);

    // Pure-black OLED Screen Off mode: zero pixels lit on AMOLED, tap anywhere to wake.
    if (powerCtrl_.isPureBlack()) {
        g.ClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        g.Clear(kGL_COLOR_BUFFER_BIT);
        return;
    }

    impl_->syncDiscAssets(assets);
    impl_->syncSlotThumbnails(globalQuickDeckSlots());
    impl_->syncStageMap(mapStore);

    const StageMapBounds activeBounds = impl_->hasMapTex ? impl_->mapBounds : StageMapBounds{};
    syncMapCameraToSnapshot(mapCamera_, snapshot, activeBounds);

    g.ClearColor(kBgOled.r, kBgOled.g, kBgOled.b, 1.0f);
    g.Clear(kGL_COLOR_BUFFER_BIT);

    g.Enable(kGL_BLEND);
    g.BlendFunc(kGL_SRC_ALPHA, kGL_ONE_MINUS_SRC_ALPHA);
    g.UseProgram(impl_->program);
    g.Uniform2f(impl_->locScreenSize, static_cast<float>(width), static_cast<float>(height));
    g.Uniform1i(impl_->locTex, 0);

    impl_->batch.clear();
    impl_->currentTex = impl_->whiteTex;

    Impl::CanvasAdapter ctxCanvas(impl_);
    if (lastRoute_.view == ContextViewKind::TitleBanner) {
        const ContextFooterLayout footerLayout = computeContextFooterLayout(width, height);
        renderTitleContextView(ctxCanvas, footerLayout, buildTitleViewModel(snapshot),
                               powerCtrl_.autoDimPreset());
    } else if (lastRoute_.view == ContextViewKind::FileSelectSummary) {
        const ContextFooterLayout footerLayout = computeContextFooterLayout(width, height);
        renderFileSelectContextView(ctxCanvas, footerLayout, buildFileSelectViewModel(snapshot),
                                    powerCtrl_.autoDimPreset());
    } else {
        const CompanionLayout layout = computeCompanionLayout(width, height);
        const HudStripModel hud = buildHudStripModel(snapshot);
        impl_->drawHudStrip(layout, hud);
        impl_->drawContentPane(layout, height, snapshot, hud, uiState_.activeTab, mapCamera_, trackerTab_,
                               quickDeck_, powerCtrl_.autoDimPreset(), globalQuickDeckSlots());
        impl_->drawTabBar(layout, uiState_.activeTab);
        if (lastRoute_.isTransitionOrCutscene) {
            renderTransitionBadge(ctxCanvas, layout, lastRoute_);
        }
    }

    // Smooth synchronized dimming for cutscenes, fades, and inactivity auto-dim.
    const float dimAlpha = powerCtrl_.dimOverlayAlpha();
    if (dimAlpha > 0.005f) {
        impl_->fillRect({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)},
                        {0.0f, 0.0f, 0.0f, dimAlpha});
    }

    impl_->flush();
}

bool CompanionRenderer::onTap(int width, int height, float x, float y, CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff != powerCtrl_.isOledOff()) {
        powerCtrl_.setOledOff(uiState_.oledOff);
    }

    const bool isContextView = (lastRoute_.view != ContextViewKind::GameplayTabs);
    if (isContextView) {
        const ContextFooterLayout footer = computeContextFooterLayout(width, height);
        const bool hitOledOff = footer.oledOffButton.contains(x, y);
        const OledTouchResult res = powerCtrl_.handleTouch(hitOledOff);
        uiState_.oledOff = powerCtrl_.isOledOff();
        if (res.consumed) {
            return true;
        }
        if (footer.autoDimButton.contains(x, y)) {
            powerCtrl_.cycleAutoDimPreset();
            return true;
        }
        return res.outcome == OledTouchOutcome::RestoredFromAutoDim;
    }

    const CompanionLayout layout = computeCompanionLayout(width, height);
    const bool hitOledOff = layout.tabOledOff.contains(x, y);
    const OledTouchResult res = powerCtrl_.handleTouch(hitOledOff);
    uiState_.oledOff = powerCtrl_.isOledOff();
    if (res.consumed) {
        return true;
    }
    const CompanionTab prevTab = uiState_.activeTab;
    if (!hitOledOff && uiState_.handleTap(layout, x, y)) {
        if (prevTab == CompanionTab::QuickDeck && uiState_.activeTab != CompanionTab::QuickDeck) {
            quickDeck_.cancelPendingModals();
        }
        if (uiState_.activeTab == CompanionTab::Tracker && prevTab != CompanionTab::Tracker) {
            const Rect card = computeContentCard(layout);
            trackerTab_.onTabActivated(bridge.readSnapshot(), card, layout.uiScale);
        }
        return true;
    }
    if (!hitOledOff && uiState_.activeTab == CompanionTab::QuickDeck) {
        const Rect card = computeContentCard(layout);
        const CompanionSnapshot snap = bridge.readSnapshot();
        if (quickDeck_.onTap(card, layout.uiScale, x, y, snap, bridge, powerCtrl_,
                             globalQuickDeckSlots(), &mapCamera_, &globalHudModeController())) {
            return true;
        }
    }
    if (!hitOledOff && uiState_.activeTab == CompanionTab::Map) {
        const CompanionSnapshot snap = bridge.readSnapshot();
        StageMapBounds bounds{};
        if (!globalStageMapStore().getActiveBounds(bounds)) {
            bounds = StageMapBounds{};
        }
        const MapTabLayout mapLayout = computeMapTabLayout(layout.content, layout.uiScale);
        if (handleMapTabTap(mapCamera_, mapLayout, x, y, snap, bounds)) {
            return true;
        }
    }
    return res.outcome == OledTouchOutcome::RestoredFromAutoDim;
}

bool CompanionRenderer::onPointerDown(int width, int height, float x, float y, CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff || lastRoute_.view != ContextViewKind::GameplayTabs) {
        return false;
    }
    if (uiState_.activeTab == CompanionTab::Tracker) {
        const CompanionLayout layout = computeCompanionLayout(width, height);
        const Rect card = computeContentCard(layout);
        return trackerTab_.onPointerDown(card, layout.uiScale, x, y);
    }
    return false;
}

bool CompanionRenderer::onPointerMove(int width, int height, float x, float y, CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff || lastRoute_.view != ContextViewKind::GameplayTabs) {
        return false;
    }
    if (uiState_.activeTab == CompanionTab::Tracker) {
        const CompanionLayout layout = computeCompanionLayout(width, height);
        const Rect card = computeContentCard(layout);
        const TrackerProgressSnapshot progress = buildTrackerProgress(bridge.readSnapshot());
        return trackerTab_.onPointerMove(card, layout.uiScale, x, y, progress);
    }
    return false;
}

void CompanionRenderer::onPointerUp() {
    trackerTab_.onPointerUp();
}

bool CompanionRenderer::onPointerEvent(int width,
                                       int height,
                                       int32_t pointerId,
                                       PointerAction action,
                                       float x,
                                       float y,
                                       CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff != powerCtrl_.isOledOff()) {
        powerCtrl_.setOledOff(uiState_.oledOff);
    }
    if (powerCtrl_.isOledOff()) {
        if (action == PointerAction::Up) {
            onTap(width, height, x, y, bridge);
            gestures_.reset();
            return true;
        }
        return true;
    }

    if (lastRoute_.view == ContextViewKind::GameplayTabs &&
        uiState_.activeTab == CompanionTab::Tracker) {
        if (action == PointerAction::Down) {
            if (gestures_.activePointerCount() == 0) {
                onPointerDown(width, height, x, y, bridge);
            } else {
                onPointerUp();
            }
        } else if (action == PointerAction::Move) {
            if (gestures_.activePointerCount() == 1) {
                onPointerMove(width, height, x, y, bridge);
            }
        } else if (action == PointerAction::Up || action == PointerAction::Cancel) {
            onPointerUp();
        }
    }

    const MapGestureOutput g = gestures_.onPointer(pointerId, action, x, y);
    if (g.isTap) {
        return onTap(width, height, g.tapX, g.tapY, bridge);
    }

    if (lastRoute_.view == ContextViewKind::GameplayTabs &&
        uiState_.activeTab == CompanionTab::Map &&
        (g.isPan || g.isPinch)) {
        powerCtrl_.handleTouch(false);
        uiState_.oledOff = powerCtrl_.isOledOff();
        const CompanionLayout layout = computeCompanionLayout(width, height);
        const MapTabLayout mapLayout = computeMapTabLayout(layout.content, layout.uiScale);
        const CompanionSnapshot snap = bridge.readSnapshot();
        StageMapBounds bounds{};
        if (!globalStageMapStore().getActiveBounds(bounds)) {
            bounds = StageMapBounds{};
        }
        if (g.isPan) {
            panMapCameraScreenDelta(mapCamera_, g.panDx, g.panDy,
                                    mapLayout.mapViewport, bounds, snap.playerYawRad);
        }
        if (g.isPinch) {
            zoomMapCamera(mapCamera_, g.pinchScale, g.pinchCenterX, g.pinchCenterY,
                          mapLayout.mapViewport, bounds, snap.playerYawRad);
        }
        return true;
    }
    return g.consumed;
}

bool CompanionRenderer::onScrollWheel(int width, int height, float deltaY, CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff || lastRoute_.view != ContextViewKind::GameplayTabs) {
        return false;
    }
    if (uiState_.activeTab == CompanionTab::Tracker) {
        const CompanionLayout layout = computeCompanionLayout(width, height);
        const Rect card = computeContentCard(layout);
        const TrackerProgressSnapshot progress = buildTrackerProgress(bridge.readSnapshot());
        return trackerTab_.onScrollWheel(card, layout.uiScale, deltaY, progress);
    }
    return false;
}

bool CompanionRenderer::onScrollWheel(int width,
                                      int height,
                                      float x,
                                      float y,
                                      float wheelDeltaY,
                                      CompanionBridge& bridge) {
    if (!hasSyncedSnapshot_) {
        lastRoute_ = routeContextView(bridge.readSnapshot());
    }
    if (uiState_.oledOff || lastRoute_.view != ContextViewKind::GameplayTabs) {
        return false;
    }
    if (uiState_.activeTab == CompanionTab::Tracker) {
        return onScrollWheel(width, height, wheelDeltaY, bridge);
    }
    if (uiState_.activeTab != CompanionTab::Map) {
        return false;
    }
    const CompanionLayout layout = computeCompanionLayout(width, height);
    const MapTabLayout mapLayout = computeMapTabLayout(layout.content, layout.uiScale);
    if (!mapLayout.mapViewport.contains(x, y)) {
        return false;
    }
    const MapGestureOutput g = gestures_.onWheel(x, y, wheelDeltaY);
    if (!g.isPinch) return false;
    powerCtrl_.handleTouch(false);
    uiState_.oledOff = powerCtrl_.isOledOff();
    const CompanionSnapshot snap = bridge.readSnapshot();
    StageMapBounds bounds{};
    if (!globalStageMapStore().getActiveBounds(bounds)) {
        bounds = StageMapBounds{};
    }
    zoomMapCamera(mapCamera_, g.pinchScale, g.pinchCenterX, g.pinchCenterY,
                  mapLayout.mapViewport, bounds, snap.playerYawRad);
    return true;
}

}  // namespace eclipse_ds
