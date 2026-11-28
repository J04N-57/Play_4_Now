/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_font.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(__ORBIS__) || defined(P4N_USE_STB_TRUETYPE)
#define P4N_UI_HAVE_STBTT 1
#include <stb/stb_truetype.h>
#else
#define P4N_UI_HAVE_STBTT 0
#endif

namespace p4n::ui {

namespace {

constexpr size_t kMaxCachedGlyphs = 1024;

const uint8_t* FallbackGlyphRows(char ch) {
    static const uint8_t kBlank[7] = {0, 0, 0, 0, 0, 0, 0};
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - ('a' - 'A'));
#define G(c, r0, r1, r2, r3, r4, r5, r6) \
    case c: { static const uint8_t v[7] = {r0, r1, r2, r3, r4, r5, r6}; return v; }
    switch (ch) {
    G('A',14,17,17,31,17,17,17) G('B',30,17,17,30,17,17,30)
    G('C',14,17,16,16,16,17,14) G('D',30,17,17,17,17,17,30)
    G('E',31,16,16,30,16,16,31) G('F',31,16,16,30,16,16,16)
    G('G',14,17,16,23,17,17,15) G('H',17,17,17,31,17,17,17)
    G('I',14,4,4,4,4,4,14)      G('J',7,2,2,2,18,18,12)
    G('K',17,18,20,24,20,18,17) G('L',16,16,16,16,16,16,31)
    G('M',17,27,21,21,17,17,17) G('N',17,25,21,19,17,17,17)
    G('O',14,17,17,17,17,17,14) G('P',30,17,17,30,16,16,16)
    G('Q',14,17,17,17,21,18,13) G('R',30,17,17,30,20,18,17)
    G('S',15,16,16,14,1,1,30)   G('T',31,4,4,4,4,4,4)
    G('U',17,17,17,17,17,17,14) G('V',17,17,17,17,17,10,4)
    G('W',17,17,17,21,21,21,10) G('X',17,17,10,4,10,17,17)
    G('Y',17,17,10,4,4,4,4)     G('Z',31,1,2,4,8,16,31)
    G('0',14,17,19,21,25,17,14) G('1',4,12,4,4,4,4,14)
    G('2',14,17,1,2,4,8,31)     G('3',30,1,1,14,1,1,30)
    G('4',2,6,10,18,31,2,2)     G('5',31,16,16,30,1,1,30)
    G('6',14,16,16,30,17,17,14) G('7',31,1,2,4,8,8,8)
    G('8',14,17,17,14,17,17,14) G('9',14,17,17,15,1,1,14)
    G('.',0,0,0,0,0,12,12)      G(',',0,0,0,0,4,4,8)
    G(':',0,12,12,0,12,12,0)    G('-',0,0,0,31,0,0,0)
    G('/',1,2,2,4,8,8,16)       G('+',0,4,4,31,4,4,0)
    G('%',17,2,4,8,17,0,0)      G('!',4,4,4,4,4,0,4)
    G('?',14,17,1,2,4,0,4)      G('=',0,31,0,31,0,0,0)
    G('(',2,4,8,8,8,4,2)        G(')',8,4,2,2,2,4,8)
    G('[',14,8,8,8,8,8,14)      G(']',14,2,2,2,2,2,14)
    G('|',4,4,4,4,4,4,4)        G('_',0,0,0,0,0,0,31)
    G('>',16,8,4,2,4,8,16)      G('<',2,4,8,16,8,4,2)
    default: return kBlank;
    }
#undef G
}

inline uint64_t MakeGlyphKey(uint32_t cp, int px) {
    return (static_cast<uint64_t>(px & 0xFFFF) << 32) | static_cast<uint64_t>(cp);
}

}  // namespace

FontRenderer::~FontRenderer() {
#if P4N_UI_HAVE_STBTT
    delete static_cast<stbtt_fontinfo*>(ttfInfo_);
#endif
    ttfInfo_ = nullptr;
}

