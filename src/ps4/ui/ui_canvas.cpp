/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace p4n::ui {

namespace {

inline uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline Rgba LerpColor(Rgba a, Rgba b, float t) {
    const float u = std::clamp(t, 0.0f, 1.0f);
    const auto lerp8 = [u](uint8_t c0, uint8_t c1) -> uint8_t {
        const float v = static_cast<float>(c0) + (static_cast<float>(c1) - static_cast<float>(c0)) * u;
        return static_cast<uint8_t>(std::clamp(static_cast<int>(v + 0.5f), 0, 255));
    };
    return Rgba{lerp8(a.r, b.r), lerp8(a.g, b.g), lerp8(a.b, b.b), lerp8(a.a, b.a)};
}

inline uint8_t CoverageFromSdf(float dist) {
    // Suavizado de 1 px sobre la frontera SDF: dist <= -0.5 -> 255, dist >= 0.5 -> 0
    if (dist <= -0.5f) return 255;
    if (dist >= 0.5f) return 0;
    const float cov = 0.5f - dist;
    return static_cast<uint8_t>(std::clamp(static_cast<int>(cov * 255.0f + 0.5f), 0, 255));
}

}  // namespace

bool LoadRawRgbaFile(const char* path, RgbaImage& out) {
    out.clear();
    if (!path || !*path) return false;
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long fileSize = std::ftell(f);
    if (fileSize < 8 || fileSize > 16L * 1024L * 1024L || std::fseek(f, 0, SEEK_SET) != 0) {
        std::fclose(f);
        return false;
    }
    uint8_t hdr[8]{};
    if (std::fread(hdr, 1, 8, f) != 8) {
        std::fclose(f);
        return false;
    }
    const uint32_t w = ReadLe32(hdr);
    const uint32_t h = ReadLe32(hdr + 4);
    if (w == 0 || h == 0 || w > 2048 || h > 2048) {
        std::fclose(f);
        return false;
    }
    const size_t expected = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    if (static_cast<size_t>(fileSize) < 8u + expected) {
        std::fclose(f);
        return false;
    }
    out.pixels.resize(expected);
    const size_t got = std::fread(out.pixels.data(), 1, expected, f);
    std::fclose(f);
    if (got != expected) {
        out.clear();
        return false;
    }
    out.width = static_cast<int>(w);
    out.height = static_cast<int>(h);
    return true;
}

Canvas::Canvas(int width, int height) { Resize(width, height); }

void Canvas::Resize(int width, int height) {
    width_ = std::max(0, width);
    height_ = std::max(0, height);
    pixels_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4u, 0u);
    ResetClip();
}

void Canvas::PushClip(Rect r) {
    const Rect next = IntersectRect(CurrentClip(), r);
    clipStack_.push_back(next);
}

void Canvas::PopClip() {
    if (!clipStack_.empty()) clipStack_.pop_back();
}

void Canvas::ResetClip() { clipStack_.clear(); }

Rect Canvas::CurrentClip() const {
    if (clipStack_.empty()) return Rect{0, 0, width_, height_};
    return clipStack_.back();
}

void Canvas::Clear(Rgba c) {
    if (Empty()) return;
    const uint32_t packed = static_cast<uint32_t>(c.r) |
                            (static_cast<uint32_t>(c.g) << 8) |
                            (static_cast<uint32_t>(c.b) << 16) |
                            (static_cast<uint32_t>(c.a) << 24);
    uint32_t* dst = reinterpret_cast<uint32_t*>(pixels_.data());
    const size_t count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    std::fill(dst, dst + count, packed);
}

void Canvas::BlendPixel(int x, int y, Rgba c) {
    const Rect clip = CurrentClip();
    if (c.a == 0 || !clip.contains(x, y)) return;
    uint8_t* dst = pixels_.data() + (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)) * 4u;
    if (c.a == 255) {
        dst[0] = c.r;
        dst[1] = c.g;
        dst[2] = c.b;
        dst[3] = 255;
        return;
    }
    dst[0] = BlendChan(c.r, dst[0], c.a);
    dst[1] = BlendChan(c.g, dst[1], c.a);
    dst[2] = BlendChan(c.b, dst[2], c.a);
    dst[3] = 255;
}

