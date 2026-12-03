/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_about_view.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

void ClampAboutState(AboutViewState& st) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 3);
    const auto actions = BuildProfileMenuActions(st.signedIn);
    st.profileSelection = actions.empty()
                              ? 0
                              : std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
}

void AboutToggleProfileMenu(AboutViewState& st) {
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = AboutFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = AboutFocusZone::BackButton;
    }
}

AboutCommand AboutMoveHorizontal(AboutViewState& st, int dir) {
    AboutCommand cmd{};
    if (dir == 0 || st.profileMenuOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;
    if (st.focusZone == AboutFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 4) % 4;
    }
    return cmd;
}

AboutCommand AboutMoveVertical(AboutViewState& st, int dir) {
    AboutCommand cmd{};
    if (dir == 0) return cmd;
    const int step = (dir > 0) ? 1 : -1;
    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int n = static_cast<int>(actions.size());
            st.profileSelection = (st.profileSelection + step + n) % n;
        }
        return cmd;
    }
    st.focusZone = (step < 0) ? AboutFocusZone::TopBar : AboutFocusZone::BackButton;
    return cmd;
}

AboutCommand AboutActivate(AboutViewState& st) {
    AboutCommand cmd{};
    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = AboutFocusZone::BackButton;
            cmd.kind = AboutCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }
    if (st.focusZone == AboutFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            AboutToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = AboutCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 2));
        return cmd;
    }
    cmd.kind = AboutCommandKind::BackToLibrary;
    return cmd;
}

bool AboutCancel(AboutViewState& st) {
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = AboutFocusZone::BackButton;
        return true;
    }
    if (st.focusZone == AboutFocusZone::TopBar) {
        st.focusZone = AboutFocusZone::BackButton;
        return true;
    }
    return false;
}

