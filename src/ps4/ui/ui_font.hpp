/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Motor tipografico con cache de glifos (v1.18)
 *
 * En PS4 utiliza stb_truetype (enlazado con la implementacion de main.cpp) sobre
 * Gontserrat-Regular.ttf con cache por (codepoint, pixelHeight). En pruebas de host
 * o si el TTF no estuviera disponible, cae automaticamente a una fuente bitmap 5x7
 * nitida con soporte de acentos latinos.
 */
#pragma once

#include "ui_canvas.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace p4n::ui {

enum class TextAlign {
    Left,
    Center,
    Right,
};

struct TextMetrics {
    int width = 0;
    int height = 0;
    int ascent = 0;
};

class FontRenderer {
  public:
    FontRenderer() = default;
    ~FontRenderer();

    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    bool LoadFromFile(const char* path);
    bool LoadFromMemory(const uint8_t* data, size_t size);
    bool HasTrueType() const { return ttfReady_; }
    void ClearGlyphCache();

    TextMetrics MeasureText(const char* utf8, int pixelHeight) const;
    int DrawText(Canvas& canvas, int x, int y, const char* utf8, int pixelHeight,
                 Rgba color, TextAlign align = TextAlign::Left) const;

    int DrawTextEllipsis(Canvas& canvas, int x, int y, int maxWidth,
                         const char* utf8, int pixelHeight, Rgba color,
                         TextAlign align = TextAlign::Left) const;

    int DrawTextWrapped(Canvas& canvas, Rect bounds, const char* utf8,
                        int pixelHeight, Rgba color, int maxLines = 0,
                        int lineSpacingPx = 4) const;

    static uint32_t NextUtf8Codepoint(const unsigned char*& p);
    static char FoldLatinToAscii(uint32_t cp);

  private:
    struct CachedGlyph {
        int width = 0;
        int height = 0;
        int xoff = 0;
        int yoff = 0;
        int advance = 0;
        std::vector<uint8_t> alpha;
    };

    const CachedGlyph* GetGlyph(uint32_t cp, int pixelHeight) const;
    int GetAscent(int pixelHeight) const;

    std::vector<uint8_t> ttfBytes_;
    void* ttfInfo_ = nullptr;
    bool ttfReady_ = false;
    mutable std::unordered_map<uint64_t, CachedGlyph> cache_;
};

}  // namespace p4n::ui