void Canvas::BlendPixelCoverage(int x, int y, Rgba c, uint8_t coverage) {
    if (coverage == 0 || c.a == 0) return;
    const uint8_t effAlpha = static_cast<uint8_t>(
        (static_cast<uint32_t>(c.a) * static_cast<uint32_t>(coverage) + 127u) / 255u);
    if (effAlpha == 0) return;
    BlendPixel(x, y, Rgba{c.r, c.g, c.b, effAlpha});
}

void Canvas::FillSpanOpaque(int y, int x0, int x1, Rgba c) {
    if (x1 <= x0) return;
    const uint32_t packed = static_cast<uint32_t>(c.r) |
                            (static_cast<uint32_t>(c.g) << 8) |
                            (static_cast<uint32_t>(c.b) << 16) |
                            (255u << 24);
    uint32_t* row = reinterpret_cast<uint32_t*>(pixels_.data()) +
                    static_cast<size_t>(y) * static_cast<size_t>(width_);
    std::fill(row + x0, row + x1, packed);
}

void Canvas::FillSpanAlpha(int y, int x0, int x1, Rgba c) {
    if (x1 <= x0 || c.a == 0) return;
    if (c.a == 255) {
        FillSpanOpaque(y, x0, x1, c);
        return;
    }
    uint8_t* dst = pixels_.data() +
                   (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x0)) * 4u;
    const uint32_t a = c.a;
    const uint32_t inv = 255u - a;
    const uint32_t sr = static_cast<uint32_t>(c.r) * a;
    const uint32_t sg = static_cast<uint32_t>(c.g) * a;
    const uint32_t sb = static_cast<uint32_t>(c.b) * a;
    for (int x = x0; x < x1; ++x) {
        dst[0] = static_cast<uint8_t>((sr + static_cast<uint32_t>(dst[0]) * inv + 127u) / 255u);
        dst[1] = static_cast<uint8_t>((sg + static_cast<uint32_t>(dst[1]) * inv + 127u) / 255u);
        dst[2] = static_cast<uint8_t>((sb + static_cast<uint32_t>(dst[2]) * inv + 127u) / 255u);
        dst[3] = 255;
        dst += 4;
    }
}

void Canvas::FillRect(Rect r, Rgba c) {
    if (Empty() || c.a == 0) return;
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        FillSpanAlpha(y, clipped.x, clipped.right(), c);
    }
}

void Canvas::DrawRectOutline(Rect r, int thickness, Rgba c) {
    if (r.empty() || thickness <= 0 || c.a == 0) return;
    const int t = std::min(thickness, std::min(r.w, r.h) / 2 + 1);
    FillRect(Rect{r.x, r.y, r.w, t}, c);
    FillRect(Rect{r.x, r.bottom() - t, r.w, t}, c);
    const int innerH = r.h - 2 * t;
    if (innerH > 0) {
        FillRect(Rect{r.x, r.y + t, t, innerH}, c);
        FillRect(Rect{r.right() - t, r.y + t, t, innerH}, c);
    }
}

