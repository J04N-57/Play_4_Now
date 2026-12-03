/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista modular "Información de Play 4 Now" (v1.24)
 * Estética oscura mate + verde lima (#84E100), sin los 3 códigos QR heredados.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"
#include "ui_profile_menu.hpp"
#include "ui_topbar.hpp"

#include <cstdint>
#include <string>

namespace p4n::ui {

enum class AboutFocusZone : int {
    TopBar      = 0,
    BackButton  = 1,
    ProfileMenu = 2,
};

struct AboutViewState {
    int language = 0;  // 0 = Español, 1 = English
    bool signedIn = false;
    bool hasRecoverableSession = false;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;
    std::string appVersion;
    std::string titleId = "JOAN00001";
    std::string dataPath = "/data/p4ncloud";

    AboutFocusZone focusZone = AboutFocusZone::BackButton;
    int topBarSelection = 0;
    bool profileMenuOpen = false;
    int profileSelection = 0;
};

struct AboutLayout {
    TopBarLayout topBar{};
    Rect heroCardRect{};
    Rect leftCardRect{};
    Rect rightCardRect{};
    Rect backBtnRect{};
    ProfileMenuLayout profileMenu{};
    Rect footerRect{};
};

enum class AboutCommandKind : int {
    None = 0,
    OpenTab,
    BackToLibrary,
    ProfileMenuAction,
};

struct AboutCommand {
    AboutCommandKind kind = AboutCommandKind::None;
    UiTab tab = UiTab::Library;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

void ClampAboutState(AboutViewState& st);
void AboutToggleProfileMenu(AboutViewState& st);
AboutCommand AboutMoveHorizontal(AboutViewState& st, int dir);
AboutCommand AboutMoveVertical(AboutViewState& st, int dir);
AboutCommand AboutActivate(AboutViewState& st);
bool AboutCancel(AboutViewState& st);

AboutLayout DrawAboutView(Canvas& canvas,
                          const FontRenderer& font,
                          const AboutViewState& st,
                          const RgbaImage* brandLogo);

AboutCommand AboutHandleClick(AboutViewState& st,
                              const AboutLayout& layout,
                              int x, int y);

}  // namespace p4n::ui
