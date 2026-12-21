/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_account_view.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

void ClampAccountState(AccountViewState& st) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 3);
    st.actionSelection = std::clamp(st.actionSelection, 0, 1);
    const auto actions = BuildProfileMenuActions(st.authState == 3);
    st.profileSelection = actions.empty()
                              ? 0
                              : std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
}

void AccountToggleProfileMenu(AccountViewState& st) {
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = AccountFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = AccountFocusZone::Actions;
    }
}

AccountCommand AccountMoveHorizontal(AccountViewState& st, int dir) {
    AccountCommand cmd{};
    if (dir == 0 || st.profileMenuOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;
    if (st.focusZone == AccountFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 4) % 4;
    } else if (st.focusZone == AccountFocusZone::RememberRow) {
        cmd.kind = AccountCommandKind::ToggleRemember;
    } else if (st.focusZone == AccountFocusZone::Actions) {
        st.actionSelection = (st.actionSelection + step + 2) % 2;
    }
    return cmd;
}

AccountCommand AccountMoveVertical(AccountViewState& st, int dir) {
    AccountCommand cmd{};
    if (dir == 0) return cmd;
    const int step = (dir > 0) ? 1 : -1;
    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.authState == 3);
        if (!actions.empty()) {
            const int n = static_cast<int>(actions.size());
            st.profileSelection = (st.profileSelection + step + n) % n;
        }
        return cmd;
    }
    if (step < 0) {
        if (st.focusZone == AccountFocusZone::Actions) {
            st.focusZone = AccountFocusZone::RememberRow;
        } else if (st.focusZone == AccountFocusZone::RememberRow) {
            st.focusZone = AccountFocusZone::TopBar;
        }
    } else {
        if (st.focusZone == AccountFocusZone::TopBar) {
            st.focusZone = AccountFocusZone::RememberRow;
        } else if (st.focusZone == AccountFocusZone::RememberRow) {
            st.focusZone = AccountFocusZone::Actions;
        }
    }
    return cmd;
}

AccountCommand AccountActivate(AccountViewState& st) {
    AccountCommand cmd{};
    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.authState == 3);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = AccountFocusZone::Actions;
            cmd.kind = AccountCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }
    if (st.focusZone == AccountFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            AccountToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = AccountCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 2));
        return cmd;
    }
    if (st.focusZone == AccountFocusZone::RememberRow) {
        cmd.kind = AccountCommandKind::ToggleRemember;
        return cmd;
    }
    cmd.kind = (st.actionSelection == 0) ? AccountCommandKind::PrimaryAction : AccountCommandKind::BackToLibrary;
    return cmd;
}

bool AccountCancel(AccountViewState& st) {
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = AccountFocusZone::Actions;
        return true;
    }
    if (st.focusZone == AccountFocusZone::TopBar) {
        st.focusZone = AccountFocusZone::Actions;
        return true;
    }
    return false;
}