float Canvas::RoundedBoxSdf(float px, float py, float halfW, float halfH, float radius) {
    const float qx = std::fabs(px) - (halfW - radius);
    const float qy = std::fabs(py) - (halfH - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    const float outside = std::sqrt(ox * ox + oy * oy);
    const float inside = std::min(std::max(qx, qy), 0.0f);
    return outside + inside - radius;
}

void Canvas::FillRoundedRect(Rect r, int radius, Rgba c) {
    if (Empty() || r.empty() || c.a == 0) return;
    const int rad = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    if (rad <= 0) {
        FillRect(r, c);
        return;
    }
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;

    const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) * 0.5f;
    const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) * 0.5f;
    const float hw = static_cast<float>(r.w) * 0.5f;
    const float hh = static_cast<float>(r.h) * 0.5f;
    const float fr = static_cast<float>(rad);

    const int bodyTop = r.y + rad;
    const int bodyBot = r.bottom() - rad;
    const int leftCornerEnd = r.x + rad + 1;
    const int rightCornerStart = r.right() - rad - 1;

    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        if (y >= bodyTop && y < bodyBot) {
            // Banda central: 100% rellena sin evaluar SDF
            FillSpanAlpha(y, clipped.x, clipped.right(), c);
            continue;
        }
        const float py = (static_cast<float>(y) + 0.5f) - cy;
        // Esquina izquierda
        const int lx1 = std::min(clipped.right(), leftCornerEnd);
        for (int x = clipped.x; x < lx1; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) - cx;
            const uint8_t cov = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
        // Centro horizontal entre esquinas
        const int mid0 = std::max(clipped.x, leftCornerEnd);
        const int mid1 = std::min(clipped.right(), rightCornerStart);
        if (mid1 > mid0) {
            FillSpanAlpha(y, mid0, mid1, c);
        }
        // Esquina derecha
        const int rx0 = std::max(clipped.x, std::max(lx1, rightCornerStart));
        for (int x = rx0; x < clipped.right(); ++x) {
            const float px = (static_cast<float>(x) + 0.5f) - cx;
            const uint8_t cov = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::DrawRoundedRectOutline(Rect r, int radius, int thickness, Rgba c) {
    if (Empty() || r.empty() || thickness <= 0 || c.a == 0) return;
    const int rad = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    if (rad <= 0) {
        DrawRectOutline(r, thickness, c);
        return;
    }
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;

    const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) * 0.5f;
    const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) * 0.5f;
    const float hw = static_cast<float>(r.w) * 0.5f;
    const float hh = static_cast<float>(r.h) * 0.5f;
    const float fr = static_cast<float>(rad);
    const float thick = static_cast<float>(thickness);

    const int innerLeft = r.x + rad + thickness + 1;
    const int innerRight = r.right() - rad - thickness - 1;
    const int innerTop = r.y + rad + thickness + 1;
    const int innerBot = r.bottom() - rad - thickness - 1;

    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float py = (static_cast<float>(y) + 0.5f) - cy;
        const bool middleBand = (y >= innerTop && y < innerBot);
        if (middleBand) {
            // Solo bordes izquierdo y derecho
            const int l0 = clipped.x;
            const int l1 = std::min(clipped.right(), r.x + thickness);
            if (l1 > l0) FillSpanAlpha(y, l0, l1, c);
            const int r0 = std::max(clipped.x, r.right() - thickness);
            const int r1 = clipped.right();
            if (r1 > r0) FillSpanAlpha(y, r0, r1, c);
            continue;
        }
        for (int x = clipped.x; x < clipped.right(); ++x) {
            if (x >= innerLeft && x < innerRight && y >= r.y + thickness && y < r.bottom() - thickness) {
                x = innerRight - 1;
                continue;
            }
            const float px = (static_cast<float>(x) + 0.5f) - cx;
            const float dOuter = RoundedBoxSdf(px, py, hw, hh, fr);
            const float dInner = dOuter + thick;
            const uint8_t outerCov = CoverageFromSdf(dOuter);
            const uint8_t innerCov = CoverageFromSdf(dInner);
            if (outerCov > innerCov) {
                BlendPixelCoverage(x, y, c, static_cast<uint8_t>(outerCov - innerCov));
            }
        }
    }
}

void Canvas::DrawRoundedGlow(Rect r, int radius, int spread, Rgba glowColor) {
    if (Empty() || r.empty() || spread <= 0 || glowColor.a == 0) return;
    const int steps = std::clamp(spread / 2, 3, 8);
    for (int i = steps; i >= 1; --i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const int pad = (spread * i) / steps;
        const float falloff = (1.0f - t) * (1.0f - t) * 0.85f + 0.12f;
        const uint8_t alpha = static_cast<uint8_t>(
            std::clamp(static_cast<int>(static_cast<float>(glowColor.a) * falloff / static_cast<float>(steps) * 2.2f), 2, 255));
        Rect expanded{r.x - pad, r.y - pad, r.w + pad * 2, r.h + pad * 2};
        DrawRoundedRectOutline(expanded, radius + pad / 2, std::max(2, spread / steps + 1), glowColor.withAlpha(alpha));
    }
}

void Canvas::FillGradientV(Rect r, Rgba top, Rgba bottom) {
    if (Empty() || r.empty()) return;
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;
    const float invH = (r.h > 1) ? (1.0f / static_cast<float>(r.h - 1)) : 0.0f;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float t = static_cast<float>(y - r.y) * invH;
        const Rgba rowColor = LerpColor(top, bottom, t);
        if (rowColor.a > 0) FillSpanAlpha(y, clipped.x, clipped.right(), rowColor);
    }
}

