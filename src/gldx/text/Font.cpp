module;

#include "gldx/gmf.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef GLDX_NO_FREETYPE
#include <stb_truetype.h>
#else
// ft2build.h is FreeType's documented entry point (it pins the ABI version and
// pulls ftheader.h); the face API is then spelled as a plain path rather than
// through the `#include FT_FREETYPE_H` macro idiom, because a macro-expanded
// include is one more thing the module dependency scanner has to resolve.
#include <ft2build.h>
#include <freetype/freetype.h>
#endif

module gldx;

namespace gldx {

namespace {

// The shortlist the HUD demos each carried a private copy of. A stock install
// has at least one of these, and the order prefers a monospace face because the
// panel is a column of numbers: proportional digits make a live counter jitter.
const char* const kSystemFonts[] = {
    "/System/Library/Fonts/Menlo.ttc",
    "/System/Library/Fonts/Helvetica.ttc",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "C:/Windows/Fonts/consola.ttf",
    "C:/Windows/Fonts/arial.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
};

// Extra codepoints opt into faces that can cover CJK UI text. The original
// list above remains the only candidate list for ASCII-only callers.
const char* const kCjkSystemFonts[] = {
    "/System/Library/Fonts/PingFang.ttc",
    "/System/Library/Fonts/STHeiti Light.ttc",
    "/System/Library/Fonts/STHeiti Medium.ttc",
    "/System/Library/Fonts/Supplemental/Songti.ttc",
    "C:/Windows/Fonts/msyh.ttc",
    "C:/Windows/Fonts/msyhbd.ttc",
    "C:/Windows/Fonts/simhei.ttf",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc",
    "/usr/share/fonts/noto-cjk/NotoSerifCJK-Regular.ttc",
};

// Malformed input consumes only its lead byte, so a following valid ASCII
// byte is never swallowed. Callers skip sequences for which this returns false.
bool DecodeUtf8(std::string_view text, std::size_t& offset, int& codepoint) noexcept {
    const auto first = static_cast<unsigned char>(text[offset]);
    if (first < 0x80) {
        codepoint = first;
        ++offset;
        return true;
    }

    int length = 0;
    std::uint32_t value = 0;
    std::uint32_t minimum = 0;
    if (first >= 0xC2 && first <= 0xDF) {
        length = 2; value = first & 0x1Fu; minimum = 0x80;
    } else if (first >= 0xE0 && first <= 0xEF) {
        length = 3; value = first & 0x0Fu; minimum = 0x800;
    } else if (first >= 0xF0 && first <= 0xF4) {
        length = 4; value = first & 0x07u; minimum = 0x10000;
    } else {
        ++offset;
        return false;
    }

    if (text.size() - offset < static_cast<std::size_t>(length)) {
        ++offset;
        return false;
    }
    for (int i = 1; i < length; ++i) {
        const auto next = static_cast<unsigned char>(text[offset + static_cast<std::size_t>(i)]);
        if ((next & 0xC0u) != 0x80u) {
            ++offset;
            return false;
        }
        value = (value << 6) | (next & 0x3Fu);
    }
    if (value < minimum || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
        ++offset;
        return false;
    }

    codepoint = static_cast<int>(value);
    offset += static_cast<std::size_t>(length);
    return true;
}

std::vector<int> CollectCodepoints(std::string_view utf8Extra) {
    std::vector<int> codepoints;
    codepoints.reserve(static_cast<std::size_t>(Font::kNumGlyphs) + utf8Extra.size() / 2);
    for (int cp = Font::kFirstChar; cp <= Font::kLastChar; ++cp) codepoints.push_back(cp);

    // ASCII controls remain layout controls, not atlas entries. Valid non-ASCII
    // codepoints are sorted and deduplicated for deterministic atlas contents.
    std::size_t offset = 0;
    int cp = 0;
    while (offset < utf8Extra.size()) {
        if (DecodeUtf8(utf8Extra, offset, cp) && cp > 0x7F) codepoints.push_back(cp);
    }
    const auto extraBegin = codepoints.begin() + Font::kNumGlyphs;
    std::sort(extraBegin, codepoints.end());
    codepoints.erase(std::unique(extraBegin, codepoints.end()), codepoints.end());
    return codepoints;
}

bool HasAllExtraGlyphs(const Font& font, std::string_view utf8Extra) noexcept {
    std::size_t offset = 0;
    int cp = 0;
    while (offset < utf8Extra.size()) {
        if (!DecodeUtf8(utf8Extra, offset, cp) || cp <= 0x7F) continue;
        const Font::Glyph* g = font.glyph(cp);
        if (!g || !g->valid) return false;
    }
    return true;
}

std::string MissingGlyph(int codepoint) {
    return "Font: missing glyph for codepoint " + std::to_string(codepoint);
}

} // namespace

std::expected<void, std::string> Font::LoadFromFile(const std::string& path, float pixelSize,
                                                    std::string_view utf8Extra) {
    RenderContext::AssertRenderThread("Font::LoadFromFile");
    if (!std::isfinite(pixelSize) || pixelSize < 1.0f || pixelSize > static_cast<float>(kAtlasH))
        return std::unexpected("Font: invalid pixel size");

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return std::unexpected("Font: cannot open " + path);
    const std::streamoff size = file.tellg();
    // tellg() yields -1 for a non-seekable stream; a crafted or oversized file
    // must never drive an unbounded allocation (crash / DoS). Bound it first.
    // CJK collections commonly exceed the old 64 MB ASCII-era limit.
    constexpr std::streamoff kMaxFontBytes = 256LL * 1024 * 1024;  // 256 MB sanity limit
    if (size <= 0 || size > kMaxFontBytes)
        return std::unexpected("Font: invalid or oversized font file " + path);
    file.seekg(0, std::ios::beg);
    std::vector<unsigned char> data(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char*>(data.data()), size))
        return std::unexpected("Font: cannot read " + path);

