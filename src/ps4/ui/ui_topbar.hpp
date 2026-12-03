/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Barra de navegacion superior modular (v1.18)
 *
 * Estructura aprobada:
 *   Izquierda : Logo oficial de Play 4 Now (p4n_logo.rgba) + marca
 *   Centro    : [L1] Biblioteca | Tienda | Buscar | Configuracion [R1]
 *   Derecha   : Perfil (avatar + punto de estado GFN + desplegable)
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"

#include <array>
#include <string>

namespace p4n::ui {

enum class UiTab : int {
    Library  = 0,
    Store    = 1,
    Settings = 2,
    Profile  = 3,
    Search   = 1,  // Alias: Buscar fusionado en Tienda (v1.23)
};

struct TopBarState {
    UiTab activeTab = UiTab::Library;
    bool topBarFocused = false;
    bool profileMenuOpen = false;
    bool signedIn = false;
    bool hasRecoverableSession = false;
    int language = 0;  // 0 = Espanol, 1 = English
    std::string userName;
};

struct TopBarLayout {
    Rect barRect{};
    Rect logoRect{};
    std::array<Rect, 3> tabRects{};
    Rect profileRect{};
};

TopBarLayout ComputeTopBarLayout(int canvasWidth, int canvasHeight);

TopBarLayout DrawTopBar(Canvas& canvas, const FontRenderer& font,
                        const TopBarState& state,
                        const RgbaImage* brandLogo = nullptr);

int HitTestTopBar(const TopBarLayout& layout, int x, int y);

}  // namespace p4n::ui