void Canvas::FillGradientH(Rect r, Rgba left, Rgba right) {
    if (Empty() || r.empty()) return;
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;
    const float invW = (r.w > 1) ? (1.0f / static_cast<float>(r.w - 1)) : 0.0f;
    std::vector<Rgba> lut(static_cast<size_t>(clipped.w));
    for (int i = 0; i < clipped.w; ++i) {
        const float t = static_cast<float>((clipped.x + i) - r.x) * invW;
        lut[static_cast<size_t>(i)] = LerpColor(left, right, t);
    }
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        uint8_t* dst = pixels_.data() +
                       (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(clipped.x)) * 4u;
        for (int i = 0; i < clipped.w; ++i) {
            const Rgba c = lut[static_cast<size_t>(i)];
            if (c.a == 255) {
                dst[0] = c.r;
                dst[1] = c.g;
                dst[2] = c.b;
                dst[3] = 255;
            } else if (c.a > 0) {
                dst[0] = BlendChan(c.r, dst[0], c.a);
                dst[1] = BlendChan(c.g, dst[1], c.a);
                dst[2] = BlendChan(c.b, dst[2], c.a);
                dst[3] = 255;
            }
            dst += 4;
        }
    }
}

void Canvas::FillRoundedGradientH(Rect r, int radius, Rgba left, Rgba right) {
    if (Empty() || r.empty()) return;
    const int rad = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    if (rad <= 0) {
        FillGradientH(r, left, right);
        return;
    }
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;

    const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) * 0.5f;
    const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) * 0.5f;
    const float hw = static_cast<float>(r.w) * 0.5f;
    const float hh = static_cast<float>(r.h) * 0.5f;
    const float fr = static_cast<float>(rad);
    const float invW = (r.w > 1) ? (1.0f / static_cast<float>(r.w - 1)) : 0.0f;

    std::vector<Rgba> lut(static_cast<size_t>(clipped.w));
    for (int i = 0; i < clipped.w; ++i) {
        lut[static_cast<size_t>(i)] = LerpColor(left, right, static_cast<float>((clipped.x + i) - r.x) * invW);
    }

    const int bodyTop = r.y + rad;
    const int bodyBot = r.bottom() - rad;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const bool inMiddle = (y >= bodyTop && y < bodyBot);
        const float py = (static_cast<float>(y) + 0.5f) - cy;
        for (int i = 0; i < clipped.w; ++i) {
            const Rgba c = lut[static_cast<size_t>(i)];
            if (c.a == 0) continue;
            const int x = clipped.x + i;
            if (inMiddle || (x >= r.x + rad && x < r.right() - rad)) {
                BlendPixel(x, y, c);
            } else {
                const float px = (static_cast<float>(x) + 0.5f) - cx;
                const uint8_t cov = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
                if (cov > 0) BlendPixelCoverage(x, y, c, cov);
            }
        }
    }
}