    const std::vector<int> codepoints = CollectCodepoints(utf8Extra);
    loaded_ = false;
    std::fill_n(glyphs_, kNumGlyphs, Glyph{});
    extraGlyphs_.clear();
    extraGlyphs_.reserve(codepoints.size() - static_cast<std::size_t>(kNumGlyphs));

    // Stage A: whatever rasteriser this build was configured with fills a
    // single-channel coverage atlas and the glyph tables that index it.
    std::vector<unsigned char> coverage(static_cast<std::size_t>(kAtlasW) * kAtlasH, 0);
    if (auto baked = Bake(data, pixelSize, codepoints, coverage); !baked) return baked;

    // Convert single-channel coverage -> RGBA (white, alpha = coverage) so the
    // shared sprite shader's `color * texture(...)` yields tinted text.
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(kAtlasW) * kAtlasH * 4);
    for (int i = 0; i < kAtlasW * kAtlasH; ++i) {
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = coverage[i];
    }

    Texture2DDesc desc;
    desc.width = kAtlasW;
    desc.height = kAtlasH;
    desc.channels = 4;
    desc.srgb = false;          // coverage is linear alpha, not colour
    desc.pixels = std::move(rgba);
    atlas_.Upload(desc);        // Stage B (render thread)
    if (std::getenv("GLDX_FONT_DUMP")) {
        // Dump the coverage atlas so glyph rasterisation can be inspected.
        // Use the platform temp directory rather than a hard-coded "/tmp":
        // Windows has no such path, so the hook would silently do nothing there.
        std::error_code ec;
        const auto dir = std::filesystem::temp_directory_path(ec);
        const auto base = ec ? std::filesystem::path(".") : dir;
        if (std::FILE* file = std::fopen((base / "font-atlas.pgm").string().c_str(), "wb")) {
            std::fprintf(file, "P5\n%d %d\n255\n", kAtlasW, kAtlasH);
            std::fwrite(coverage.data(), 1, coverage.size(), file);
            std::fclose(file);
        }
        if (std::FILE* file = std::fopen((base / "font-metrics.txt").string().c_str(), "w")) {
            std::fprintf(file, "ascent=%.3f lineGap=%.3f bakeSize=%.3f\n", ascent_, lineGap_, bakeSize_);
            for (const auto& [cp, g] : extraGlyphs_) {
                std::fprintf(file, "cp=%d valid=%d w=%.1f h=%.1f xoff=%.2f yoff=%.2f adv=%.2f u=(%.4f,%.4f,%.4f,%.4f)\n",
                             cp, g.valid ? 1 : 0, g.w, g.h, g.xoff, g.yoff, g.advance,
                             g.u0, g.v0, g.u1, g.v1);
            }
            std::fclose(file);
        }
    }

    loaded_ = atlas_.valid();
    if (!loaded_) return std::unexpected("Font: atlas upload failed");
    return {};
}