AccountLayout DrawAccountView(Canvas& canvas,
                              const FontRenderer& font,
                              const AccountViewState& st,
                              const RgbaImage* brandLogo,
                              const QrEncoderFn& qrEncoder,
                              uint32_t nowMs) {
    AccountLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);
    const bool signedIn = (st.authState == 3);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    TopBarState tb{};
    tb.activeTab = (st.focusZone == AccountFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3))
                       : UiTab::Profile;
    tb.topBarFocused = (st.focusZone == AccountFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = !st.userName.empty() ? st.userName : st.userEmail;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;
    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    const int secY = layout.topBar.barRect.bottom() + sy(24);
    canvas.FillRoundedRect(Rect{marginX, secY + sy(5), std::max(4, sx(5)), sy(30)}, 2, theme::kLime);
    font.DrawText(canvas, marginX + sx(18), secY,
                  signedIn ? (en ? "GeForce NOW Profile" : "Perfil de GeForce NOW")
                           : (en ? "Sign in to GeForce NOW" : "Iniciar sesión en GeForce NOW"),
                  std::max(22, sy(34)), theme::kTextPrimary);

    const int cardRad = std::max(12, sy(18));
    const int actionsH = sy(62);
    const int remH = sy(76);
    const int bottomPad = sy(24);
    const int actionsY = layout.footerRect.y - bottomPad - actionsH;
    const int remY = actionsY - sy(18) - remH;
    const int cardY = secY + sy(54);
    const int cardH = std::max(sy(260), remY - cardY - sy(22));
    layout.mainCardRect = Rect{marginX, cardY, contentW, cardH};

    canvas.FillRoundedGradientH(layout.mainCardRect, cardRad, theme::kSurface, theme::kSurfaceElevated);
    canvas.DrawRoundedRectOutline(layout.mainCardRect, cardRad, 1,
                                  signedIn ? theme::kBorderStrong : theme::kBorderSubtle);
    canvas.FillRoundedRect(
        Rect{layout.mainCardRect.x + sx(4), layout.mainCardRect.y + sy(24), std::max(4, sx(5)), cardH - sy(48)},
        3, (st.authState == 4) ? theme::kDanger : theme::kLime);

    const int padX = sx(42);
    const int padY = sy(34);

    if (signedIn) {
        const float avR = static_cast<float>(sy(62));
        const float avCx = static_cast<float>(layout.mainCardRect.x + padX) + avR;
        const float avCy = static_cast<float>(layout.mainCardRect.y + padY) + avR + sy(8);
        canvas.FillCircle(avCx, avCy, avR, theme::kSurfaceElevated);
        canvas.DrawCircleOutline(avCx, avCy, avR, 2.5f, theme::kLime);
        const int avIc = sy(64);
        DrawNavIcon(canvas, Rect{static_cast<int>(avCx) - avIc / 2, static_cast<int>(avCy) - avIc / 2, avIc, avIc},
                    NavIcon::Profile, theme::kLime);

        const float dotR = std::max(7.0f, static_cast<float>(sy(11)));
        canvas.FillCircle(avCx + avR * 0.70f, avCy + avR * 0.70f, dotR + 3.0f, theme::kSurface);
        canvas.FillCircle(avCx + avR * 0.70f, avCy + avR * 0.70f, dotR, theme::kOnline);

        const int infoX = static_cast<int>(avCx + avR) + sx(38);
        const int infoMaxW = layout.mainCardRect.right() - padX - infoX;

        const char* statusPill = en ? "CONNECTED ACCOUNT" : "CUENTA CONECTADA";
        const int spPx = std::max(11, sy(14));
        const int spW = font.MeasureText(statusPill, spPx).width + sx(26);
        const int spH = sy(28);
        canvas.FillRoundedRect(Rect{infoX, layout.mainCardRect.y + padY, spW, spH}, spH / 2, theme::kLimeSoftFill);
        canvas.DrawRoundedRectOutline(Rect{infoX, layout.mainCardRect.y + padY, spW, spH}, spH / 2, 1, theme::kLime);
        font.DrawText(canvas, infoX + spW / 2, layout.mainCardRect.y + padY + (spH - spPx) / 2,
                      statusPill, spPx, theme::kLime, TextAlign::Center);

        const std::string display = !st.userName.empty()
                                        ? st.userName
                                        : (!st.userEmail.empty() ? st.userEmail : std::string("NVIDIA"));
        font.DrawTextEllipsis(canvas, infoX, layout.mainCardRect.y + padY + sy(40), infoMaxW,
                              display.c_str(), std::max(24, sy(38)), theme::kTextPrimary);

        if (!st.userEmail.empty() && st.userEmail != display) {
            font.DrawTextEllipsis(canvas, infoX, layout.mainCardRect.y + padY + sy(88), infoMaxW,
                                  st.userEmail.c_str(), std::max(14, sy(20)), theme::kTextSecondary);
        }

        const int statsY = layout.mainCardRect.y + padY + sy(156);
        const int statsH = std::max(sy(108), layout.mainCardRect.bottom() - statsY - sy(30));
        const int tileGap = sx(18);
        const int tileW = (contentW - padX * 2 - tileGap * 3) / 4;

        const std::string tierVal = !st.membershipTier.empty() ? st.membershipTier : "GeForce NOW";
        const std::string libVal = !st.linkedSummary.empty()
                                       ? st.linkedSummary
                                       : (en ? "Synced with account" : "Sincronizada");
        const std::string regVal = !st.regionLabel.empty()
                                       ? st.regionLabel
                                       : (en ? "Automatic" : "Automática");
        const std::string vaultVal = st.rememberLogin
                                         ? (en ? "Encrypted PS4 Vault" : "Bóveda cifrada PS4")
                                         : (en ? "Session Memory Only" : "Solo en memoria");

        const char* tileLbls[4] = {
            en ? "MEMBERSHIP PLAN" : "PLAN / MEMBRESÍA",
            en ? "LINKED LIBRARY" : "BIBLIOTECA VINCULADA",
            en ? "ACTIVE REGION" : "REGIÓN ACTIVA",
            en ? "SESSION STORAGE" : "ALMACENAMIENTO",
        };
        const std::string tileVals[4] = {tierVal, libVal, regVal, vaultVal};
        const Rgba tileCols[4] = {theme::kLime, theme::kTextPrimary, theme::kTextPrimary,
                                  st.rememberLogin ? theme::kOnline : theme::kWarning};

        for (int i = 0; i < 4; ++i) {
            const Rect tr{layout.mainCardRect.x + padX + i * (tileW + tileGap), statsY, tileW, statsH};
            canvas.FillRoundedRect(tr, sy(14), Rgba{15, 20, 26, 235});
            canvas.DrawRoundedRectOutline(tr, sy(14), 1, theme::kBorderSubtle);
            font.DrawTextEllipsis(canvas, tr.x + sx(20), tr.y + sy(20), tr.w - sx(40),
                                  tileLbls[i], std::max(11, sy(13)), theme::kTextMuted);
            font.DrawTextEllipsis(canvas, tr.x + sx(20), tr.y + sy(54), tr.w - sx(40),
                                  tileVals[i].c_str(), std::max(15, sy(22)), tileCols[i]);
        }
    } else if (st.authState == 2) {
        const int qrBoxSize = std::min(sy(320), cardH - sy(80));
        const Rect qrCard{layout.mainCardRect.right() - padX - qrBoxSize,
                          layout.mainCardRect.y + (cardH - qrBoxSize) / 2 - sy(8),
                          qrBoxSize, qrBoxSize};

        const int lx = layout.mainCardRect.x + padX;
        const int lw = qrCard.x - lx - sx(40);
        int cy = layout.mainCardRect.y + padY;

        font.DrawText(canvas, lx, cy,
                      en ? "STEP 1 — SCAN QR CODE WITH YOUR PHONE" : "PASO 1 — ESCANEA EL CÓDIGO QR CON TU MÓVIL",
                      std::max(12, sy(15)), theme::kLime);
        cy += sy(30);
        font.DrawTextEllipsis(canvas, lx, cy, lw,
                              en ? "Authorize Play 4 Now on NVIDIA" : "Autoriza Play 4 Now en tu cuenta NVIDIA",
                              std::max(22, sy(34)), theme::kTextPrimary);
        cy += sy(56);

        const Rect codeBox{lx, cy, std::min(lw, sx(520)), sy(86)};
        canvas.FillRoundedRect(codeBox, sy(14), Rgba{14, 19, 25, 245});
        canvas.DrawRoundedRectOutline(codeBox, sy(14), 2, theme::kLime);
        font.DrawText(canvas, codeBox.x + sx(22), codeBox.y + sy(12),
                      en ? "VERIFICATION CODE" : "CÓDIGO DE VERIFICACIÓN",
                      std::max(11, sy(13)), theme::kTextMuted);
        font.DrawText(canvas, codeBox.x + sx(22), codeBox.y + sy(36),
                      st.qrUserCode.empty() ? "--------" : st.qrUserCode.c_str(),
                      std::max(24, sy(38)), theme::kLimeBright);
        cy = codeBox.bottom() + sy(26);

        font.DrawTextWrapped(canvas, Rect{lx, cy, lw, sy(92)},
                             en ? "Open nvidia.com/login on your phone or scan the QR code on the right. Once confirmed, your library loads automatically."
                                : "Abre nvidia.com/login en tu teléfono o escanea el código QR de la derecha. Al autorizarlo, tu biblioteca se cargará automáticamente.",
                             std::max(13, sy(18)), theme::kTextSecondary, 3, sy(6));

        canvas.FillRoundedRect(qrCard, sy(16), Rgba{248, 250, 252, 255});
        QrMatrix qr{};
        const bool qrOk = (!st.qrVerificationUri.empty() && qrEncoder) ? qrEncoder(st.qrVerificationUri, qr) : false;
        if (qrOk && qr.valid()) {
            const int quiet = std::max(12, qrBoxSize / 14);
            const int avail = qrBoxSize - quiet * 2;
            const int modPx = std::max(1, avail / qr.size);
            const int qrDraw = modPx * qr.size;
            const int qx0 = qrCard.x + (qrCard.w - qrDraw) / 2;
            const int qy0 = qrCard.y + (qrCard.h - qrDraw) / 2;
            for (int my = 0; my < qr.size; ++my) {
                for (int mx = 0; mx < qr.size; ++mx) {
                    if (qr.at(mx, my)) {
                        canvas.FillRect(Rect{qx0 + mx * modPx, qy0 + my * modPx, modPx, modPx}, Rgba{10, 14, 18, 255});
                    }
                }
            }
        } else {
            font.DrawText(canvas, qrCard.x + qrCard.w / 2, qrCard.y + qrCard.h / 2 - sy(10),
                          en ? "Generating QR..." : "Generando QR...",
                          std::max(14, sy(18)), Rgba{40, 48, 58, 255}, TextAlign::Center);
        }
        font.DrawText(canvas, qrCard.x + qrCard.w / 2, qrCard.bottom() + sy(10),
                      en ? "Waiting for authorization..." : "Esperando autorización...",
                      std::max(12, sy(15)), theme::kTextSecondary, TextAlign::Center);
    } else if (st.authState == 1) {
        const int cx = layout.mainCardRect.x + layout.mainCardRect.w / 2;
        const int cy = layout.mainCardRect.y + layout.mainCardRect.h / 2 - sy(38);
        font.DrawText(canvas, cx, cy,
                      en ? "Connecting to NVIDIA..." : "Conectando con NVIDIA...",
                      std::max(22, sy(32)), theme::kTextPrimary, TextAlign::Center);
        font.DrawText(canvas, cx, cy + sy(48),
                      en ? "Requesting a fresh QR sign-in challenge..." : "Solicitando código QR de inicio de sesión...",
                      std::max(14, sy(19)), theme::kTextSecondary, TextAlign::Center);
        const int barW = sx(460);
        const int barH = std::max(6, sy(8));
        const Rect track{cx - barW / 2, cy + sy(98), barW, barH};
        canvas.FillRoundedRect(track, barH / 2, theme::kSurface);
        const int segW = barW / 3;
        const int travel = std::max(1, barW - segW);
        const int phase = static_cast<int>((nowMs / 4u) % static_cast<uint32_t>(2 * travel));
        const int segX = track.x + (phase <= travel ? phase : 2 * travel - phase);
        canvas.FillRoundedRect(Rect{segX, track.y, segW, barH}, barH / 2, theme::kLime);
    } else if (st.authState == 4) {
        const int lx = layout.mainCardRect.x + padX;
        const int lw = contentW - padX * 2;
        font.DrawText(canvas, lx, layout.mainCardRect.y + padY,
                      en ? "SIGN-IN ERROR" : "ERROR AL INICIAR SESIÓN",
                      std::max(13, sy(16)), theme::kDanger);
        const Rect errBox{lx, layout.mainCardRect.y + padY + sy(38), lw, sy(130)};
        canvas.FillRoundedRect(errBox, sy(14), Rgba{46, 18, 20, 255});
        canvas.DrawRoundedRectOutline(errBox, sy(14), 1, theme::kDanger);
        const std::string msg = !st.authError.empty()
                                    ? st.authError
                                    : (en ? "Could not complete NVIDIA authentication. Please try again."
                                          : "No se pudo completar la autenticación con NVIDIA. Inténtalo de nuevo.");
        font.DrawTextWrapped(canvas, Rect{errBox.x + sx(22), errBox.y + sy(22), errBox.w - sx(44), errBox.h - sy(32)},
                             msg.c_str(), std::max(14, sy(19)), theme::kTextPrimary, 3, sy(6));
    } else {
        const int cx = layout.mainCardRect.x + layout.mainCardRect.w / 2;
        const int cy = layout.mainCardRect.y + layout.mainCardRect.h / 2 - sy(26);
        font.DrawText(canvas, cx, cy,
                      en ? "Not Signed In to GeForce NOW" : "Sin sesión activa en GeForce NOW",
                      std::max(22, sy(32)), theme::kTextPrimary, TextAlign::Center);
        font.DrawText(canvas, cx, cy + sy(48),
                      en ? "Select Sign In below to request a new QR code."
                         : "Pulsa el botón inferior para solicitar un nuevo código QR.",
                      std::max(14, sy(19)), theme::kTextSecondary, TextAlign::Center);
    }

    layout.rememberRowRect = Rect{marginX, remY, contentW, remH};
    const bool remFocused = (st.focusZone == AccountFocusZone::RememberRow && !st.profileMenuOpen);
    if (remFocused) {
        canvas.DrawRoundedGlow(layout.rememberRowRect, sy(14), std::max(4, sx(7)), theme::kLimeGlow);
        canvas.FillRoundedRect(layout.rememberRowRect, sy(14), theme::kSurfaceHover);
        canvas.DrawRoundedRectOutline(layout.rememberRowRect, sy(14), 2, theme::kLime);
    } else {
        canvas.FillRoundedRect(layout.rememberRowRect, sy(14), theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.rememberRowRect, sy(14), 1, theme::kBorderSubtle);
    }

    const int remTitlePx = std::max(15, sy(21));
    const int remSubPx = std::max(12, sy(15));
    font.DrawText(canvas, layout.rememberRowRect.x + sx(28), layout.rememberRowRect.y + sy(14),
                  en ? "Keep Me Signed In" : "Mantener sesión iniciada", remTitlePx, theme::kTextPrimary);
    font.DrawTextEllipsis(canvas, layout.rememberRowRect.x + sx(28), layout.rememberRowRect.y + sy(44),
                          contentW - sx(260),
                          st.rememberLogin
                              ? (en ? "Tokens stored securely in encrypted local vault on PS4."
                                    : "Sesión guardada en bóveda cifrada local dentro de /data/p4ncloud.")
                              : (en ? "Session kept in memory only until closing Play 4 Now."
                                    : "La sesión se mantiene solo en memoria al cerrar Play 4 Now."),
                          remSubPx, theme::kTextSecondary);

    const int pillW = sx(186);
    const int pillH = sy(40);
    const Rect pillR{layout.rememberRowRect.right() - sx(26) - pillW,
                     layout.rememberRowRect.y + (remH - pillH) / 2, pillW, pillH};
    canvas.FillRoundedRect(pillR, pillH / 2, st.rememberLogin ? theme::kLimeSoftFill : Rgba{14, 18, 24, 255});
    canvas.DrawRoundedRectOutline(pillR, pillH / 2, 1, st.rememberLogin ? theme::kLime : theme::kBorderStrong);
    const int pillPx = std::max(13, sy(17));
    font.DrawText(canvas, pillR.x + pillW / 2, pillR.y + (pillH - pillPx) / 2,
                  st.rememberLogin ? (en ? "ENABLED" : "ACTIVADO") : (en ? "DISABLED" : "DESACTIVADO"),
                  pillPx, st.rememberLogin ? theme::kLime : theme::kTextMuted, TextAlign::Center);

    const int btnGap = sx(24);
    const int btnW = (contentW - btnGap) / 2;
    layout.primaryBtnRect = Rect{marginX, actionsY, btnW, actionsH};
    layout.backBtnRect = Rect{marginX + btnW + btnGap, actionsY, btnW, actionsH};

    const bool pFocused = (st.focusZone == AccountFocusZone::Actions && st.actionSelection == 0 && !st.profileMenuOpen);
    const bool bFocused = (st.focusZone == AccountFocusZone::Actions && st.actionSelection == 1 && !st.profileMenuOpen);
    const bool isDanger = signedIn;

    const char* primaryLabel = nullptr;
    if (signedIn) primaryLabel = en ? "Sign Out" : "Cerrar sesión";
    else if (st.authState == 1 || st.authState == 2) primaryLabel = en ? "Cancel Sign-In" : "Cancelar inicio de sesión";
    else primaryLabel = en ? "Request QR Code" : "Solicitar código QR";

    if (pFocused) {
        canvas.DrawRoundedGlow(layout.primaryBtnRect, sy(14), std::max(4, sx(8)),
                               isDanger ? theme::kDanger.withAlpha(96) : theme::kLimeGlow);
        canvas.FillRoundedRect(layout.primaryBtnRect, sy(14), isDanger ? theme::kDanger : theme::kLime);
    } else {
        canvas.FillRoundedRect(layout.primaryBtnRect, sy(14),
                               isDanger ? Rgba{42, 20, 22, 255} : theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(layout.primaryBtnRect, sy(14), 1,
                                      isDanger ? theme::kDanger : theme::kBorderStrong);
    }
    const int bPx = std::max(15, sy(21));
    font.DrawText(canvas, layout.primaryBtnRect.x + btnW / 2, layout.primaryBtnRect.y + (actionsH - bPx) / 2,
                  primaryLabel, bPx,
                  pFocused ? (isDanger ? theme::kTextPrimary : theme::kTextOnLime)
                           : (isDanger ? theme::kDanger : theme::kTextPrimary),
                  TextAlign::Center);

    if (bFocused) {
        canvas.DrawRoundedGlow(layout.backBtnRect, sy(14), std::max(4, sx(8)), theme::kLimeGlow);
        canvas.FillRoundedRect(layout.backBtnRect, sy(14), theme::kLime);
    } else {
        canvas.FillRoundedRect(layout.backBtnRect, sy(14), theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(layout.backBtnRect, sy(14), 1, theme::kBorderStrong);
    }
    font.DrawText(canvas, layout.backBtnRect.x + btnW / 2, layout.backBtnRect.y + (actionsH - bPx) / 2,
                  en ? "Return to Library" : "Volver a Biblioteca", bPx,
                  bFocused ? theme::kTextOnLime : theme::kTextPrimary, TextAlign::Center);

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, "Confirmar"},
        {PadGlyph::Circle, "Volver"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, "Confirm"},
        {PadGlyph::Circle, "Back"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — PERFIL v" + (st.appVersion.empty() ? std::string("1.24") : st.appVersion);
    DrawFooterHints(canvas, font, layout.footerRect, en ? hintsEn : hintsEs, 4, rightVer.c_str());

    if (st.profileMenuOpen) {
        ProfileMenuState pm{};
        pm.language = st.language;
        pm.signedIn = signedIn;
        pm.hasRecoverableSession = st.hasRecoverableSession;
        pm.selectedIndex = st.profileSelection;
        pm.userName = !st.userName.empty() ? st.userName : st.userEmail;
        pm.userSubtitle = st.membershipTier;
        pm.linkedSummary = st.linkedSummary;
        layout.profileMenu = DrawProfileDropdown(canvas, font, layout.topBar, pm);
    }

    return layout;
}

AccountCommand AccountHandleClick(AccountViewState& st,
                                  const AccountLayout& layout,
                                  int x, int y) {
    AccountCommand cmd{};
    if (st.profileMenuOpen) {
        const int hit = HitTestProfileDropdown(layout.profileMenu, x, y);
        if (hit >= 0) {
            st.profileSelection = hit;
            st.profileMenuOpen = false;
            st.focusZone = AccountFocusZone::Actions;
            cmd.kind = AccountCommandKind::ProfileMenuAction;
            cmd.profileAction = layout.profileMenu.itemActions[static_cast<size_t>(hit)];
            return cmd;
        }
        st.profileMenuOpen = false;
        st.focusZone = AccountFocusZone::Actions;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            AccountToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = AccountCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(topHit);
        return cmd;
    }

    if (layout.rememberRowRect.contains(x, y)) {
        st.focusZone = AccountFocusZone::RememberRow;
        cmd.kind = AccountCommandKind::ToggleRemember;
        return cmd;
    }
    if (layout.primaryBtnRect.contains(x, y)) {
        st.focusZone = AccountFocusZone::Actions;
        st.actionSelection = 0;
        cmd.kind = AccountCommandKind::PrimaryAction;
        return cmd;
    }
    if (layout.backBtnRect.contains(x, y)) {
        st.focusZone = AccountFocusZone::Actions;
        st.actionSelection = 1;
        cmd.kind = AccountCommandKind::BackToLibrary;
        return cmd;
    }
    return cmd;
}

}  // namespace p4n::ui