void Canvas::FillRoundedGradientV(Rect r, int radius, Rgba top, Rgba bottom) {
    if (Empty() || r.empty()) return;
    const int rad = std::clamp(radius, 0, std::min(r.w, r.h) / 2);
    if (rad <= 0) {
        FillGradientV(r, top, bottom);
        return;
    }
    const Rect clipped = IntersectRect(r, CurrentClip());
    if (clipped.empty()) return;

    const float cx = static_cast<float>(r.x) + static_cast<float>(r.w) * 0.5f;
    const float cy = static_cast<float>(r.y) + static_cast<float>(r.h) * 0.5f;
    const float hw = static_cast<float>(r.w) * 0.5f;
    const float hh = static_cast<float>(r.h) * 0.5f;
    const float fr = static_cast<float>(rad);
    const float invH = (r.h > 1) ? (1.0f / static_cast<float>(r.h - 1)) : 0.0f;

    const int bodyTop = r.y + rad;
    const int bodyBot = r.bottom() - rad;
    const int leftCornerEnd = r.x + rad + 1;
    const int rightCornerStart = r.right() - rad - 1;

    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const Rgba c = LerpColor(top, bottom, static_cast<float>(y - r.y) * invH);
        if (c.a == 0) continue;
        if (y >= bodyTop && y < bodyBot) {
            FillSpanAlpha(y, clipped.x, clipped.right(), c);
            continue;
        }
        const float py = (static_cast<float>(y) + 0.5f) - cy;
        const int lx1 = std::min(clipped.right(), leftCornerEnd);
        for (int x = clipped.x; x < lx1; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) - cx;
            const uint8_t cov = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
        const int mid0 = std::max(clipped.x, leftCornerEnd);
        const int mid1 = std::min(clipped.right(), rightCornerStart);
        if (mid1 > mid0) FillSpanAlpha(y, mid0, mid1, c);
        const int rx0 = std::max(clipped.x, std::max(lx1, rightCornerStart));
        for (int x = rx0; x < clipped.right(); ++x) {
            const float px = (static_cast<float>(x) + 0.5f) - cx;
            const uint8_t cov = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::FillCircle(float cx, float cy, float radius, Rgba c) {
    if (Empty() || radius <= 0.0f || c.a == 0) return;
    const Rect bbox{
        static_cast<int>(std::floor(cx - radius - 1.0f)),
        static_cast<int>(std::floor(cy - radius - 1.0f)),
        static_cast<int>(std::ceil(radius * 2.0f + 3.0f)),
        static_cast<int>(std::ceil(radius * 2.0f + 3.0f)),
    };
    const Rect clipped = IntersectRect(bbox, CurrentClip());
    if (clipped.empty()) return;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float dy = (static_cast<float>(y) + 0.5f) - cy;
        for (int x = clipped.x; x < clipped.right(); ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - cx;
            const float dist = std::sqrt(dx * dx + dy * dy) - radius;
            const uint8_t cov = CoverageFromSdf(dist);
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::DrawCircleOutline(float cx, float cy, float radius, float thickness, Rgba c) {
    if (Empty() || radius <= 0.0f || thickness <= 0.0f || c.a == 0) return;
    const float halfT = thickness * 0.5f;
    const float outerR = radius + halfT;
    const Rect bbox{
        static_cast<int>(std::floor(cx - outerR - 1.0f)),
        static_cast<int>(std::floor(cy - outerR - 1.0f)),
        static_cast<int>(std::ceil(outerR * 2.0f + 3.0f)),
        static_cast<int>(std::ceil(outerR * 2.0f + 3.0f)),
    };
    const Rect clipped = IntersectRect(bbox, CurrentClip());
    if (clipped.empty()) return;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float dy = (static_cast<float>(y) + 0.5f) - cy;
        for (int x = clipped.x; x < clipped.right(); ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - cx;
            const float dist = std::fabs(std::sqrt(dx * dx + dy * dy) - radius) - halfT;
            const uint8_t cov = CoverageFromSdf(dist);
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::DrawLine(float x0, float y0, float x1, float y1, float thickness, Rgba c) {
    if (Empty() || thickness <= 0.0f || c.a == 0) return;
    const float halfT = thickness * 0.5f;
    const float minX = std::min(x0, x1) - halfT - 1.0f;
    const float maxX = std::max(x0, x1) + halfT + 1.0f;
    const float minY = std::min(y0, y1) - halfT - 1.0f;
    const float maxY = std::max(y0, y1) + halfT + 1.0f;
    const Rect clipped = IntersectRect(
        Rect{static_cast<int>(std::floor(minX)), static_cast<int>(std::floor(minY)),
             static_cast<int>(std::ceil(maxX - minX)), static_cast<int>(std::ceil(maxY - minY))},
        CurrentClip());
    if (clipped.empty()) return;

    const float vx = x1 - x0;
    const float vy = y1 - y0;
    const float lenSq = vx * vx + vy * vy;
    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = clipped.x; x < clipped.right(); ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            float t = 0.0f;
            if (lenSq > 1e-5f) {
                t = std::clamp(((px - x0) * vx + (py - y0) * vy) / lenSq, 0.0f, 1.0f);
            }
            const float dx = px - (x0 + vx * t);
            const float dy = py - (y0 + vy * t);
            const float dist = std::sqrt(dx * dx + dy * dy) - halfT;
            const uint8_t cov = CoverageFromSdf(dist);
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::FillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba c) {
    if (Empty() || c.a == 0) return;
    const float minX = std::min({x0, x1, x2}) - 1.0f;
    const float maxX = std::max({x0, x1, x2}) + 1.0f;
    const float minY = std::min({y0, y1, y2}) - 1.0f;
    const float maxY = std::max({y0, y1, y2}) + 1.0f;
    const Rect clipped = IntersectRect(
        Rect{static_cast<int>(std::floor(minX)), static_cast<int>(std::floor(minY)),
             static_cast<int>(std::ceil(maxX - minX)), static_cast<int>(std::ceil(maxY - minY))},
        CurrentClip());
    if (clipped.empty()) return;

    auto edge = [](float ax, float ay, float bx, float by, float px, float py) {
        return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
    };
    const float area = edge(x0, y0, x1, y1, x2, y2);
    if (std::fabs(area) < 1e-4f) return;
    const float sign = (area > 0.0f) ? 1.0f : -1.0f;

    const float len0 = std::max<float>(1e-4f, sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)));
    const float len1 = std::max<float>(1e-4f, sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)));
    const float len2 = std::max<float>(1e-4f, sqrtf((x0 - x2) * (x0 - x2) + (y0 - y2) * (y0 - y2)));

    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = clipped.x; x < clipped.right(); ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float d0 = -sign * edge(x0, y0, x1, y1, px, py) / len0;
            const float d1 = -sign * edge(x1, y1, x2, y2, px, py) / len1;
            const float d2 = -sign * edge(x2, y2, x0, y0, px, py) / len2;
            const float dist = std::max({d0, d1, d2});
            const uint8_t cov = CoverageFromSdf(dist);
            if (cov > 0) BlendPixelCoverage(x, y, c, cov);
        }
    }
}

