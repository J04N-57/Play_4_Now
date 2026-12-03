/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_profile_menu.hpp"

#include <algorithm>

namespace p4n::ui {

namespace {

NavIcon ActionIcon(ProfileAction action) {
    switch (action) {
    case ProfileAction::AccountLogin:   return NavIcon::Profile;
    case ProfileAction::RefreshLibrary: return NavIcon::Library;
    case ProfileAction::Settings:       return NavIcon::Settings;
    case ProfileAction::ConnectionTest: return NavIcon::Check;
    case ProfileAction::ControllerTest: return NavIcon::Play;
    case ProfileAction::About:          return NavIcon::Store;
    case ProfileAction::SignOut:        return NavIcon::ChevronRight;
    }
    return NavIcon::ChevronRight;
}

}  // namespace

std::vector<ProfileAction> BuildProfileMenuActions(bool signedIn) {
    std::vector<ProfileAction> out = {
        ProfileAction::AccountLogin,
        ProfileAction::RefreshLibrary,
        ProfileAction::Settings,
        ProfileAction::ConnectionTest,
        ProfileAction::ControllerTest,
        ProfileAction::About,
    };
    if (signedIn) out.push_back(ProfileAction::SignOut);
    return out;
}

const char* ProfileActionLabel(ProfileAction action, int language, bool signedIn) {
    const bool en = (language == 1);
    switch (action) {
    case ProfileAction::AccountLogin:
        if (signedIn) return en ? "Account & Linked Stores" : "Cuenta y vinculación GFN";
        return en ? "Sign in to GeForce NOW" : "Iniciar sesión GeForce NOW";
    case ProfileAction::RefreshLibrary:
        return en ? "Refresh Library" : "Actualizar biblioteca";
    case ProfileAction::Settings:
        return en ? "Settings" : "Configuración";
    case ProfileAction::ConnectionTest:
        return en ? "Network & Service Test" : "Prueba de conexión";
    case ProfileAction::ControllerTest:
        return en ? "DualShock 4 Tester" : "Probar mando DualShock 4";
    case ProfileAction::About:
        return en ? "About Play 4 Now" : "Información de Play 4 Now";
    case ProfileAction::SignOut:
        return en ? "Sign Out" : "Cerrar sesión";
    }
    return "";
}

ProfileMenuLayout DrawProfileDropdown(Canvas& canvas,
                                      const FontRenderer& font,
                                      const TopBarLayout& topBar,
                                      const ProfileMenuState& st) {
    ProfileMenuLayout out{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    const auto actions = BuildProfileMenuActions(st.signedIn);
    const bool hasLinkedLine = !st.linkedSummary.empty();
    const int itemH = sy(46);
    const int headerH = hasLinkedLine ? sy(98) : sy(78);
    const int pad = sy(12);
    const int menuW = sx(396);
    const int menuH = headerH + static_cast<int>(actions.size()) * itemH + pad * 2 + sy(6);
    const int menuX = std::max(sx(16), topBar.profileRect.right() - menuW);
    const int menuY = topBar.barRect.bottom() + sy(8);
    out.panelRect = Rect{menuX, menuY, menuW, menuH};

    // Sombra y cuerpo elevado mate
    canvas.FillRoundedRect(Rect{menuX + 5, menuY + 7, menuW, menuH}, sy(16), Rgba{0, 0, 0, 155});
    canvas.FillRoundedRect(out.panelRect, sy(16), theme::kSurfaceElevated);
    canvas.DrawRoundedRectOutline(out.panelRect, sy(16), 1, theme::kBorderStrong);
    canvas.FillRoundedRect(Rect{menuX + sx(24), menuY + sy(3), menuW - sx(48), std::max(2, sy(3))},
                           2, theme::kLime);

    // Cabecera: avatar + punto de estado + usuario + suscripción / tiendas
    const int hY = menuY + pad;
    const float avR = static_cast<float>(sy(23));
    const float avCx = static_cast<float>(menuX + sx(36));
    const float avCy = static_cast<float>(hY + sy(30));
    canvas.FillCircle(avCx, avCy, avR, theme::kSurface);
    canvas.DrawCircleOutline(avCx, avCy, avR, 1.5f, st.signedIn ? theme::kLime : theme::kBorderStrong);
    DrawNavIcon(canvas,
                Rect{static_cast<int>(avCx) - sy(13), static_cast<int>(avCy) - sy(13), sy(26), sy(26)},
                NavIcon::Profile, st.signedIn ? theme::kLime : theme::kTextMuted);

    const Rgba dotCol = st.hasRecoverableSession
                            ? theme::kWarning
                            : (st.signedIn ? theme::kOnline : theme::kTextMuted);
    const float dotR = std::max(4.0f, static_cast<float>(sy(6)));
    canvas.FillCircle(avCx + avR * 0.68f, avCy + avR * 0.68f, dotR + 1.5f, theme::kSurfaceElevated);
    canvas.FillCircle(avCx + avR * 0.68f, avCy + avR * 0.68f, dotR, dotCol);

    const std::string uname = !st.userName.empty()
                                  ? st.userName
                                  : (en ? "Guest" : "Invitado");
    const std::string usub = !st.userSubtitle.empty()
                                 ? st.userSubtitle
                                 : (st.signedIn ? (en ? "GeForce NOW Connected" : "Conectado a GeForce NOW")
                                                : (en ? "Not signed in" : "Sin sesión iniciada"));
    const int textX = menuX + sx(70);
    const int textMaxW = menuW - sx(86);
    font.DrawTextEllipsis(canvas, textX, hY + sy(6), textMaxW,
                          uname.c_str(), std::max(14, sy(19)), theme::kTextPrimary);
    font.DrawTextEllipsis(canvas, textX, hY + sy(32), textMaxW,
                          usub.c_str(), std::max(11, sy(14)),
                          st.signedIn ? theme::kOnline : theme::kTextMuted);
    if (hasLinkedLine) {
        font.DrawTextEllipsis(canvas, textX, hY + sy(54), textMaxW,
                              st.linkedSummary.c_str(), std::max(11, sy(13)),
                              theme::kTextSecondary);
    }

    canvas.FillRect(Rect{menuX + sx(16), menuY + headerH, menuW - sx(32), 1}, theme::kDivider);

    out.itemRects.clear();
    out.itemActions = actions;
    const int itemPx = std::max(13, sy(18));
    const int iconS = std::max(14, sy(18));
    const int clampedSel = actions.empty()
                               ? 0
                               : std::clamp(st.selectedIndex, 0, static_cast<int>(actions.size()) - 1);

    for (size_t i = 0; i < actions.size(); ++i) {
        const Rect ir{menuX + sx(10), menuY + headerH + sy(10) + static_cast<int>(i) * itemH,
                      menuW - sx(20), itemH - sy(4)};
        out.itemRects.push_back(ir);

        const bool selected = (static_cast<int>(i) == clampedSel);
        const bool isSignOut = (actions[i] == ProfileAction::SignOut);

        if (selected) {
            canvas.FillRoundedRect(ir, sy(10), isSignOut ? Rgba{76, 26, 26, 255} : theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(ir, sy(10), 1, isSignOut ? theme::kDanger : theme::kLime);
            canvas.FillRoundedRect(Rect{ir.x + sx(4), ir.y + sy(8), std::max(3, sx(4)), ir.h - sy(16)},
                                   2, isSignOut ? theme::kDanger : theme::kLime);
        }

        const Rgba iconCol = isSignOut ? (selected ? theme::kTextPrimary : theme::kDanger)
                                       : (selected ? theme::kLime : theme::kTextMuted);
        DrawNavIcon(canvas, Rect{ir.x + sx(16), ir.y + (ir.h - iconS) / 2, iconS, iconS},
                    ActionIcon(actions[i]), iconCol);

        const Rgba fg = isSignOut ? (selected ? theme::kTextPrimary : theme::kDanger)
                                  : (selected ? theme::kTextPrimary : theme::kTextSecondary);
        font.DrawTextEllipsis(canvas, ir.x + sx(16) + iconS + sx(12), ir.y + (ir.h - itemPx) / 2,
                              ir.w - sx(40) - iconS,
                              ProfileActionLabel(actions[i], st.language, st.signedIn),
                              itemPx, fg, TextAlign::Left);
    }

    return out;
}

int HitTestProfileDropdown(const ProfileMenuLayout& layout, int x, int y) {
    for (size_t i = 0; i < layout.itemRects.size() && i < layout.itemActions.size(); ++i) {
        if (layout.itemRects[i].contains(x, y)) return static_cast<int>(i);
    }
    return -1;
}

}  // namespace p4n::ui