uint32_t FontRenderer::NextUtf8Codepoint(const unsigned char*& p) {
    if (*p < 0x80u) return *p++;
    if ((*p & 0xE0u) == 0xC0u && p[1]) {
        const uint32_t cp = ((static_cast<uint32_t>(p[0]) & 0x1Fu) << 6) |
                            (static_cast<uint32_t>(p[1]) & 0x3Fu);
        p += 2;
        return cp;
    }
    if ((*p & 0xF0u) == 0xE0u && p[1] && p[2]) {
        const uint32_t cp = ((static_cast<uint32_t>(p[0]) & 0x0Fu) << 12) |
                            ((static_cast<uint32_t>(p[1]) & 0x3Fu) << 6) |
                            (static_cast<uint32_t>(p[2]) & 0x3Fu);
        p += 3;
        return cp;
    }
    if ((*p & 0xF8u) == 0xF0u && p[1] && p[2] && p[3]) {
        const uint32_t cp = ((static_cast<uint32_t>(p[0]) & 0x07u) << 18) |
                            ((static_cast<uint32_t>(p[1]) & 0x3Fu) << 12) |
                            ((static_cast<uint32_t>(p[2]) & 0x3Fu) << 6) |
                            (static_cast<uint32_t>(p[3]) & 0x3Fu);
        p += 4;
        return cp;
    }
    ++p;
    return '?';
}

char FontRenderer::FoldLatinToAscii(uint32_t cp) {
    if (cp < 0x80u) return static_cast<char>(cp);
    switch (cp) {
    case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C4:
    case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E4: return 'A';
    case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB:
    case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB: return 'E';
    case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF:
    case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF: return 'I';
    case 0x00D1: case 0x00F1: return 'N';
    case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D6:
    case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F6: return 'O';
    case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC:
    case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC: return 'U';
    case 0x00A1: return '!';
    case 0x00BF: return '?';
    case 0x2013: case 0x2014: return '-';
    case 0x2026: return '.';
    default: return '?';
    }
}

bool FontRenderer::LoadFromFile(const char* path) {
    if (!path || !*path) return false;
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long len = std::ftell(f);
    if (len <= 0 || len > 8L * 1024L * 1024L || std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(len));
    const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
    if (got != bytes.size()) return false;
    return LoadFromMemory(bytes.data(), bytes.size());
}

bool FontRenderer::LoadFromMemory(const uint8_t* data, size_t size) {
    ClearGlyphCache();
    ttfReady_ = false;
#if P4N_UI_HAVE_STBTT
    delete static_cast<stbtt_fontinfo*>(ttfInfo_);
    ttfInfo_ = nullptr;
    if (!data || size < 16) return false;
    ttfBytes_.assign(data, data + size);
    auto* info = new stbtt_fontinfo{};
    const int offset = stbtt_GetFontOffsetForIndex(ttfBytes_.data(), 0);
    if (offset < 0 || !stbtt_InitFont(info, ttfBytes_.data(), offset)) {
        delete info;
        ttfBytes_.clear();
        return false;
    }
    ttfInfo_ = info;
    ttfReady_ = true;
    return true;
#else
    (void)data;
    (void)size;
    return false;
#endif
}

void FontRenderer::ClearGlyphCache() { cache_.clear(); }

int FontRenderer::GetAscent(int pixelHeight) const {
    const int px = std::clamp(pixelHeight, 10, 128);
#if P4N_UI_HAVE_STBTT
    if (ttfReady_ && ttfInfo_) {
        const auto* info = static_cast<const stbtt_fontinfo*>(ttfInfo_);
        const float scale = stbtt_ScaleForPixelHeight(info, static_cast<float>(px));
        int ascent = 0, descent = 0, gap = 0;
        stbtt_GetFontVMetrics(info, &ascent, &descent, &gap);
        return static_cast<int>(std::ceil(static_cast<float>(ascent) * scale));
    }
#endif
    return (px * 4) / 5;
}

