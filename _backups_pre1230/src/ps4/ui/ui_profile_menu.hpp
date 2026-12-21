/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Menú desplegable unificado de Perfil (Fase 4, v1.21)
 *
 * Componente compartido en la esquina superior derecha para todas las vistas
 * principales (Biblioteca, Tienda, Buscar y Configuración): muestra avatar,
 * estado de conexión, suscripción / tiendas vinculadas y acciones rápidas.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"
#include "ui_topbar.hpp"

#include <string>
#include <vector>

namespace p4n::ui {

enum class ProfileAction : int {
    AccountLogin = 0,
    RefreshLibrary = 1,
    Settings = 2,
    ConnectionTest = 3,
    ControllerTest = 4,
    About = 5,
    SignOut = 6,
};

struct ProfileMenuState {
    int language = 0;  // 0 = Español, 1 = English
    bool signedIn = false;
    bool hasRecoverableSession = false;
    int selectedIndex = 0;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;
};

struct ProfileMenuLayout {
    Rect panelRect{};
    std::vector<Rect> itemRects;
    std::vector<ProfileAction> itemActions;
};

std::vector<ProfileAction> BuildProfileMenuActions(bool signedIn);
const char* ProfileActionLabel(ProfileAction action, int language, bool signedIn);

ProfileMenuLayout DrawProfileDropdown(Canvas& canvas,
                                      const FontRenderer& font,
                                      const TopBarLayout& topBar,
                                      const ProfileMenuState& st);

// Devuelve el índice de la acción pulsada, o -1 si el clic fue fuera de los ítems.
int HitTestProfileDropdown(const ProfileMenuLayout& layout, int x, int y);

}  // namespace p4n::ui