std::expected<void, std::string> Font::LoadSystem(float pixelSize, std::string_view utf8Extra) {
    if (loaded_ && HasAllExtraGlyphs(*this, utf8Extra)) return {};
    std::string tried = "Font: none of the system fonts loaded:";
    const auto tryFonts = [&](const char* const* paths, std::size_t count) -> bool {
        for (std::size_t i = 0; i < count; ++i) {
            if (LoadFromFile(paths[i], pixelSize, utf8Extra)) return true;
            tried += " ";
            tried += paths[i];
        }
        return false;
    };
    if (!utf8Extra.empty() &&
        tryFonts(kCjkSystemFonts, sizeof(kCjkSystemFonts) / sizeof(kCjkSystemFonts[0]))) return {};
    if (tryFonts(kSystemFonts, sizeof(kSystemFonts) / sizeof(kSystemFonts[0]))) return {};
    return std::unexpected(tried);
}

#ifdef GLDX_NO_FREETYPE

const char* Font::backend() noexcept { return "stb_truetype"; }

std::expected<void, std::string> Font::Bake(const std::vector<unsigned char>& data,
                                            float pixelSize,
                                            const std::vector<int>& codepoints,
                                            std::vector<unsigned char>& coverage) {
    stbtt_fontinfo font;
    const int offset = stbtt_GetFontOffsetForIndex(data.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&font, data.data(), offset))
        return std::unexpected("Font: unrecognised font file");

    // Requested extras must not silently become .notdef. Preserve the original
    // tolerant ASCII behaviour for arbitrary fonts.
    for (std::size_t i = static_cast<std::size_t>(kNumGlyphs); i < codepoints.size(); ++i) {
        if (stbtt_FindGlyphIndex(&font, codepoints[i]) == 0)
            return std::unexpected(MissingGlyph(codepoints[i]));
    }

    std::vector<stbtt_packedchar> baked(codepoints.size());
    std::memset(baked.data(), 0, sizeof(stbtt_packedchar) * baked.size());

    stbtt_pack_context pc;
    if (!stbtt_PackBegin(&pc, coverage.data(), kAtlasW, kAtlasH, 0, 1, nullptr))
        return std::unexpected("Font: atlas PackBegin failed");
    stbtt_PackSetOversampling(&pc, 2, 2);
    const int bakedSize = static_cast<int>(pixelSize);
    // Keep the exact original ASCII pack call. Extra codepoints use stb's
    // sparse array form in the same context and therefore the same atlas.
    if (!stbtt_PackFontRange(&pc, data.data(), 0, static_cast<float>(bakedSize),
                             kFirstChar, kNumGlyphs, baked.data())) {
        stbtt_PackEnd(&pc);
        return std::unexpected("Font: atlas overflow (glyphs do not fit)");
    }
    if (codepoints.size() > static_cast<std::size_t>(kNumGlyphs)) {
        std::vector<int> extra(codepoints.begin() + kNumGlyphs, codepoints.end());
        stbtt_pack_range range{};
        range.font_size = static_cast<float>(bakedSize);
        range.array_of_unicode_codepoints = extra.data();
        range.num_chars = static_cast<int>(extra.size());
        range.chardata_for_range = baked.data() + kNumGlyphs;
        if (!stbtt_PackFontRanges(&pc, data.data(), 0, &range, 1)) {
            stbtt_PackEnd(&pc);
            return std::unexpected("Font: atlas overflow (glyphs do not fit)");
        }
    }
    stbtt_PackEnd(&pc);

    bakeSize_ = static_cast<float>(bakedSize);
    int a, d, lg;
    stbtt_GetFontVMetrics(&font, &a, &d, &lg);
    const float scale = stbtt_ScaleForPixelHeight(&font, bakeSize_);
    ascent_   = a * scale;
    lineGap_  = (a - d + lg) * scale;   // full line advance in bake pixels

    for (std::size_t i = 0; i < codepoints.size(); ++i) {
        const stbtt_packedchar& b = baked[i];
        const int codepoint = codepoints[i];
        Glyph& g = (codepoint >= kFirstChar && codepoint <= kLastChar)
                       ? glyphs_[codepoint - kFirstChar]
                       : extraGlyphs_[codepoint];
        // b.x0/y0/x1/y1 are unsigned-short bitmap pixels in this stb version; divide
        // in float or the result truncates to 0 and every glyph samples atlas (0,0).
        g.u0 = static_cast<float>(b.x0) / kAtlasW; g.v0 = static_cast<float>(b.y0) / kAtlasH;
        g.u1 = static_cast<float>(b.x1) / kAtlasW; g.v1 = static_cast<float>(b.y1) / kAtlasH;
        g.xoff = b.xoff; g.yoff = b.yoff;
        // Quad size must be the glyph's box in BAKE pixels, not the atlas
        // footprint. With PackSetOversampling(2,2) the atlas box (x1-x0) is
        // twice the bake-space box; using it stretched every glyph ~2x so
        // neighbours overlapped into an unreadable smear. xoff2-xoff is the
        // true bake-space extent (stb already divides it back out), while the
        // UV above still spans the full oversampled atlas cell.
        g.w = b.xoff2 - b.xoff;
        g.h = b.yoff2 - b.yoff;
        g.advance = b.xadvance;
        g.valid = true;
    }
    return {};
}