AboutLayout DrawAboutView(Canvas& canvas,
                          const FontRenderer& font,
                          const AboutViewState& st,
                          const RgbaImage* brandLogo) {
    AboutLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    TopBarState tb{};
    tb.activeTab = (st.focusZone == AboutFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3))
                       : UiTab::Profile;
    tb.topBarFocused = (st.focusZone == AboutFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;
    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    const int heroY = layout.topBar.barRect.bottom() + sy(26);
    const int heroH = sy(196);
    const int cardRad = std::max(12, sy(18));
    layout.heroCardRect = Rect{marginX, heroY, contentW, heroH};

    canvas.FillRoundedGradientH(layout.heroCardRect, cardRad, theme::kSurfaceElevated, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.heroCardRect, cardRad, 1, theme::kBorderStrong);
    canvas.FillRoundedRect(
        Rect{layout.heroCardRect.x + sx(4), layout.heroCardRect.y + sy(22), std::max(4, sx(5)), heroH - sy(44)},
        3, theme::kLime);

    const int logoS = sy(116);
    const int logoX = layout.heroCardRect.x + sx(38);
    const int logoY = layout.heroCardRect.y + (heroH - logoS) / 2;
    if (brandLogo && brandLogo->valid()) {
        canvas.FillRoundedRect(Rect{logoX - sx(6), logoY - sy(6), logoS + sx(12), logoS + sy(12)},
                               sy(20), Rgba{14, 18, 24, 230});
        canvas.BlitImageContain(*brandLogo, Rect{logoX, logoY, logoS, logoS}, 255);
    } else {
        canvas.FillRoundedRect(Rect{logoX, logoY, logoS, logoS}, sy(20), theme::kLimeSoftFill);
        canvas.DrawRoundedRectOutline(Rect{logoX, logoY, logoS, logoS}, sy(20), 2, theme::kLime);
        font.DrawText(canvas, logoX + logoS / 2, logoY + logoS / 2 - sy(18), "P4N",
                      std::max(22, sy(36)), theme::kLime, TextAlign::Center);
    }

    const int tx = logoX + logoS + sx(34);
    const int btnW = sx(280);
    const int btnH = sy(54);
    layout.backBtnRect = Rect{layout.heroCardRect.right() - sx(36) - btnW,
                              layout.heroCardRect.y + (heroH - btnH) / 2,
                              btnW, btnH};

    const int titleMaxW = layout.backBtnRect.x - tx - sx(28);
    const std::string verStr = "v" + (st.appVersion.empty() ? std::string("1.24") : st.appVersion);
    const int titlePx = std::max(24, sy(40));
    const int wTitle = font.DrawText(canvas, tx, layout.heroCardRect.y + sy(34), "PLAY 4 ", titlePx, theme::kTextPrimary);
    const int wNow = font.DrawText(canvas, tx + wTitle, layout.heroCardRect.y + sy(34), "NOW", titlePx, theme::kLime);

    const int verPx = std::max(13, sy(17));
    const int verW = font.MeasureText(verStr.c_str(), verPx).width + sx(26);
    const int verH = sy(32);
    const Rect verPill{tx + wTitle + wNow + sx(18), layout.heroCardRect.y + sy(38), verW, verH};
    canvas.FillRoundedRect(verPill, verH / 2, theme::kLimeSoftFill);
    canvas.DrawRoundedRectOutline(verPill, verH / 2, 1, theme::kLime);
    font.DrawText(canvas, verPill.x + verPill.w / 2, verPill.y + (verH - verPx) / 2,
                  verStr.c_str(), verPx, theme::kLime, TextAlign::Center);

    font.DrawTextEllipsis(canvas, tx, layout.heroCardRect.y + sy(88), titleMaxW,
                          en ? "Native GeForce NOW Cloud Gaming Client for PlayStation 4"
                             : "Cliente nativo de Cloud Gaming (GeForce NOW) para PlayStation 4",
                          std::max(14, sy(21)), theme::kTextSecondary);

    const std::string metaLine = "Title ID: " + (st.titleId.empty() ? std::string("JOAN00001") : st.titleId) +
                                 "   •   " + (en ? "Data: " : "Datos: ") +
                                 (st.dataPath.empty() ? std::string("/data/p4ncloud") : st.dataPath) +
                                 "   •   GPL-3.0";
    font.DrawTextEllipsis(canvas, tx, layout.heroCardRect.y + sy(128), titleMaxW,
                          metaLine.c_str(), std::max(12, sy(16)), theme::kTextMuted);

    const bool backFocused = (st.focusZone == AboutFocusZone::BackButton && !st.profileMenuOpen);
    if (backFocused) {
        canvas.DrawRoundedGlow(layout.backBtnRect, btnH / 2, std::max(4, sx(8)), theme::kLimeGlow);
        canvas.FillRoundedRect(layout.backBtnRect, btnH / 2, theme::kLime);
    } else {
        canvas.FillRoundedRect(layout.backBtnRect, btnH / 2, theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.backBtnRect, btnH / 2, 1, theme::kBorderStrong);
    }
    const int btnPx = std::max(14, sy(19));
    font.DrawText(canvas, layout.backBtnRect.x + btnW / 2, layout.backBtnRect.y + (btnH - btnPx) / 2,
                  en ? "Return to Library" : "Volver a Biblioteca", btnPx,
                  backFocused ? theme::kTextOnLime : theme::kTextPrimary, TextAlign::Center);

    const int cardsY = layout.heroCardRect.bottom() + sy(26);
    const int cardsH = std::max(sy(260), layout.footerRect.y - cardsY - sy(26));
    const int colGap = sx(26);
    const int leftW = (contentW - colGap) / 2;
    const int rightW = contentW - colGap - leftW;

    layout.leftCardRect = Rect{marginX, cardsY, leftW, cardsH};
    layout.rightCardRect = Rect{marginX + leftW + colGap, cardsY, rightW, cardsH};

    canvas.FillRoundedRect(layout.leftCardRect, cardRad, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.leftCardRect, cardRad, 1, theme::kBorderSubtle);

    const int padX = sx(34);
    const int padY = sy(28);
    canvas.FillRoundedRect(Rect{layout.leftCardRect.x + padX, layout.leftCardRect.y + padY + sy(4),
                                std::max(4, sx(5)), sy(24)}, 2, theme::kLime);
    font.DrawText(canvas, layout.leftCardRect.x + padX + sx(16), layout.leftCardRect.y + padY,
                  en ? "Engine & Features" : "Motor y características",
                  std::max(18, sy(26)), theme::kTextPrimary);

    canvas.FillRect(Rect{layout.leftCardRect.x + padX, layout.leftCardRect.y + padY + sy(46),
                         leftW - padX * 2, 1}, theme::kDivider);

    struct FeatureRow {
        const char* titleEs;
        const char* titleEn;
        const char* descEs;
        const char* descEn;
    };
    static const FeatureRow kFeatures[5] = {
        {"Decodificación por hardware", "Hardware Video Decoding",
         "libSceVideodec2 nativo en PS4 con respaldo automático a FFmpeg.",
         "Native PS4 libSceVideodec2 with automatic FFmpeg fallback."},
        {"Salida directa 1080p60", "Direct 1080p60 Presentation",
         "Presentación directa con libSceVideoOut, 3 búferes y escalador SSE2.",
         "Direct libSceVideoOut triple-buffer output with SSE2 scaling."},
        {"Audio Opus de baja latencia", "Low-Latency Opus Audio",
         "Salida nativa por sceAudioOut con búfer configurable persistente.",
         "Native sceAudioOut playback with persistent audio buffer tuning."},
        {"Entrada DualShock 4 y USB", "DualShock 4 & USB Input",
         "Canal PR-SCTP, gestos táctiles, ratón táctil, teclado OSK y atajos.",
         "PR-SCTP transport, touchpad gestures, OSK keyboard & shortcuts."},
        {"Interfaz modular en RAM", "Modular RAM Interface",
         "Biblioteca, Tienda con búsqueda integrada, Perfil y menú en partida.",
         "Library, Store with integrated search, Profile & in-game menu."},
    };

    const int fTop = layout.leftCardRect.y + padY + sy(66);
    const int fAvail = layout.leftCardRect.bottom() - fTop - sy(20);
    const int fStep = std::max(sy(62), fAvail / 5);
    const int fTitlePx = std::max(14, sy(19));
    const int fDescPx = std::max(12, sy(15));
    for (int i = 0; i < 5; ++i) {
        const int ry = fTop + i * fStep;
        if (ry + sy(40) > layout.leftCardRect.bottom() - sy(10)) break;
        canvas.FillCircle(static_cast<float>(layout.leftCardRect.x + padX + sx(7)),
                          static_cast<float>(ry + fTitlePx / 2 + sy(2)),
                          std::max(4.0f, static_cast<float>(sy(5))), theme::kLime);
        font.DrawTextEllipsis(canvas, layout.leftCardRect.x + padX + sx(24), ry,
                              leftW - padX * 2 - sx(24),
                              en ? kFeatures[i].titleEn : kFeatures[i].titleEs,
                              fTitlePx, theme::kTextPrimary);
        font.DrawTextEllipsis(canvas, layout.leftCardRect.x + padX + sx(24), ry + fTitlePx + sy(6),
                              leftW - padX * 2 - sx(24),
                              en ? kFeatures[i].descEn : kFeatures[i].descEs,
                              fDescPx, theme::kTextSecondary);
    }

    canvas.FillRoundedRect(layout.rightCardRect, cardRad, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.rightCardRect, cardRad, 1, theme::kBorderSubtle);

    canvas.FillRoundedRect(Rect{layout.rightCardRect.x + padX, layout.rightCardRect.y + padY + sy(4),
                                std::max(4, sx(5)), sy(24)}, 2, theme::kLime);
    font.DrawText(canvas, layout.rightCardRect.x + padX + sx(16), layout.rightCardRect.y + padY,
                  en ? "Project & Open-Source Credits" : "Proyecto y créditos open-source",
                  std::max(18, sy(26)), theme::kTextPrimary);

    canvas.FillRect(Rect{layout.rightCardRect.x + padX, layout.rightCardRect.y + padY + sy(46),
                         rightW - padX * 2, 1}, theme::kDivider);

    const int rx = layout.rightCardRect.x + padX;
    const int rw = rightW - padX * 2;
    int cy = layout.rightCardRect.y + padY + sy(68);
    const int bodyPx = std::max(14, sy(18));
    const int smallPx = std::max(12, sy(15));

    const char* p1 = en
        ? "Play 4 Now is an independent homebrew project designed to bring a modern GeForce NOW streaming experience to PlayStation 4."
        : "Play 4 Now es un proyecto homebrew independiente diseñado para ofrecer una experiencia moderna de GeForce NOW en PlayStation 4.";
    cy += font.DrawTextWrapped(canvas, Rect{rx, cy, rw, sy(84)}, p1, bodyPx, theme::kTextPrimary, 3, sy(6)) + sy(12);

    const char* p2 = en
        ? "This application is not affiliated with, endorsed by, or sponsored by NVIDIA Corporation or Sony Interactive Entertainment. All trademarks and game artwork belong to their respective owners."
        : "Esta aplicación no está afiliada, respaldada ni patrocinada por NVIDIA Corporation ni Sony Interactive Entertainment. Todas las marcas y portadas pertenecen a sus respectivos propietarios.";
    cy += font.DrawTextWrapped(canvas, Rect{rx, cy, rw, sy(92)}, p2, smallPx, theme::kTextSecondary, 4, sy(5)) + sy(16);

    const int licH = std::max(sy(180), layout.rightCardRect.bottom() - cy - sy(22));
    const Rect licBox{rx, cy, rw, licH};
    canvas.FillRoundedRect(licBox, sy(12), theme::kSurfaceElevated);
    canvas.DrawRoundedRectOutline(licBox, sy(12), 1, theme::kBorderStrong);

    const int lx = licBox.x + sx(22);
    const int lw = licBox.w - sx(44);
    const int licBottom = licBox.bottom() - sy(12);
    int ly = licBox.y + sy(16);
    const int licHeadPx = std::max(12, sy(15));
    const int licPx = std::max(12, sy(15));
    const int licLineGap = std::max(3, sy(4));
    const int licItemGap = std::max(5, sy(10));

    font.DrawText(canvas, lx, ly, en ? "LICENSES & REFERENCES" : "LICENCIAS Y REFERENCIAS",
                  licHeadPx, theme::kLime);
    ly += licHeadPx + std::max(8, sy(12));

    struct CreditEntry {
        const char* es;
        const char* en;
        bool primary;
    };
    static const CreditEntry kCredits[5] = {
        {"• Play 4 Now — Licencia GNU General Public License v3.0 (GPL-3.0-only).",
         "• Play 4 Now — GNU General Public License v3.0 (GPL-3.0-only).",
         true},
        {"• OpenCloudGaming / OpenNOW y AJ-GeforceNow-PS4 (MIT) — Base del cliente GFN, catálogo y protocolo CloudMatch/WebRTC.",
         "• OpenCloudGaming / OpenNOW & AJ-GeforceNow-PS4 (MIT) — Original PS4 GFN client base, catalog & CloudMatch/WebRTC protocol.",
         false},
        {"• PSBox Cloud Gaming de RafaelNGP (GPL-3.0-or-later) — Referencia de UI modular en RAM, Videodec2, SSE2 NV12 y capa PS4.",
         "• PSBox Cloud Gaming by RafaelNGP (GPL-3.0-or-later) — Modular RAM UI, Videodec2, SSE2 NV12 & PS4 runtime reference.",
         false},
        {"• XCloud4 de asp11edgr (GPL-3.0-only) — ABI pthread, parser H.264 SPS, franjas SSE2, FLIP_HSYNC, NACK y REMB.",
         "• XCloud4 by asp11edgr (GPL-3.0-only) — pthread ABI, H.264 SPS parser, SSE2 stripes, FLIP_HSYNC, NACK & REMB.",
         false},
        {"• Tecnologías: OpenOrbis, WebRTC (libpeer, usrsctp, libsrtp, mbedTLS), FFmpeg, Opus, SDL2, stb, qrcodegen, cJSON/jansson y OpenGNM.",
         "• Technologies: OpenOrbis, WebRTC (libpeer, usrsctp, libsrtp, mbedTLS), FFmpeg, Opus, SDL2, stb, qrcodegen, cJSON/jansson & OpenGNM.",
         false},
    };

    for (int i = 0; i < 5; ++i) {
        const int remH = licBottom - ly;
        if (remH < licPx + 2) break;
        const int drawn = font.DrawTextWrapped(
            canvas, Rect{lx, ly, lw, remH},
            en ? kCredits[i].en : kCredits[i].es,
            licPx,
            kCredits[i].primary ? theme::kTextPrimary : theme::kTextSecondary,
            3, licLineGap);
        ly += std::max(licPx + 2, drawn) + licItemGap;
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, "Volver a Biblioteca"},
        {PadGlyph::Circle, "Volver"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, "Return to Library"},
        {PadGlyph::Circle, "Back"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — INFO " + verStr;
    DrawFooterHints(canvas, font, layout.footerRect, en ? hintsEn : hintsEs, 4, rightVer.c_str());

    if (st.profileMenuOpen) {
        ProfileMenuState pm{};
        pm.language = st.language;
        pm.signedIn = st.signedIn;
        pm.hasRecoverableSession = st.hasRecoverableSession;
        pm.selectedIndex = st.profileSelection;
        pm.userName = st.userName;
        pm.userSubtitle = st.userSubtitle;
        pm.linkedSummary = st.linkedSummary;
        layout.profileMenu = DrawProfileDropdown(canvas, font, layout.topBar, pm);
    }

    return layout;
}

AboutCommand AboutHandleClick(AboutViewState& st,
                              const AboutLayout& layout,
                              int x, int y) {
    AboutCommand cmd{};
    if (st.profileMenuOpen) {
        const int hit = HitTestProfileDropdown(layout.profileMenu, x, y);
        if (hit >= 0) {
            st.profileSelection = hit;
            st.profileMenuOpen = false;
            st.focusZone = AboutFocusZone::BackButton;
            cmd.kind = AboutCommandKind::ProfileMenuAction;
            cmd.profileAction = layout.profileMenu.itemActions[static_cast<size_t>(hit)];
            return cmd;
        }
        st.profileMenuOpen = false;
        st.focusZone = AboutFocusZone::BackButton;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            AboutToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = AboutCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(topHit);
        return cmd;
    }

    if (layout.backBtnRect.contains(x, y)) {
        cmd.kind = AboutCommandKind::BackToLibrary;
        return cmd;
    }
    return cmd;
}

}  // namespace p4n::ui