void Canvas::BlitImageCover(const RgbaImage& img, Rect dst, int radius, uint8_t alpha) {
    if (Empty() || !img.valid() || dst.empty() || alpha == 0) return;
    const Rect clipped = IntersectRect(dst, CurrentClip());
    if (clipped.empty()) return;

    const float srcAspect = static_cast<float>(img.width) / static_cast<float>(img.height);
    const float dstAspect = static_cast<float>(dst.w) / static_cast<float>(dst.h);
    float cropX = 0.0f, cropY = 0.0f;
    float cropW = static_cast<float>(img.width);
    float cropH = static_cast<float>(img.height);
    if (srcAspect > dstAspect) {
        cropW = static_cast<float>(img.height) * dstAspect;
        cropX = (static_cast<float>(img.width) - cropW) * 0.5f;
    } else {
        cropH = static_cast<float>(img.width) / dstAspect;
        cropY = (static_cast<float>(img.height) - cropH) * 0.5f;
    }

    const int rad = std::clamp(radius, 0, std::min(dst.w, dst.h) / 2);
    const float cx = static_cast<float>(dst.x) + static_cast<float>(dst.w) * 0.5f;
    const float cy = static_cast<float>(dst.y) + static_cast<float>(dst.h) * 0.5f;
    const float hw = static_cast<float>(dst.w) * 0.5f;
    const float hh = static_cast<float>(dst.h) * 0.5f;
    const float fr = static_cast<float>(rad);

    // Ruta rapida 1:1 (portadas y banners ya pre-escalados al tamano destino)
    if (img.width == dst.w && img.height == dst.h && alpha == 255) {
        for (int y = clipped.y; y < clipped.bottom(); ++y) {
            const uint8_t* srcRow = img.pixels.data() + static_cast<size_t>(y - dst.y) * static_cast<size_t>(img.width) * 4u;
            const bool inMiddleY = (rad == 0) || (y >= dst.y + rad && y < dst.bottom() - rad);
            const float py = (static_cast<float>(y) + 0.5f) - cy;
            if (inMiddleY) {
                uint8_t* dstRow = pixels_.data() + (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(clipped.x)) * 4u;
                std::memcpy(dstRow, srcRow + static_cast<size_t>(clipped.x - dst.x) * 4u, static_cast<size_t>(clipped.w) * 4u);
                continue;
            }
            for (int x = clipped.x; x < clipped.right(); ++x) {
                const uint8_t* sp = srcRow + static_cast<size_t>(x - dst.x) * 4u;
                if (x >= dst.x + rad && x < dst.right() - rad) {
                    uint8_t* dp = pixels_.data() + (static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)) * 4u;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = 255;
                } else {
                    const float px = (static_cast<float>(x) + 0.5f) - cx;
                    const uint8_t mask = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
                    if (mask > 0) BlendPixelCoverage(x, y, Rgba{sp[0], sp[1], sp[2], sp[3]}, mask);
                }
            }
        }
        return;
    }

    // Ruta escalada optimizada en punto fijo (8 bits) con tabla X precalculada
    struct XTap {
        int x0;
        int x1;
        uint32_t fx;
    };
    std::vector<XTap> xTaps(static_cast<size_t>(clipped.w));
    const float invDstW = 1.0f / static_cast<float>(dst.w);
    const float maxSrcX = static_cast<float>(img.width - 1);
    for (int i = 0; i < clipped.w; ++i) {
        const int x = clipped.x + i;
        const float u = (static_cast<float>(x - dst.x) + 0.5f) * invDstW;
        const float sxF = std::clamp(cropX + u * cropW - 0.5f, 0.0f, maxSrcX);
        const int sx0 = static_cast<int>(sxF);
        const int sx1 = std::min(img.width - 1, sx0 + 1);
        const uint32_t fx = static_cast<uint32_t>(std::clamp(static_cast<int>((sxF - static_cast<float>(sx0)) * 256.0f + 0.5f), 0, 256));
        xTaps[static_cast<size_t>(i)] = XTap{sx0 * 4, sx1 * 4, fx};
    }

    const float invDstH = 1.0f / static_cast<float>(dst.h);
    const float maxSrcY = static_cast<float>(img.height - 1);
    const size_t srcStride = static_cast<size_t>(img.width) * 4u;
    const size_t dstStride = static_cast<size_t>(width_) * 4u;

    for (int y = clipped.y; y < clipped.bottom(); ++y) {
        const float v = (static_cast<float>(y - dst.y) + 0.5f) * invDstH;
        const float syF = std::clamp(cropY + v * cropH - 0.5f, 0.0f, maxSrcY);
        const int sy0 = static_cast<int>(syF);
        const int sy1 = std::min(img.height - 1, sy0 + 1);
        const uint32_t fy = static_cast<uint32_t>(std::clamp(static_cast<int>((syF - static_cast<float>(sy0)) * 256.0f + 0.5f), 0, 256));
        const uint32_t ify = 256u - fy;

        const uint8_t* row0 = img.pixels.data() + static_cast<size_t>(sy0) * srcStride;
        const uint8_t* row1 = img.pixels.data() + static_cast<size_t>(sy1) * srcStride;
        uint8_t* dstRow = pixels_.data() + static_cast<size_t>(y) * dstStride + static_cast<size_t>(clipped.x) * 4u;

        const bool inMiddleY = (rad == 0) || (y >= dst.y + rad && y < dst.bottom() - rad);
        const float py = (static_cast<float>(y) + 0.5f) - cy;

        for (int i = 0; i < clipped.w; ++i) {
            const int x = clipped.x + i;
            uint8_t mask = 255;
            if (!inMiddleY && (x < dst.x + rad || x >= dst.right() - rad)) {
                const float px = (static_cast<float>(x) + 0.5f) - cx;
                mask = CoverageFromSdf(RoundedBoxSdf(px, py, hw, hh, fr));
                if (mask == 0) {
                    dstRow += 4;
                    continue;
                }
            }
            const XTap& t = xTaps[static_cast<size_t>(i)];
            const uint32_t fx = t.fx;
            const uint32_t ifx = 256u - fx;
            const uint32_t w00 = ifx * ify;
            const uint32_t w10 = fx * ify;
            const uint32_t w01 = ifx * fy;
            const uint32_t w11 = fx * fy;

            const uint8_t* p00 = row0 + t.x0;
            const uint8_t* p10 = row0 + t.x1;
            const uint8_t* p01 = row1 + t.x0;
            const uint8_t* p11 = row1 + t.x1;

            const uint8_t r = static_cast<uint8_t>((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 32768u) >> 16);
            const uint8_t g = static_cast<uint8_t>((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 32768u) >> 16);
            const uint8_t b = static_cast<uint8_t>((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 32768u) >> 16);
            const uint8_t a = static_cast<uint8_t>((p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 32768u) >> 16);

            if (alpha == 255 && a == 255 && mask == 255) {
                dstRow[0] = r; dstRow[1] = g; dstRow[2] = b; dstRow[3] = 255;
            } else {
                const uint8_t combA = (alpha == 255) ? a : static_cast<uint8_t>((static_cast<uint32_t>(a) * alpha + 127u) / 255u);
                if (mask == 255) {
                    BlendPixel(x, y, Rgba{r, g, b, combA});
                } else {
                    BlendPixelCoverage(x, y, Rgba{r, g, b, combA}, mask);
                }
            }
            dstRow += 4;
        }
    }
}