const FontRenderer::CachedGlyph* FontRenderer::GetGlyph(uint32_t cp, int pixelHeight) const {
    const int px = std::clamp(pixelHeight, 10, 128);
    const uint64_t key = MakeGlyphKey(cp, px);
    auto it = cache_.find(key);
    if (it != cache_.end()) return &it->second;

    if (cache_.size() >= kMaxCachedGlyphs) {
        cache_.clear();
    }

    CachedGlyph g{};
#if P4N_UI_HAVE_STBTT
    if (ttfReady_ && ttfInfo_) {
        const auto* info = static_cast<const stbtt_fontinfo*>(ttfInfo_);
        const float scale = stbtt_ScaleForPixelHeight(info, static_cast<float>(px));
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(info, static_cast<int>(cp), &adv, &lsb);
        g.advance = std::max(1, static_cast<int>(std::round(static_cast<float>(adv) * scale)));
        int gw = 0, gh = 0, xoff = 0, yoff = 0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(
            info, scale, scale, static_cast<int>(cp), &gw, &gh, &xoff, &yoff);
        g.width = gw;
        g.height = gh;
        g.xoff = xoff;
        g.yoff = yoff;
        if (bmp && gw > 0 && gh > 0) {
            g.alpha.assign(bmp, bmp + static_cast<size_t>(gw) * static_cast<size_t>(gh));
        }
        if (bmp) stbtt_FreeBitmap(bmp, nullptr);
        auto [inserted, ok] = cache_.emplace(key, std::move(g));
        return &inserted->second;
    }
#endif

    const int cell = std::max(1, px / 8);
    const char ch = FoldLatinToAscii(cp);
    g.advance = 6 * cell;
    if (ch == ' ') {
        g.width = 0;
        g.height = 0;
    } else {
        g.width = 5 * cell;
        g.height = 7 * cell;
        g.xoff = 0;
        g.yoff = -7 * cell;
        g.alpha.assign(static_cast<size_t>(g.width) * static_cast<size_t>(g.height), 0u);
        const uint8_t* rows = FallbackGlyphRows(ch);
        for (int ry = 0; ry < 7; ++ry) {
            for (int rx = 0; rx < 5; ++rx) {
                if ((rows[ry] & (1u << (4 - rx))) == 0u) continue;
                for (int sy = 0; sy < cell; ++sy) {
                    for (int sx = 0; sx < cell; ++sx) {
                        const int dx = rx * cell + sx;
                        const int dy = ry * cell + sy;
                        g.alpha[static_cast<size_t>(dy) * static_cast<size_t>(g.width) + static_cast<size_t>(dx)] = 255u;
                    }
                }
            }
        }
    }
    auto [inserted, ok] = cache_.emplace(key, std::move(g));
    return &inserted->second;
}

TextMetrics FontRenderer::MeasureText(const char* utf8, int pixelHeight) const {
    TextMetrics m{};
    const int px = std::clamp(pixelHeight, 10, 128);
    m.height = px;
    m.ascent = GetAscent(px);
    if (!utf8 || !*utf8) return m;

    const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8);
    int w = 0;
    while (*p) {
        const uint32_t cp = NextUtf8Codepoint(p);
        const CachedGlyph* g = GetGlyph(cp, px);
        if (g) w += g->advance;
    }
    m.width = w;
    return m;
}

int FontRenderer::DrawText(Canvas& canvas, int x, int y, const char* utf8,
                           int pixelHeight, Rgba color, TextAlign align) const {
    if (canvas.Empty() || !utf8 || !*utf8 || color.a == 0) return 0;
    const int px = std::clamp(pixelHeight, 10, 128);
    const TextMetrics m = MeasureText(utf8, px);
    int penX = x;
    if (align == TextAlign::Center) penX = x - m.width / 2;
    else if (align == TextAlign::Right) penX = x - m.width;

    const int baseline = y + m.ascent;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8);
    while (*p) {
        const uint32_t cp = NextUtf8Codepoint(p);
        const CachedGlyph* g = GetGlyph(cp, px);
        if (!g) continue;
        if (g->width > 0 && g->height > 0 && !g->alpha.empty()) {
            const int gx0 = penX + g->xoff;
            const int gy0 = baseline + g->yoff;
            for (int gy = 0; gy < g->height; ++gy) {
                const int dy = gy0 + gy;
                const uint8_t* arow = g->alpha.data() + static_cast<size_t>(gy) * static_cast<size_t>(g->width);
                for (int gx = 0; gx < g->width; ++gx) {
                    const uint8_t cov = arow[gx];
                    if (cov > 0) canvas.BlendPixelCoverage(gx0 + gx, dy, color, cov);
                }
            }
        }
        penX += g->advance;
    }
    return m.width;
}

