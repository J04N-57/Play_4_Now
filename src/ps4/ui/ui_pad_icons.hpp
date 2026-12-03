/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Iconos vectoriales DualShock 4 y glifos de navegacion (v1.18)
 * Inspirado en los glifos nativos de PSBox Cloud Gaming (GPL-3.0).
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"

#include <cstddef>
#include <string>

namespace p4n::ui {

enum class PadGlyph {
    Cross,
    Circle,
    Square,
    Triangle,
    L1,
    R1,
    Options,
    Touchpad,
};

enum class NavIcon {
    Library,
    Store,
    Search,
    Settings,
    Profile,
    Play,
    Check,
    Heart,
    ChevronDown,
    ChevronRight,
    Gamepad,
    Keyboard,
};

enum class StoreLogo {
    Unknown = 0,
    Steam,
    Epic,
    Ubisoft,
    Xbox,
    Gog,
    Ea,
    BattleNet,
};

inline constexpr uint8_t kUiControlGamepad       = 0x01u;
inline constexpr uint8_t kUiControlKeyboardMouse = 0x02u;

struct FooterHint {
    PadGlyph glyph;
    const char* label;
};

int DrawPadGlyph(Canvas& canvas, const FontRenderer& font, int x, int centerY,
                 int size, PadGlyph glyph);

void DrawNavIcon(Canvas& canvas, Rect bounds, NavIcon icon, Rgba color);

StoreLogo ParseStoreLogo(const std::string& store);
void DrawStoreLogo(Canvas& canvas, Rect bounds, StoreLogo logo, Rgba color);

void DrawFooterHints(Canvas& canvas, const FontRenderer& font, Rect barRect,
                     const FooterHint* hints, size_t count, const char* rightStatus = nullptr);

}  // namespace p4n::ui
