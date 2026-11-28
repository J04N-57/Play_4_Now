/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_pad_icons.hpp"

#include <algorithm>
#include <cmath>

namespace p4n::ui {

int DrawPadGlyph(Canvas& canvas, const FontRenderer& font, int x, int centerY,
                 int size, PadGlyph glyph) {
    const int s = std::max(18, size);
    const float r = static_cast<float>(s) * 0.5f;
    const float cx = static_cast<float>(x) + r;
    const float cy = static_cast<float>(centerY);

    switch (glyph) {
    case PadGlyph::Cross: {
        canvas.FillCircle(cx, cy, r, theme::kSurfaceElevated);
        canvas.DrawCircleOutline(cx, cy, r - 0.5f, 1.6f, theme::kBorderStrong);
        const float d = r * 0.44f;
        const Rgba col{114, 178, 255, 255};
        canvas.DrawLine(cx - d, cy - d, cx + d, cy + d, 2.2f, col);
        canvas.DrawLine(cx + d, cy - d, cx - d, cy + d, 2.2f, col);
        return s;
    }
    case PadGlyph::Circle: {
        canvas.FillCircle(cx, cy, r, theme::kSurfaceElevated);
        canvas.DrawCircleOutline(cx, cy, r - 0.5f, 1.6f, theme::kBorderStrong);
        const Rgba col{255, 108, 108, 255};
        canvas.DrawCircleOutline(cx, cy, r * 0.46f, 2.2f, col);
        return s;
    }
    case PadGlyph::Square: {
        canvas.FillCircle(cx, cy, r, theme::kSurfaceElevated);
        canvas.DrawCircleOutline(cx, cy, r - 0.5f, 1.6f, theme::kBorderStrong);
        const int half = std::max(4, static_cast<int>(r * 0.45f));
        const Rgba col{236, 130, 212, 255};
        canvas.DrawRectOutline(
            Rect{static_cast<int>(cx) - half, static_cast<int>(cy) - half, half * 2, half * 2},
            2, col);
        return s;
    }
    case PadGlyph::Triangle: {
        canvas.FillCircle(cx, cy, r, theme::kSurfaceElevated);
        canvas.DrawCircleOutline(cx, cy, r - 0.5f, 1.6f, theme::kBorderStrong);
        const float d = r * 0.48f;
        const Rgba col{92, 232, 166, 255};
        canvas.DrawLine(cx, cy - d, cx + d, cy + d * 0.78f, 2.1f, col);
        canvas.DrawLine(cx + d, cy + d * 0.78f, cx - d, cy + d * 0.78f, 2.1f, col);
        canvas.DrawLine(cx - d, cy + d * 0.78f, cx, cy - d, 2.1f, col);
        return s;
    }
    case PadGlyph::L1:
    case PadGlyph::R1: {
        const int pillW = std::max(34, (s * 3) / 2);
        const int pillH = std::max(20, (s * 4) / 5);
        const Rect pill{x, centerY - pillH / 2, pillW, pillH};
        canvas.FillRoundedRect(pill, 7, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(pill, 7, 1, theme::kBorderStrong);
        const char* txt = (glyph == PadGlyph::L1) ? "L1" : "R1";
        const int fontPx = std::max(11, pillH - 8);
        font.DrawText(canvas, pill.x + pill.w / 2, pill.y + (pill.h - fontPx) / 2,
                      txt, fontPx, theme::kTextPrimary, TextAlign::Center);
        return pillW;
    }
    case PadGlyph::Options: {
        const int pillW = std::max(58, s * 2 + 12);
        const int pillH = std::max(20, (s * 4) / 5);
        const Rect pill{x, centerY - pillH / 2, pillW, pillH};
        canvas.FillRoundedRect(pill, 8, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(pill, 8, 1, theme::kBorderStrong);
        const int fontPx = std::max(10, pillH - 9);
        font.DrawText(canvas, pill.x + pill.w / 2, pill.y + (pill.h - fontPx) / 2,
                      "OPT", fontPx, theme::kTextPrimary, TextAlign::Center);
        return pillW;
    }
    case PadGlyph::Touchpad: {
        const int pillW = std::max(44, s * 2 - 4);
        const int pillH = std::max(22, (s * 5) / 6);
        const Rect pill{x, centerY - pillH / 2, pillW, pillH};
        canvas.FillRoundedRect(pill, 6, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(pill, 6, 1, theme::kBorderStrong);
        for (int row = 0; row < 2; ++row) {
            for (int colIdx = 0; colIdx < 4; ++colIdx) {
                canvas.FillRect(Rect{pill.x + 9 + colIdx * 8, pill.y + 6 + row * 7, 2, 2}, theme::kTextMuted);
            }
        }
        return pillW;
    }
    }
    return s;
}

void DrawNavIcon(Canvas& canvas, Rect b, NavIcon icon, Rgba color) {
    if (b.empty() || color.a == 0) return;
    const float cx = static_cast<float>(b.x) + static_cast<float>(b.w) * 0.5f;
    const float cy = static_cast<float>(b.y) + static_cast<float>(b.h) * 0.5f;
    const int unit = std::min(b.w, b.h);

    switch (icon) {
    case NavIcon::Library: {
        const int pad = std::max(2, unit / 8);
        const int gap = std::max(2, unit / 7);
        const int cell = std::max(3, (unit - pad * 2 - gap) / 2);
        const int x0 = b.x + (b.w - (cell * 2 + gap)) / 2;
        const int y0 = b.y + (b.h - (cell * 2 + gap)) / 2;
        canvas.FillRoundedRect(Rect{x0, y0, cell, cell}, 2, color);
        canvas.FillRoundedRect(Rect{x0 + cell + gap, y0, cell, cell}, 2, color);
        canvas.FillRoundedRect(Rect{x0, y0 + cell + gap, cell, cell}, 2, color);
        canvas.FillRoundedRect(Rect{x0 + cell + gap, y0 + cell + gap, cell, cell}, 2, color);
        break;
    }
    case NavIcon::Store: {
        const int bw = std::max(8, (unit * 7) / 10);
        const int bh = std::max(8, (unit * 5) / 10);
        const int bx = static_cast<int>(cx) - bw / 2;
        const int by = b.bottom() - bh - std::max(2, unit / 10);
        canvas.DrawRoundedRectOutline(Rect{bx, by, bw, bh}, 3, 2, color);
        canvas.PushClip(Rect{b.x, b.y, b.w, by - b.y + 1});
        canvas.DrawCircleOutline(cx, static_cast<float>(by), static_cast<float>(bw) * 0.28f, 2.0f, color);
        canvas.PopClip();
        break;
    }
    case NavIcon::Search: {
        const float r = static_cast<float>(unit) * 0.30f;
        const float gx = cx - r * 0.28f;
        const float gy = cy - r * 0.28f;
        canvas.DrawCircleOutline(gx, gy, r, 2.2f, color);
        canvas.DrawLine(gx + r * 0.72f, gy + r * 0.72f,
                        cx + static_cast<float>(unit) * 0.38f, cy + static_cast<float>(unit) * 0.38f,
                        2.5f, color);
        break;
    }
    case NavIcon::Settings: {
        const float outerR = static_cast<float>(unit) * 0.34f;
        const float innerR = static_cast<float>(unit) * 0.14f;
        canvas.DrawCircleOutline(cx, cy, outerR * 0.76f, 2.2f, color);
        for (int i = 0; i < 8; ++i) {
            const float ang = static_cast<float>(i) * (3.14159265f * 0.25f);
            const float x0 = cx + std::cos(ang) * (outerR * 0.72f);
            const float y0 = cy + std::sin(ang) * (outerR * 0.72f);
            const float x1 = cx + std::cos(ang) * (outerR * 1.12f);
            const float y1 = cy + std::sin(ang) * (outerR * 1.12f);
            canvas.DrawLine(x0, y0, x1, y1, 2.6f, color);
        }
        canvas.DrawCircleOutline(cx, cy, innerR, 1.5f, color);
        break;
    }
    case NavIcon::Profile: {
        const float headR = static_cast<float>(unit) * 0.21f;
        canvas.FillCircle(cx, cy - static_cast<float>(unit) * 0.16f, headR, color);
        const int bodyW = std::max(10, (unit * 64) / 100);
        const int bodyH = std::max(6, (unit * 30) / 100);
        canvas.FillRoundedRect(
            Rect{static_cast<int>(cx) - bodyW / 2, static_cast<int>(cy) + unit / 10, bodyW, bodyH},
            bodyH / 2, color);
        break;
    }
    case NavIcon::Play: {
        const float d = static_cast<float>(unit) * 0.34f;
        canvas.FillTriangle(cx - d * 0.65f, cy - d, cx + d * 0.95f, cy, cx - d * 0.65f, cy + d, color);
        break;
    }
    case NavIcon::Check: {
        const float d = static_cast<float>(unit) * 0.34f;
        canvas.DrawLine(cx - d, cy + d * 0.05f, cx - d * 0.2f, cy + d * 0.75f, 2.4f, color);
        canvas.DrawLine(cx - d * 0.2f, cy + d * 0.75f, cx + d, cy - d * 0.65f, 2.4f, color);
        break;
    }
    case NavIcon::Heart: {
        const float r = static_cast<float>(unit) * 0.20f;
        canvas.FillCircle(cx - r * 0.85f, cy - r * 0.35f, r, color);
        canvas.FillCircle(cx + r * 0.85f, cy - r * 0.35f, r, color);
        canvas.FillTriangle(cx - r * 1.72f, cy - r * 0.05f,
                            cx + r * 1.72f, cy - r * 0.05f,
                            cx, cy + r * 1.75f, color);
        break;
    }
    case NavIcon::ChevronDown: {
        const float d = static_cast<float>(unit) * 0.26f;
        canvas.DrawLine(cx - d, cy - d * 0.45f, cx, cy + d * 0.55f, 2.1f, color);
        canvas.DrawLine(cx, cy + d * 0.55f, cx + d, cy - d * 0.45f, 2.1f, color);
        break;
    }
    case NavIcon::ChevronRight: {
        const float d = static_cast<float>(unit) * 0.26f;
        canvas.DrawLine(cx - d * 0.45f, cy - d, cx + d * 0.55f, cy, 2.1f, color);
        canvas.DrawLine(cx + d * 0.55f, cy, cx - d * 0.45f, cy + d, 2.1f, color);
        break;
    }
    case NavIcon::Gamepad: {
        const int bw = std::max(10, (b.w * 86) / 100);
        const int bh = std::max(6, (b.h * 52) / 100);
        const int bx = static_cast<int>(cx) - bw / 2;
        const int by = static_cast<int>(cy) - bh / 2 - std::max(1, b.h / 12);
        canvas.FillRoundedRect(Rect{bx, by, bw, bh}, std::max(3, bh / 2), color);
        const float gripR = std::max(2.5f, static_cast<float>(bh) * 0.46f);
        canvas.FillCircle(static_cast<float>(bx) + gripR * 0.85f,
                          static_cast<float>(by + bh) - gripR * 0.15f, gripR, color);
        canvas.FillCircle(static_cast<float>(bx + bw) - gripR * 0.85f,
                          static_cast<float>(by + bh) - gripR * 0.15f, gripR, color);
        const Rgba cutout{11, 14, 18, 255};
        const int dSize = std::max(2, bh / 3);
        const int dCx = bx + bw / 4 + 1;
        const int dCy = by + bh / 2;
        canvas.FillRect(Rect{dCx - dSize / 2, dCy - 1, dSize, 2}, cutout);
        canvas.FillRect(Rect{dCx - 1, dCy - dSize / 2, 2, dSize}, cutout);
        const int rCx = bx + (bw * 3) / 4 - 1;
        canvas.FillRect(Rect{rCx - 2, dCy - 2, 2, 2}, cutout);
        canvas.FillRect(Rect{rCx + 1, dCy, 2, 2}, cutout);
        break;
    }
    case NavIcon::Keyboard: {
        const int kw = std::max(10, (b.w * 88) / 100);
        const int kh = std::max(7, (b.h * 58) / 100);
        const int kx = static_cast<int>(cx) - kw / 2;
        const int ky = static_cast<int>(cy) - kh / 2;
        canvas.DrawRoundedRectOutline(Rect{kx, ky, kw, kh}, 2, 1, color);
        const int padX = std::max(2, kw / 8);
        const int row1Y = ky + std::max(2, kh / 4);
        const int row2Y = ky + std::max(4, (kh * 56) / 100);
        const int innerW = std::max(4, kw - padX * 2);
        const int keyCount = 4;
        const int step = std::max(2, innerW / keyCount);
        for (int i = 0; i < keyCount; ++i) {
            canvas.FillRect(Rect{kx + padX + i * step, row1Y, std::max(1, step - 1), 2}, color);
        }
        canvas.FillRect(Rect{kx + padX + innerW / 5, row2Y, std::max(3, (innerW * 3) / 5), 2}, color);
        break;
    }
    }
}

void DrawFooterHints(Canvas& canvas, const FontRenderer& font, Rect barRect,
                     const FooterHint* hints, size_t count, const char* rightStatus) {
    if (barRect.empty()) return;
    canvas.FillRect(barRect, theme::kBgTopBar);
    canvas.FillRect(Rect{barRect.x, barRect.y, barRect.w, 1}, theme::kDivider);

    const int cy = barRect.y + barRect.h / 2;
    const int fontPx = std::clamp(barRect.h / 3 + 2, 13, 19);
    const int iconSize = std::clamp(barRect.h / 2 - 2, 18, 24);
    int curX = barRect.x + theme::ScaleX(theme::kMarginX, canvas.Width());

    for (size_t i = 0; hints && i < count; ++i) {
        const int gw = DrawPadGlyph(canvas, font, curX, cy, iconSize, hints[i].glyph);
        curX += gw + 10;
        if (hints[i].label && *hints[i].label) {
            const int tw = font.DrawText(canvas, curX, cy - fontPx / 2,
                                         hints[i].label, fontPx, theme::kTextSecondary, TextAlign::Left);
            curX += tw + 28;
        } else {
            curX += 18;
        }
    }

    if (rightStatus && *rightStatus) {
        const int rx = barRect.right() - theme::ScaleX(theme::kMarginX, canvas.Width());
        font.DrawText(canvas, rx, cy - fontPx / 2, rightStatus, fontPx, theme::kTextMuted, TextAlign::Right);
    }
}

}  // namespace p4n::ui
