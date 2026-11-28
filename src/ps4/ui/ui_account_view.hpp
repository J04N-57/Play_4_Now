/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista modular "Perfil de GeForce NOW" e inicio de sesión (v1.24)
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"
#include "ui_profile_menu.hpp"
#include "ui_store_view.hpp"
#include "ui_topbar.hpp"

#include <cstdint>
#include <string>

namespace p4n::ui {

enum class AccountFocusZone : int {
    TopBar      = 0,
    RememberRow = 1,
    Actions     = 2,
    ProfileMenu = 3,
};

struct AccountViewState {
    int language = 0;  // 0 = Español, 1 = English
    int authState = 0; // 0 idle, 1 requesting, 2 waiting QR, 3 signed in, 4 error
    bool hasRecoverableSession = false;
    bool rememberLogin = false;

    std::string userName;
    std::string userEmail;
    std::string membershipTier;
    std::string linkedSummary;
    std::string regionLabel;
    std::string appVersion;

    std::string qrVerificationUri;
    std::string qrUserCode;
    std::string authError;

    AccountFocusZone focusZone = AccountFocusZone::Actions;
    int topBarSelection = 3;
    int actionSelection = 1;
    bool profileMenuOpen = false;
    int profileSelection = 0;
};

struct AccountLayout {
    TopBarLayout topBar{};
    Rect mainCardRect{};
    Rect rememberRowRect{};
    Rect primaryBtnRect{};
    Rect backBtnRect{};
    ProfileMenuLayout profileMenu{};
    Rect footerRect{};
};

enum class AccountCommandKind : int {
    None = 0,
    OpenTab,
    PrimaryAction,
    BackToLibrary,
    ToggleRemember,
    ProfileMenuAction,
};

struct AccountCommand {
    AccountCommandKind kind = AccountCommandKind::None;
    UiTab tab = UiTab::Library;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

void ClampAccountState(AccountViewState& st);
void AccountToggleProfileMenu(AccountViewState& st);
AccountCommand AccountMoveHorizontal(AccountViewState& st, int dir);
AccountCommand AccountMoveVertical(AccountViewState& st, int dir);
AccountCommand AccountActivate(AccountViewState& st);
bool AccountCancel(AccountViewState& st);

AccountLayout DrawAccountView(Canvas& canvas,
                              const FontRenderer& font,
                              const AccountViewState& st,
                              const RgbaImage* brandLogo,
                              const QrEncoderFn& qrEncoder,
                              uint32_t nowMs);

AccountCommand AccountHandleClick(AccountViewState& st,
                                  const AccountLayout& layout,
                                  int x, int y);

}  // namespace p4n::ui
