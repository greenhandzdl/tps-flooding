#ifndef GLDX_TEXT_TEXTRENDERER_H
#define GLDX_TEXT_TEXTRENDERER_H

/**
 * @file TextRenderer.h
 * @brief Draws HUD strings through a SpriteBatch using a baked Font atlas
 *        (plan "TextRenderer"). Stateless helper: all geometry goes through the
 *        shared batch, so many strings coalesce into few draw calls.
 *
 * Text is positioned from a top-left origin in pixels (matching SpriteBatch's
 * orthographic projection); '\n' advances to the next line by the font's line
 * height. Colour is a plain RGBA tint applied in the sprite shader.
 */

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <glm/glm.hpp>

#include "gldx/render/SpriteBatch.h"
#include "gldx/text/Font.h"

namespace gldx {

class TextRenderer {
public:
    static void Draw(SpriteBatch& batch, const Font& font, std::string_view text,
                     float x, float y, float pixelSize, const glm::vec4& color) {
        if (!font.loaded()) return;
        const float scale = pixelSize / font.bakeSize();
        const float lineH = font.lineGap() * scale;
        std::size_t start = 0;
        while (start <= text.size()) {
            const std::size_t nl = text.find('\n', start);
            const std::size_t len = (nl == std::string_view::npos) ? text.size() - start
                                                                   : nl - start;
            DrawLine(batch, font, text.substr(start, len), x, y, scale, color);
            if (nl == std::string_view::npos) break;
            y += lineH;
            start = nl + 1;
        }
    }

    // Width in pixels of a single line (no newline). Used to size HUD panels.
    static float Measure(const Font& font, std::string_view text, float pixelSize) {
        if (!font.loaded()) return 0.0f;
        const float scale = pixelSize / font.bakeSize();
        float w = 0.0f;
        std::size_t offset = 0;
        int codepoint = 0;
        while (offset < text.size()) {
            if (!DecodeNext(text, offset, codepoint) || codepoint == '\n') continue;
            if (const Font::Glyph* g = font.glyph(codepoint); g && g->valid)
                w += g->advance * scale;
        }
        return w;
    }

private:
    // Returns false for malformed UTF-8. Failures consume one byte, never a
    // following ASCII byte, so Draw and Measure can safely skip bad sequences.
    static bool DecodeNext(std::string_view text, std::size_t& offset, int& codepoint) noexcept {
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

    static void DrawLine(SpriteBatch& batch, const Font& font, std::string_view line,
                         float x, float topY, float scale, const glm::vec4& color) {
        const float baseline = topY + font.ascent() * scale;
        const Texture2D& atlas = font.atlas();
        float penX = x;
        std::size_t offset = 0;
        int codepoint = 0;
        while (offset < line.size()) {
            if (!DecodeNext(line, offset, codepoint)) continue;
            const Font::Glyph* g = font.glyph(codepoint);
            if (!g || !g->valid) continue;
            if (g->w > 0.0f && g->h > 0.0f) {
                const float gx = penX + g->xoff * scale;
                const float gy = baseline + g->yoff * scale;   // yoff is negative above baseline
                batch.Draw(atlas, gx, gy, g->w * scale, g->h * scale,
                           g->u0, g->v0, g->u1, g->v1, color);
            }
            penX += g->advance * scale;
        }
    }
};

} // namespace gldx

#endif // GLDX_TEXT_TEXTRENDERER_H