void Canvas::BlitRawCanvas(const Canvas& src) {
    if (Empty() || src.Empty()) return;
    if (width_ == src.width_ && height_ == src.height_) {
        std::memcpy(pixels_.data(), src.pixels_.data(), pixels_.size());
        return;
    }
    const int copyW = std::min(width_, src.width_);
    const int copyH = std::min(height_, src.height_);
    const size_t rowBytes = static_cast<size_t>(copyW) * 4u;
    for (int y = 0; y < copyH; ++y) {
        std::memcpy(pixels_.data() + static_cast<size_t>(y) * static_cast<size_t>(width_) * 4u,
                    src.pixels_.data() + static_cast<size_t>(y) * static_cast<size_t>(src.width_) * 4u,
                    rowBytes);
    }
}

void Canvas::FillCachedMatteBackground(Rgba top, Rgba bottom) {
    if (Empty()) return;
    static Canvas s_cachedBg;
    static Rgba s_cachedTop{};
    static Rgba s_cachedBottom{};
    const bool sameColors = (s_cachedTop.r == top.r && s_cachedTop.g == top.g && s_cachedTop.b == top.b &&
                             s_cachedBottom.r == bottom.r && s_cachedBottom.g == bottom.g && s_cachedBottom.b == bottom.b);
    if (s_cachedBg.Width() != width_ || s_cachedBg.Height() != height_ || !sameColors) {
        s_cachedBg.Resize(width_, height_);
        s_cachedBg.FillGradientV(Rect{0, 0, width_, height_}, top, bottom);
        s_cachedTop = top;
        s_cachedBottom = bottom;
    }
    BlitRawCanvas(s_cachedBg);
}

