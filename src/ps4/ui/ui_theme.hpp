/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Nueva Interfaz Modular (Fase 1, v1.18)
 * Paleta visual oscura mate inspirada en PSBox Cloud Gaming (RafaelNGP, GPL-3.0)
 * y GeForce NOW, con identidad propia en verde lima y escalado 1080p <-> 720p.
 */
#pragma once

#ifdef __ORBIS__
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <time.h>
#endif


#include <algorithm>
#include <cstdint>

namespace p4n::ui {

struct Rgba {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    constexpr Rgba() = default;
    constexpr Rgba(uint8_t rr, uint8_t gg, uint8_t bb, uint8_t aa = 255)
        : r(rr), g(gg), b(bb), a(aa) {}

    constexpr Rgba withAlpha(uint8_t aa) const { return Rgba{r, g, b, aa}; }
};

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    constexpr bool empty() const { return w <= 0 || h <= 0; }
    constexpr int right() const { return x + w; }
    constexpr int bottom() const { return y + h; }
    constexpr bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

inline constexpr Rect IntersectRect(Rect a, Rect b) {
    const int x0 = std::max(a.x, b.x);
    const int y0 = std::max(a.y, b.y);
    const int x1 = std::min(a.right(), b.right());
    const int y1 = std::min(a.bottom(), b.bottom());
    return Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

// Paleta principal: estética oscura mate PSBox + acento verde lima Play 4 Now.
namespace theme {

// Fondos y superficies (jerarquía por elevación mate, sin saturación excesiva)
inline constexpr Rgba kBgBase          = {11, 14, 17, 255};   // #0B0E11
inline constexpr Rgba kBgTopBar        = {15, 19, 24, 248};   // #0F1318
inline constexpr Rgba kSurface         = {22, 27, 34, 255};   // #161B22
inline constexpr Rgba kSurfaceElevated = {30, 37, 46, 255};   // #1E252E
inline constexpr Rgba kSurfaceHover    = {38, 46, 58, 255};   // #262E3A
inline constexpr Rgba kCardPlaceholder = {20, 25, 31, 255};   // #14191F
inline constexpr Rgba kOverlayScrim    = {8, 10, 13, 214};    // #080A0D @ 84%

// Bordes y divisores
inline constexpr Rgba kBorderSubtle    = {46, 56, 68, 255};   // #2E3844
inline constexpr Rgba kBorderStrong    = {72, 86, 102, 255};  // #485666
inline constexpr Rgba kDivider         = {36, 44, 54, 255};   // #242C36

// Identidad verde lima Play 4 Now
inline constexpr Rgba kLime            = {132, 225, 0, 255};  // #84E100
inline constexpr Rgba kLimeBright      = {166, 244, 52, 255}; // #A6F434
inline constexpr Rgba kLimeDark        = {76, 134, 0, 255};   // #4C8600
inline constexpr Rgba kLimeGlow        = {132, 225, 0, 96};   // Halo suave
inline constexpr Rgba kLimeSoftFill    = {132, 225, 0, 34};   // Fondo sutil enfocado

// Tipografía
inline constexpr Rgba kTextPrimary     = {241, 245, 249, 255}; // #F1F5F9
inline constexpr Rgba kTextSecondary   = {176, 188, 202, 255}; // #B0BCCA
inline constexpr Rgba kTextMuted       = {118, 131, 147, 255}; // #768393
inline constexpr Rgba kTextOnLime      = {10, 14, 16, 255};    // #0A0E10

// Semánticos
inline constexpr Rgba kOnline          = {118, 230, 56, 255};  // #76E638
inline constexpr Rgba kWarning         = {245, 184, 46, 255};  // #F5B82E
inline constexpr Rgba kDanger          = {239, 83, 80, 255};   // #EF5350
inline constexpr Rgba kAccentBlue      = {64, 156, 255, 255};  // #409CFF

// Referencia de diseño Full HD (1920 x 1080)
inline constexpr int kDesignWidth      = 1920;
inline constexpr int kDesignHeight     = 1080;
inline constexpr int kMarginX          = 56;
inline constexpr int kTopBarHeight     = 96;
inline constexpr int kFooterHeight     = 52;
inline constexpr int kHeroHeight       = 360;
inline constexpr int kHeroRadius       = 18;
inline constexpr int kCardWidth        = 212;
inline constexpr int kCardHeight       = 296;
inline constexpr int kCardGap          = 22;
inline constexpr int kCardRadius       = 14;
inline constexpr int kPillRadius       = 14;

inline constexpr int ScaleX(int designX, int targetW) {
    return (designX * targetW + kDesignWidth / 2) / kDesignWidth;
}

inline constexpr int ScaleY(int designY, int targetH) {
    return (designY * targetH + kDesignHeight / 2) / kDesignHeight;
}

inline constexpr Rect ScaleRect(Rect r, int targetW, int targetH) {
    const int x0 = ScaleX(r.x, targetW);
    const int y0 = ScaleY(r.y, targetH);
    const int x1 = ScaleX(r.right(), targetW);
    const int y1 = ScaleY(r.bottom(), targetH);
    return Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

}  // namespace theme

}  // namespace p4n::ui