int FontRenderer::DrawTextEllipsis(Canvas& canvas, int x, int y, int maxWidth,
                                   const char* utf8, int pixelHeight, Rgba color,
                                   TextAlign align) const {
    if (!utf8 || !*utf8 || maxWidth <= 0) return 0;
    const TextMetrics full = MeasureText(utf8, pixelHeight);
    if (full.width <= maxWidth) {
        return DrawText(canvas, x, y, utf8, pixelHeight, color, align);
    }

    const int dotsW = MeasureText("...", pixelHeight).width;
    if (dotsW >= maxWidth) {
        return DrawText(canvas, x, y, "...", pixelHeight, color, align);
    }

    std::string clipped;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8);
    int usedW = 0;
    while (*p) {
        const unsigned char* prev = p;
        const uint32_t cp = NextUtf8Codepoint(p);
        const CachedGlyph* g = GetGlyph(cp, std::clamp(pixelHeight, 10, 128));
        const int adv = g ? g->advance : 0;
        if (usedW + adv + dotsW > maxWidth) break;
        clipped.append(reinterpret_cast<const char*>(prev), static_cast<size_t>(p - prev));
        usedW += adv;
    }
    while (!clipped.empty() && clipped.back() == ' ') clipped.pop_back();
    clipped += "...";
    return DrawText(canvas, x, y, clipped.c_str(), pixelHeight, color, align);
}

int FontRenderer::DrawTextWrapped(Canvas& canvas, Rect bounds, const char* utf8,
                                  int pixelHeight, Rgba color, int maxLines,
                                  int lineSpacingPx) const {
    if (bounds.empty() || !utf8 || !*utf8 || color.a == 0) return 0;
    const int px = std::clamp(pixelHeight, 10, 128);
    const int lineStep = px + std::max(0, lineSpacingPx);

    std::vector<std::string> lines;
    std::string current;
    const char* s = utf8;
    while (*s) {
        if (*s == '\n') {
            lines.push_back(current);
            current.clear();
            ++s;
            continue;
        }
        while (*s == ' ' || *s == '\t' || *s == '\r') ++s;
        if (!*s) break;
        const char* wordStart = s;
        while (*s && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r') ++s;
        std::string word(wordStart, static_cast<size_t>(s - wordStart));
        std::string candidate = current.empty() ? word : (current + " " + word);
        if (MeasureText(candidate.c_str(), px).width <= bounds.w || current.empty()) {
            current = std::move(candidate);
        } else {
            lines.push_back(std::move(current));
            current = std::move(word);
        }
    }
    if (!current.empty()) lines.push_back(std::move(current));

    const int totalLines = static_cast<int>(lines.size());
    const int limit = (maxLines > 0) ? std::min(totalLines, maxLines) : totalLines;
    int curY = bounds.y;
    for (int i = 0; i < limit; ++i) {
        if (curY + px > bounds.bottom()) break;
        const bool isLastTruncated = (i == limit - 1 && totalLines > limit);
        if (isLastTruncated) {
            std::string withMore = lines[static_cast<size_t>(i)] + "...";
            DrawTextEllipsis(canvas, bounds.x, curY, bounds.w, withMore.c_str(), px, color, TextAlign::Left);
        } else {
            DrawTextEllipsis(canvas, bounds.x, curY, bounds.w, lines[static_cast<size_t>(i)].c_str(), px, color, TextAlign::Left);
        }
        curY += lineStep;
    }
    return curY - bounds.y;
}

}  // namespace p4n::ui