void Canvas::BlitImageContain(const RgbaImage& img, Rect dst, uint8_t alpha) {
    if (Empty() || !img.valid() || dst.empty() || alpha == 0) return;
    const float sx = static_cast<float>(dst.w) / static_cast<float>(img.width);
    const float sy = static_cast<float>(dst.h) / static_cast<float>(img.height);
    const float sc = std::min(sx, sy);
    const int fitW = std::max(1, static_cast<int>(std::round(static_cast<float>(img.width) * sc)));
    const int fitH = std::max(1, static_cast<int>(std::round(static_cast<float>(img.height) * sc)));
    const Rect fitted{dst.x + (dst.w - fitW) / 2, dst.y + (dst.h - fitH) / 2, fitW, fitH};
    BlitImageCover(img, fitted, 0, alpha);
}

void Canvas::CopyToRgbaPitch(uint8_t* dstPixels, int dstWidth, int dstHeight, int dstPitch) const {
    if (!dstPixels || Empty() || dstWidth <= 0 || dstHeight <= 0 || dstPitch <= 0) return;
    const int copyW = std::min(width_, dstWidth);
    const int copyH = std::min(height_, dstHeight);
    const size_t rowBytes = std::min(static_cast<size_t>(copyW) * 4u, static_cast<size_t>(dstPitch));
    const size_t srcPitch = static_cast<size_t>(width_) * 4u;
    for (int y = 0; y < copyH; ++y) {
        std::memcpy(dstPixels + static_cast<size_t>(y) * static_cast<size_t>(dstPitch),
                    pixels_.data() + static_cast<size_t>(y) * srcPitch,
                    rowBytes);
    }
}

void Canvas::CopyToBgraPitch(uint8_t* dstPixels, int dstWidth, int dstHeight, int dstPitch) const {
    if (!dstPixels || Empty() || dstWidth <= 0 || dstHeight <= 0 || dstPitch <= 0) return;
    const int copyW = std::min(width_, dstWidth);
    const int copyH = std::min(height_, dstHeight);
    const int maxCols = std::min(copyW, dstPitch / 4);
    const size_t srcPitch = static_cast<size_t>(width_) * 4u;
    for (int y = 0; y < copyH; ++y) {
        const uint8_t* src = pixels_.data() + static_cast<size_t>(y) * srcPitch;
        uint8_t* dst = dstPixels + static_cast<size_t>(y) * static_cast<size_t>(dstPitch);
        for (int x = 0; x < maxCols; ++x) {
            dst[0] = src[2];  // B <- R
            dst[1] = src[1];  // G
            dst[2] = src[0];  // R <- B
            dst[3] = src[3];  // A
            src += 4;
            dst += 4;
        }
    }
}

}  // namespace p4n::ui