#else

const char* Font::backend() noexcept { return "freetype"; }

namespace {

// Transparent gutter around each atlas cell. The sprite sampler is GL_LINEAR
// with mipmaps, so a texel of ink right on a cell edge would mix the
// neighbour's coverage into it; two zero texels absorb the filter footprint at
// every mip level down to where the whole atlas starts blurring together.
constexpr int kCellPad = 2;

// RAII wrappers: every early return below has to give the library and the face
// back, and neither is recoverable by hand if one of two paths forgets it.
struct Library {
    FT_Library handle = nullptr;
    Library() = default;
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;
    ~Library() { if (handle) FT_Done_FreeType(handle); }
};

struct Face {
    FT_Face handle = nullptr;
    Face() = default;
    Face(const Face&) = delete;
    Face& operator=(const Face&) = delete;
    ~Face() { if (handle) FT_Done_Face(handle); }
};

// 26.6 fixed-point pixel -> float, the unit FreeType reports outlines in.
constexpr float ToPixels(FT_Pos v) { return static_cast<float>(v) / 64.0f; }

} // namespace

std::expected<void, std::string> Font::Bake(const std::vector<unsigned char>& data,
                                            float pixelSize,
                                            const std::vector<int>& codepoints,
                                            std::vector<unsigned char>& coverage) {
    Library lib;
    if (FT_Init_FreeType(&lib.handle))
        return std::unexpected("Font: FT_Init_FreeType failed");

    Face face;
    // The bytes stay owned by the caller's vector, which outlives this call -
    // FT_New_Memory_Face only borrows them, so there is nothing to free here
    // and no second copy of a font that can legitimately be tens of MB.
    if (FT_New_Memory_Face(lib.handle, data.data(), static_cast<FT_Long>(data.size()), 0,
                           &face.handle))
        return std::unexpected("Font: unrecognised font file");

    const int bakedSize = static_cast<int>(pixelSize);
    if (FT_Set_Pixel_Sizes(face.handle, 0, static_cast<FT_UInt>(bakedSize)))
        return std::unexpected("Font: FT_Set_Pixel_Sizes failed");
    bakeSize_ = static_cast<float>(bakedSize);

    // Same convention as the stb path: ascent and the full line advance in bake
    // pixels, so TextRenderer's baseline math and every HUD's line spacing are
    // unchanged by the switch. metrics.height is already ascent - descent +
    // line_gap, which is what stb's (a - d + lg) * scale computes.
    ascent_  = ToPixels(face.handle->size->metrics.ascender);
    lineGap_ = ToPixels(face.handle->size->metrics.height);

    // NO_HINTING on purpose. Full hinting runs the font's own bytecode or the
    // autohinter, both of which snap outlines to the pixel grid and can shift a
    // stem by a texel between platforms; the HUD is drawn scaled down from the
    // bake size anyway, so the grid alignment buys nothing that the filter
    // would not undo. Unhinted outlines rasterise bit-identically everywhere.
    constexpr FT_Int32 kLoadFlags = FT_LOAD_RENDER | FT_LOAD_NO_HINTING | FT_LOAD_TARGET_NORMAL;

    // Shelf packer, codepoints in order. Unlike stb's packer the cell size is
    // known before anything is placed, which is what makes the overflow check
    // below exact rather than "it failed somewhere in the range".
    int penX = kCellPad, penY = kCellPad, rowH = 0;
    for (const int codepoint : codepoints) {
        Glyph& g = (codepoint >= kFirstChar && codepoint <= kLastChar)
                       ? glyphs_[codepoint - kFirstChar]
                       : extraGlyphs_[codepoint];

        const FT_UInt index = FT_Get_Char_Index(face.handle, static_cast<FT_UInt32>(codepoint));
        if (index == 0 && codepoint > 0x7F) return std::unexpected(MissingGlyph(codepoint));
        // Index 0 is .notdef. Preserve the original ASCII behaviour for a face
        // that lacks one of the printable characters.
        if (FT_Load_Glyph(face.handle, index, kLoadFlags))
            return std::unexpected("Font: FT_Load_Glyph failed for codepoint " +
                                   std::to_string(codepoint));

        const FT_GlyphSlot slot = face.handle->glyph;
        const FT_Bitmap& bm = slot->bitmap;
        g.xoff = static_cast<float>(slot->bitmap_left);
        // FreeType measures the bitmap's top edge above the baseline, the atlas
        // convention measures the top-left corner below the pen with +y down.
        g.yoff = -static_cast<float>(slot->bitmap_top);
        g.advance = ToPixels(slot->advance.x);
        g.valid = true;

        const int w = static_cast<int>(bm.width);
        const int h = static_cast<int>(bm.rows);
        // Only the 8-bit grayscale mode this call asks for. Anything else (a
        // embedded bitmap strike, a monochrome-only face) becomes a blank cell:
        // wrong pixels would be invisible in the atlas but visible as garbage on
        // screen, whereas a blank is just a missing glyph.
        if (w <= 0 || h <= 0 || bm.pixel_mode != FT_PIXEL_MODE_GRAY) {
            g.w = 0; g.h = 0;
            g.u0 = g.v0 = g.u1 = g.v1 = 0;
            continue;
        }

        if (w + 2 * kCellPad > kAtlasW)
            return std::unexpected("Font: atlas overflow (glyphs do not fit)");
        if (penX + w + kCellPad > kAtlasW) {   // next shelf
            penX = kCellPad;
            penY += rowH + kCellPad;
            rowH = 0;
        }
        if (penY + h + kCellPad > kAtlasH)
            return std::unexpected("Font: atlas overflow (glyphs do not fit)");

        for (int r = 0; r < h; ++r) {
            // bm.pitch can exceed width (row padding); copying width bytes out of
            // each row is what makes the gutter stay zero.
            std::memcpy(&coverage[static_cast<std::size_t>(penY + r) * kAtlasW + penX],
                        bm.buffer + static_cast<std::ptrdiff_t>(r) * bm.pitch,
                        static_cast<std::size_t>(w));
        }

        // UV spans the bitmap exactly; the gutter is only ever sampled, never
        // addressed, so a cell growing cannot steal texels from its neighbour.
        g.u0 = static_cast<float>(penX) / kAtlasW;
        g.v0 = static_cast<float>(penY) / kAtlasH;
        g.u1 = static_cast<float>(penX + w) / kAtlasW;
        g.v1 = static_cast<float>(penY + h) / kAtlasH;
        g.w = static_cast<float>(w);
        g.h = static_cast<float>(h);

        penX += w + kCellPad;
        rowH = rowH > h ? rowH : h;
    }
    return {};
}

#endif  // GLDX_NO_FREETYPE

} // namespace gldx
