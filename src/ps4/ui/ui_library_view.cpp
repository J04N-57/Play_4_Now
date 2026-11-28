/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_library_view.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string UpperShortStore(const std::string& raw) {
    if (raw.empty()) return "GFN";
    std::string up = raw;
    for (char& ch : up) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - ('a' - 'A'));
    }
    if (up.find("STEAM") != std::string::npos) return "STEAM";
    if (up.find("EPIC") != std::string::npos) return "EPIC GAMES";
    if (up.find("UBI") != std::string::npos || up.find("UPLAY") != std::string::npos) return "UBISOFT";
    if (up.find("XBOX") != std::string::npos || up.find("MICROSOFT") != std::string::npos) return "XBOX";
    if (up.find("EA") == 0 || up.find("ORIGIN") != std::string::npos) return "EA APP";
    if (up.find("GOG") != std::string::npos) return "GOG";
    if (up.find("BATTLE") != std::string::npos) return "BATTLE.NET";
    if (up.size() > 12) up.resize(12);
    return up;
}

std::string MakeInitials(const std::string& title) {
    std::string out;
    bool nextWord = true;
    for (unsigned char c : title) {
        if (std::isalnum(c)) {
            if (nextWord) {
                out.push_back(static_cast<char>(std::toupper(c)));
                nextWord = false;
                if (out.size() >= 2) break;
            }
        } else {
            nextWord = true;
        }
    }
    return out.empty() ? std::string("P4") : out;
}

Rgba StoreAccentColor(const std::string& store) {
    const std::string up = UpperShortStore(store);
    if (up == "STEAM") return Rgba{42, 71, 94, 255};
    if (up == "EPIC GAMES") return Rgba{54, 58, 66, 255};
    if (up == "UBISOFT") return Rgba{44, 68, 124, 255};
    if (up == "XBOX") return Rgba{28, 118, 48, 255};
    return Rgba{36, 44, 54, 255};
}

}  // namespace

const char* LibraryFilterLabel(LibraryFilter filter, int language) {
    static const char* const kEs[7] = {
        "Todos los juegos", "Recientes", "Favoritos", "Steam", "Epic", "Ubisoft", "Otros"
    };
    static const char* const kEn[7] = {
        "All Games", "Recently Added", "Favorites", "Steam", "Epic", "Ubisoft", "Other"
    };
    const int idx = std::clamp(static_cast<int>(filter), 0, static_cast<int>(LibraryFilter::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

void ClampLibraryState(LibraryViewState& st, int gameCount) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 3);
    st.filterCursor = std::clamp(st.filterCursor, 0, static_cast<int>(LibraryFilter::Count) - 1);

    const auto profActions = BuildProfileMenuActions(st.signedIn);
    if (profActions.empty()) {
        st.profileSelection = 0;
    } else {
        st.profileSelection = std::clamp(st.profileSelection, 0, static_cast<int>(profActions.size()) - 1);
    }

    if (gameCount <= 0) {
        st.selectedCard = 0;
        st.scrollOffset = 0;
        return;
    }
    st.selectedCard = std::clamp(st.selectedCard, 0, gameCount - 1);
    const int maxOffset = std::max(0, gameCount - kLibraryVisibleCards);
    st.scrollOffset = std::clamp(st.scrollOffset, 0, maxOffset);
    if (st.selectedCard < st.scrollOffset) {
        st.scrollOffset = st.selectedCard;
    } else if (st.selectedCard >= st.scrollOffset + kLibraryVisibleCards) {
        st.scrollOffset = st.selectedCard - kLibraryVisibleCards + 1;
    }
}

void LibraryToggleProfileMenu(LibraryViewState& st) {
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = LibraryFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = LibraryFocusZone::Cards;
    }
}

LibraryCommand LibraryMoveHorizontal(LibraryViewState& st, int gameCount, int dir) {
    LibraryCommand cmd{};
    if (dir == 0 || st.profileMenuOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.focusZone == LibraryFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 4) % 4;
        return cmd;
    }

    if (st.focusZone == LibraryFocusZone::Filters) {
        constexpr int kFilters = static_cast<int>(LibraryFilter::Count);
        st.filterCursor = (st.filterCursor + step + kFilters) % kFilters;
        st.activeFilter = static_cast<LibraryFilter>(st.filterCursor);
        st.selectedCard = 0;
        st.scrollOffset = 0;
        cmd.kind = LibraryCommandKind::FilterChanged;
        return cmd;
    }

    if (gameCount > 0) {
        st.selectedCard = (st.selectedCard + step + gameCount) % gameCount;
        ClampLibraryState(st, gameCount);
    }
    return cmd;
}

LibraryCommand LibraryMoveVertical(LibraryViewState& st, int gameCount, int dir) {
    LibraryCommand cmd{};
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

    if (step < 0) {
        if (st.focusZone == LibraryFocusZone::Cards) {
            st.focusZone = LibraryFocusZone::Filters;
            st.filterCursor = static_cast<int>(st.activeFilter);
        } else if (st.focusZone == LibraryFocusZone::Filters) {
            st.focusZone = LibraryFocusZone::TopBar;
        }
    } else {
        if (st.focusZone == LibraryFocusZone::TopBar) {
            st.focusZone = LibraryFocusZone::Filters;
            st.filterCursor = static_cast<int>(st.activeFilter);
        } else if (st.focusZone == LibraryFocusZone::Filters) {
            st.focusZone = LibraryFocusZone::Cards;
            ClampLibraryState(st, gameCount);
        }
    }
    return cmd;
}

LibraryCommand LibraryActivate(LibraryViewState& st, const std::vector<LibraryGameItem>& games) {
    LibraryCommand cmd{};

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = LibraryFocusZone::Cards;
            cmd.kind = LibraryCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }

    if (st.focusZone == LibraryFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            LibraryToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = LibraryCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 2));
        if (cmd.tab == UiTab::Library) {
            st.focusZone = LibraryFocusZone::Cards;
            cmd.kind = LibraryCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == LibraryFocusZone::Filters) {
        st.activeFilter = static_cast<LibraryFilter>(st.filterCursor);
        st.selectedCard = 0;
        st.scrollOffset = 0;
        st.focusZone = LibraryFocusZone::Cards;
        cmd.kind = LibraryCommandKind::FilterChanged;
        return cmd;
    }

    if (!st.signedIn) {
        cmd.kind = LibraryCommandKind::OpenLogin;
        return cmd;
    }
    if (st.catalogError) {
        cmd.kind = LibraryCommandKind::RefreshLibrary;
        return cmd;
    }
    if (!games.empty()) {
        const int idx = std::clamp(st.selectedCard, 0, static_cast<int>(games.size()) - 1);
        cmd.kind = LibraryCommandKind::LaunchGame;
        cmd.catalogIndex = games[static_cast<size_t>(idx)].catalogIndex;
        return cmd;
    }
    return cmd;
}

bool LibraryCancel(LibraryViewState& st) {
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = LibraryFocusZone::Cards;
        return true;
    }
    if (st.focusZone != LibraryFocusZone::Cards) {
        st.focusZone = LibraryFocusZone::Cards;
        return true;
    }
    return false;
}

LibraryCommand LibraryCycleFilter(LibraryViewState& st, int gameCount, int dir) {
    LibraryCommand cmd{};
    constexpr int kFilters = static_cast<int>(LibraryFilter::Count);
    const int step = (dir >= 0) ? 1 : -1;
    const int next = (static_cast<int>(st.activeFilter) + step + kFilters) % kFilters;
    st.activeFilter = static_cast<LibraryFilter>(next);
    st.filterCursor = next;
    st.selectedCard = 0;
    st.scrollOffset = 0;
    ClampLibraryState(st, gameCount);
    cmd.kind = LibraryCommandKind::FilterChanged;
    return cmd;
}

LibraryLayout DrawLibraryView(Canvas& canvas,
                              const FontRenderer& font,
                              const LibraryViewState& st,
                              const std::vector<LibraryGameItem>& games,
                              UiImageCache* imageCache,
                              const RgbaImage* brandLogo,
                              uint32_t nowMs) {
    LibraryLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    TopBarState tb{};
    tb.activeTab = (st.focusZone == LibraryFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3))
                       : UiTab::Library;
    tb.topBarFocused = (st.focusZone == LibraryFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;

    const int heroY = layout.topBar.barRect.bottom() + sy(18);
    const int heroH = sy(theme::kHeroHeight);
    const int heroRad = std::max(10, sy(theme::kHeroRadius));
    layout.heroRect = Rect{marginX, heroY, contentW, heroH};

    const LibraryGameItem* focusedGame = nullptr;
    if (!games.empty()) {
        const int idx = std::clamp(st.selectedCard, 0, static_cast<int>(games.size()) - 1);
        focusedGame = &games[static_cast<size_t>(idx)];
    }

    canvas.FillRoundedGradientH(layout.heroRect, heroRad, theme::kSurface, theme::kSurfaceElevated);

    std::shared_ptr<const RgbaImage> heroImg;
    if (focusedGame && imageCache) {
        const std::string& heroUrl = !focusedGame->heroImageUrl.empty()
                                         ? focusedGame->heroImageUrl
                                         : focusedGame->imageUrl;
        if (!heroUrl.empty()) {
            heroImg = imageCache->RequestHeroDebounced(heroUrl, nowMs, 150);
            if (!heroImg && !focusedGame->imageUrl.empty()) {
                heroImg = imageCache->RequestCover(focusedGame->imageUrl);
            }
        }
    }

    if (heroImg && heroImg->valid()) {
        canvas.BlitImageCover(*heroImg, layout.heroRect, heroRad, 255);
        const int leftFadeW = (layout.heroRect.w * 64) / 100;
        canvas.FillRoundedGradientH(
            Rect{layout.heroRect.x, layout.heroRect.y, leftFadeW, layout.heroRect.h},
            heroRad, Rgba{10, 13, 17, 248}, Rgba{10, 13, 17, 24});
        canvas.FillRoundedGradientV(
            Rect{layout.heroRect.x, layout.heroRect.y + layout.heroRect.h / 2,
                 layout.heroRect.w, layout.heroRect.h - layout.heroRect.h / 2},
            heroRad, Rgba{10, 13, 17, 0}, Rgba{10, 13, 17, 210});
    } else {
        canvas.FillRoundedGradientH(layout.heroRect, heroRad,
                                    Rgba{18, 24, 30, 255}, Rgba{24, 33, 40, 255});
    }

    canvas.DrawRoundedRectOutline(layout.heroRect, heroRad, 1, theme::kBorderSubtle);
    canvas.FillRoundedRect(
        Rect{layout.heroRect.x + sx(4), layout.heroRect.y + sy(24), std::max(4, sx(5)), layout.heroRect.h - sy(48)},
        3, theme::kLime);

    const int infoX = layout.heroRect.x + sx(44);
    const int maxInfoW = (layout.heroRect.w * 54) / 100;
    const int tagY = layout.heroRect.y + sy(34);
    canvas.FillRoundedRect(Rect{infoX, tagY, sx(36), std::max(3, sy(4))}, 2, theme::kLime);

    if (focusedGame) {
        const int titlePx = std::max(24, sy(42));
        const int titleY = tagY + sy(16);
        font.DrawTextEllipsis(canvas, infoX, titleY, maxInfoW,
                              focusedGame->title.c_str(), titlePx, theme::kTextPrimary, TextAlign::Left);

        const int descPx = std::max(14, sy(20));
        const int descY = titleY + titlePx + sy(14);
        std::string descText = focusedGame->description;
        if (descText.empty()) {
            const std::string storeName = UpperShortStore(focusedGame->store);
            descText = en ? ("Available in your GeForce NOW library via " + storeName +
                             ". Press X to launch directly on PS4.")
                          : ("Disponible en tu biblioteca de GeForce NOW mediante " + storeName +
                             ". Pulsa X para iniciar en streaming desde tu PS4.");
        }
        font.DrawTextWrapped(canvas, Rect{infoX, descY, maxInfoW, sy(78)},
                             descText.c_str(), descPx, theme::kTextSecondary, 2, sy(6));

        const int btnY = layout.heroRect.bottom() - sy(88);
        const int btnW = sx(214);
        const int btnH = sy(54);
        const int btnRad = btnH / 2;
        layout.playButtonRect = Rect{infoX, btnY, btnW, btnH};

        const bool cardsFocused = (st.focusZone == LibraryFocusZone::Cards && !st.profileMenuOpen);
        if (cardsFocused) {
            canvas.DrawRoundedGlow(layout.playButtonRect, btnRad, std::max(4, sx(8)), theme::kLimeGlow);
        }
        canvas.FillRoundedRect(layout.playButtonRect, btnRad, theme::kLime);
        const int playIconS = std::max(16, sy(22));
        DrawNavIcon(canvas, Rect{infoX + sx(26), btnY + (btnH - playIconS) / 2, playIconS, playIconS},
                    NavIcon::Play, theme::kTextOnLime);
        const int btnFontPx = std::max(15, sy(22));
        font.DrawText(canvas, infoX + sx(58), btnY + (btnH - btnFontPx) / 2,
                      en ? "PLAY" : "JUGAR", btnFontPx, theme::kTextOnLime, TextAlign::Left);

        int metaX = layout.playButtonRect.right() + sx(22);
        canvas.FillRect(Rect{metaX, btnY + sy(10), 1, btnH - sy(20)}, theme::kBorderStrong);
        metaX += sx(20);

        const std::string storeBadge = UpperShortStore(focusedGame->store);
        const int badgePx = std::max(13, sy(17));
        const int badgeTextW = font.MeasureText(storeBadge.c_str(), badgePx).width;
        const int badgeW = badgeTextW + sx(26);
        const int badgeH = sy(36);
        const Rect storeRect{metaX, btnY + (btnH - badgeH) / 2, badgeW, badgeH};
        canvas.FillRoundedRect(storeRect, badgeH / 2, StoreAccentColor(focusedGame->store));
        canvas.DrawRoundedRectOutline(storeRect, badgeH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, storeRect.x + storeRect.w / 2, storeRect.y + (storeRect.h - badgePx) / 2,
                      storeBadge.c_str(), badgePx, theme::kTextPrimary, TextAlign::Center);

        metaX = storeRect.right() + sx(12);
        if (focusedGame->supportedControls != 0) {
            const bool hasPad = (focusedGame->supportedControls & kUiControlGamepad) != 0;
            const bool hasKbm = (focusedGame->supportedControls & kUiControlKeyboardMouse) != 0;
            const int icS = std::max(16, sy(20));
            const int ctrlPadX = sx(10);
            const int ctrlGap = sx(8);
            const int ctrlCount = (hasPad ? 1 : 0) + (hasKbm ? 1 : 0);
            const int ctrlW = ctrlPadX * 2 + ctrlCount * icS + (ctrlCount > 1 ? ctrlGap : 0);
            const Rect ctrlR{metaX, btnY + (btnH - badgeH) / 2, ctrlW, badgeH};
            canvas.FillRoundedRect(ctrlR, badgeH / 2, Rgba{20, 26, 34, 235});
            canvas.DrawRoundedRectOutline(ctrlR, badgeH / 2, 1, theme::kBorderStrong);
            int ix = ctrlR.x + ctrlPadX;
            const int iy = ctrlR.y + (badgeH - icS) / 2;
            if (hasPad) {
                DrawNavIcon(canvas, Rect{ix, iy, icS, icS}, NavIcon::Gamepad, theme::kLime);
                ix += icS + ctrlGap;
            }
            if (hasKbm) {
                DrawNavIcon(canvas, Rect{ix, iy, icS, icS}, NavIcon::Keyboard, theme::kTextPrimary);
            }
            metaX = ctrlR.right() + sx(16);
        } else {
            metaX += sx(8);
        }
        canvas.FillRect(Rect{metaX, btnY + sy(10), 1, btnH - sy(20)}, theme::kBorderStrong);
        metaX += sx(20);

        const int chkS = std::max(16, sy(22));
        const int chkY = btnY + (btnH - chkS) / 2;
        canvas.FillCircle(static_cast<float>(metaX) + chkS * 0.5f,
                          static_cast<float>(chkY) + chkS * 0.5f,
                          chkS * 0.5f, st.signedIn ? theme::kLime : theme::kTextMuted);
        DrawNavIcon(canvas, Rect{metaX + 3, chkY + 3, chkS - 6, chkS - 6}, NavIcon::Check, theme::kTextOnLime);
        const char* statusTxt = st.signedIn
                                    ? (en ? "Connected to GeForce NOW" : "Conectado a GeForce NOW")
                                    : (en ? "Sign in to GeForce NOW" : "Sin sesión en GeForce NOW");
        const int stPx = std::max(13, sy(18));
        font.DrawText(canvas, metaX + chkS + sx(10), btnY + (btnH - stPx) / 2,
                      statusTxt, stPx, theme::kTextPrimary, TextAlign::Left);
    } else {
        const int titlePx = std::max(24, sy(40));
        const int titleY = tagY + sy(18);
        const char* heroTitle = !st.signedIn
                                    ? (en ? "Welcome to Play 4 Now" : "Bienvenido a Play 4 Now")
                                    : (st.catalogLoading
                                           ? (en ? "Syncing Your Library..." : "Sincronizando tu Biblioteca...")
                                           : (en ? "No Games in This Filter" : "Sin juegos en este filtro"));
        font.DrawText(canvas, infoX, titleY, heroTitle, titlePx, theme::kTextPrimary);

        const int descPx = std::max(14, sy(20));
        const char* heroDesc = !st.signedIn
                                   ? (en ? "Sign in with your NVIDIA GeForce NOW account to load your linked PC library and stream directly on PlayStation 4."
                                         : "Inicia sesión con tu cuenta de NVIDIA GeForce NOW para ver tus juegos vinculados y jugar en streaming desde tu PlayStation 4.")
                                   : (st.catalogLoading
                                          ? (en ? "Fetching your linked games, vertical covers and panoramic artwork..."
                                                : "Descargando tus juegos vinculados, portadas verticales y artes panorámicos...")
                                          : (en ? "Try another platform filter or press L1/R1 to explore the full Store catalog."
                                                : "Cambia el filtro de plataforma o pulsa L1/R1 para explorar el catálogo completo en Tienda."));
        font.DrawTextWrapped(canvas, Rect{infoX, titleY + titlePx + sy(16), maxInfoW, sy(90)},
                             heroDesc, descPx, theme::kTextSecondary, 2, sy(6));

        if (!st.signedIn) {
            const int btnY = layout.heroRect.bottom() - sy(88);
            layout.playButtonRect = Rect{infoX, btnY, sx(286), sy(54)};
            canvas.DrawRoundedGlow(layout.playButtonRect, sy(27), std::max(4, sx(8)), theme::kLimeGlow);
            canvas.FillRoundedRect(layout.playButtonRect, sy(27), theme::kLime);
            const int btnPx = std::max(15, sy(21));
            font.DrawText(canvas, layout.playButtonRect.x + layout.playButtonRect.w / 2,
                          layout.playButtonRect.y + (layout.playButtonRect.h - btnPx) / 2,
                          en ? "SIGN IN (QR)" : "INICIAR SESIÓN (QR)",
                          btnPx, theme::kTextOnLime, TextAlign::Center);
        }
    }

    if (st.hasRecoverableSession) {
        const int pillW = sx(440);
        const int pillH = sy(44);
        layout.resumePillRect = Rect{layout.heroRect.right() - pillW - sx(24),
                                     layout.heroRect.y + sy(22), pillW, pillH};
        canvas.FillRoundedRect(layout.resumePillRect, pillH / 2, Rgba{28, 34, 20, 236});
        canvas.DrawRoundedRectOutline(layout.resumePillRect, pillH / 2, 2, theme::kWarning);
        canvas.FillCircle(static_cast<float>(layout.resumePillRect.x + sx(20)),
                          static_cast<float>(layout.resumePillRect.y + pillH / 2),
                          std::max(4.0f, static_cast<float>(sy(6))), theme::kWarning);
        std::string recLabel = (en ? "ACTIVE: " : "SESIÓN ACTIVA: ") + st.recoverableTitle +
                               (en ? "  [△ Resume]" : "  [△ Reanudar]");
        const int recPx = std::max(12, sy(16));
        font.DrawTextEllipsis(canvas, layout.resumePillRect.x + sx(34),
                              layout.resumePillRect.y + (pillH - recPx) / 2,
                              pillW - sx(48), recLabel.c_str(), recPx, theme::kTextPrimary, TextAlign::Left);
    }

    const int filterRowY = layout.heroRect.bottom() + sy(22);
    const int filterRowH = sy(44);

    canvas.FillRoundedRect(Rect{marginX, filterRowY + sy(7), std::max(4, sx(5)), filterRowH - sy(14)}, 2, theme::kLime);
    const int secPx = std::max(18, sy(26));
    const int secW = font.DrawText(canvas, marginX + sx(16), filterRowY + (filterRowH - secPx) / 2,
                                   en ? "Your Library" : "Tu Biblioteca", secPx, theme::kTextPrimary);

    char countBuf[32];
    std::snprintf(countBuf, sizeof(countBuf), "%zu", games.size());
    const int cntPx = std::max(12, sy(16));
    const int cntW = font.MeasureText(countBuf, cntPx).width + sx(20);
    const Rect cntRect{marginX + sx(26) + secW, filterRowY + sy(8), cntW, filterRowH - sy(16)};
    canvas.FillRoundedRect(cntRect, cntRect.h / 2, theme::kSurfaceElevated);
    font.DrawText(canvas, cntRect.x + cntRect.w / 2, cntRect.y + (cntRect.h - cntPx) / 2,
                  countBuf, cntPx, theme::kTextSecondary, TextAlign::Center);

    const int pillFontPx = std::max(12, sy(17));
    const int pillH = sy(38);
    const int pillY = filterRowY + (filterRowH - pillH) / 2;
    const int pillGap = sx(10);
    int fx = cntRect.right() + sx(28);
    for (int i = 0; i < static_cast<int>(LibraryFilter::Count); ++i) {
        const auto f = static_cast<LibraryFilter>(i);
        const char* lbl = LibraryFilterLabel(f, st.language);
        const int tw = font.MeasureText(lbl, pillFontPx).width;
        const int pw = tw + sx(28);
        const Rect pr{fx, pillY, pw, pillH};
        layout.filterRects[static_cast<size_t>(i)] = pr;

        const bool isActive = (st.activeFilter == f);
        const bool isFocused = (st.focusZone == LibraryFocusZone::Filters && st.filterCursor == i && !st.profileMenuOpen);
        if (isFocused) {
            canvas.DrawRoundedGlow(pr, pillH / 2, std::max(3, sx(6)), theme::kLimeGlow);
            canvas.FillRoundedRect(pr, pillH / 2, theme::kLime);
            canvas.DrawRoundedRectOutline(pr, pillH / 2, 2, theme::kLimeBright);
        } else if (isActive) {
            canvas.FillRoundedRect(pr, pillH / 2, theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(pr, pillH / 2, 1, theme::kLime);
        } else {
            canvas.FillRoundedRect(pr, pillH / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(pr, pillH / 2, 1, theme::kBorderSubtle);
        }
        const Rgba fg = isFocused ? theme::kTextOnLime : (isActive ? theme::kLime : theme::kTextSecondary);
        font.DrawText(canvas, pr.x + pr.w / 2, pr.y + (pr.h - pillFontPx) / 2,
                      lbl, pillFontPx, fg, TextAlign::Center);
        fx += pw + pillGap;
    }

    if (!games.empty()) {
        char posBuf[40];
        std::snprintf(posBuf, sizeof(posBuf), "%d / %zu",
                      std::clamp(st.selectedCard, 0, static_cast<int>(games.size()) - 1) + 1,
                      games.size());
        const int posPx = std::max(13, sy(17));
        font.DrawText(canvas, W - marginX, filterRowY + (filterRowH - posPx) / 2,
                      posBuf, posPx, theme::kTextMuted, TextAlign::Right);
    }

    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    const int rowTop = filterRowY + filterRowH + sy(22);
    const int rowAvailH = layout.footerRect.y - rowTop - sy(12);
    layout.cardsRowRect = Rect{marginX, rowTop, contentW, std::max(120, rowAvailH)};

    const int gap = sx(22);
    const int cardW = (contentW - gap * (kLibraryVisibleCards - 1)) / kLibraryVisibleCards;
    const int cardH = std::min(sy(334), std::max(sy(180), rowAvailH - sy(64)));
    const int cardY = rowTop + sy(10);
    const int cardRad = std::max(8, sy(theme::kCardRadius));

    if (!games.empty()) {
        const int count = static_cast<int>(games.size());
        const int start = std::clamp(st.scrollOffset, 0, std::max(0, count - 1));
        const int visible = std::min(kLibraryVisibleCards, count - start);

        if (imageCache) {
            const int preEnd = std::min(count, start + visible + 2);
            for (int idx = start; idx < preEnd; ++idx) {
                if (!games[static_cast<size_t>(idx)].imageUrl.empty()) {
                    (void)imageCache->RequestCover(games[static_cast<size_t>(idx)].imageUrl);
                }
            }
        }

        int focusedSlot = -1;
        layout.visibleCardRects.resize(static_cast<size_t>(visible));
        layout.visibleCardIndices.resize(static_cast<size_t>(visible));

        auto drawCardAt = [&](int slot, bool isFocused) {
            const int gameIdx = start + slot;
            const auto& item = games[static_cast<size_t>(gameIdx)];
            const int baseX = marginX + slot * (cardW + gap);
            const int expandX = isFocused ? sx(7) : 0;
            const int expandY = isFocused ? sy(9) : 0;
            const Rect r{baseX - expandX, cardY - expandY, cardW + expandX * 2, cardH + expandY * 2};
            layout.visibleCardRects[static_cast<size_t>(slot)] = r;
            layout.visibleCardIndices[static_cast<size_t>(slot)] = gameIdx;

            if (isFocused) {
                canvas.DrawRoundedGlow(r, cardRad, std::max(5, sx(10)), theme::kLimeGlow);
            }

            std::shared_ptr<const RgbaImage> cover;
            if (imageCache && !item.imageUrl.empty()) {
                cover = imageCache->RequestCover(item.imageUrl, true);
            }
            if (cover && cover->valid()) {
                canvas.BlitImageCover(*cover, r, cardRad, 255);
                const int scrimH = r.h / 4;
                canvas.FillRoundedGradientV(Rect{r.x, r.bottom() - scrimH, r.w, scrimH},
                                            cardRad, Rgba{10, 14, 18, 0}, Rgba{10, 14, 18, 170});
            } else {
                canvas.FillRoundedGradientV(r, cardRad, theme::kSurfaceElevated, theme::kCardPlaceholder);
                const std::string init = MakeInitials(item.title);
                const int initPx = std::max(24, sy(46));
                font.DrawText(canvas, r.x + r.w / 2, r.y + r.h / 2 - initPx / 2 - sy(10),
                              init.c_str(), initPx, isFocused ? theme::kLime : theme::kBorderStrong,
                              TextAlign::Center);
            }

            const std::string stShort = UpperShortStore(item.store);
            const int tagPx = std::max(10, sy(13));
            const int tagH = sy(22);
            const bool hasPad = (item.supportedControls & kUiControlGamepad) != 0;
            const bool hasKbm = (item.supportedControls & kUiControlKeyboardMouse) != 0;
            const int ctrlIc = std::max(12, sy(15));
            const int ctrlCount = (hasPad ? 1 : 0) + (hasKbm ? 1 : 0);
            const int ctrlPillW = (ctrlCount > 0) ? (sx(10) + ctrlCount * ctrlIc + (ctrlCount > 1 ? sx(5) : 0)) : 0;
            const int maxTagW = std::max(sx(36), r.w - sx(20) - (ctrlPillW > 0 ? (ctrlPillW + sx(6)) : 0));
            const int tagW = std::min(font.MeasureText(stShort.c_str(), tagPx).width + sx(14), maxTagW);
            const Rect tagR{r.x + sx(10), r.bottom() - tagH - sy(10), tagW, tagH};
            canvas.FillRoundedRect(tagR, 6, Rgba{11, 14, 18, 215});
            font.DrawTextEllipsis(canvas, tagR.x + sx(7), tagR.y + (tagH - tagPx) / 2,
                                  tagR.w - sx(14), stShort.c_str(), tagPx, theme::kTextSecondary, TextAlign::Left);
            if (ctrlPillW > 0) {
                const Rect cR{tagR.right() + sx(6), tagR.y, ctrlPillW, tagH};
                canvas.FillRoundedRect(cR, 6, Rgba{11, 14, 18, 215});
                int cxIcon = cR.x + sx(5);
                const int cyIcon = cR.y + (tagH - ctrlIc) / 2;
                if (hasPad) {
                    DrawNavIcon(canvas, Rect{cxIcon, cyIcon, ctrlIc, ctrlIc}, NavIcon::Gamepad, theme::kLime);
                    cxIcon += ctrlIc + sx(5);
                }
                if (hasKbm) {
                    DrawNavIcon(canvas, Rect{cxIcon, cyIcon, ctrlIc, ctrlIc}, NavIcon::Keyboard, theme::kTextPrimary);
                }
            }

            if (item.favorite) {
                const int favS = std::max(22, sy(28));
                const Rect favR{r.right() - favS - sx(10), r.y + sy(10), favS, favS};
                canvas.FillCircle(static_cast<float>(favR.x) + favS * 0.5f,
                                  static_cast<float>(favR.y) + favS * 0.5f,
                                  favS * 0.5f, Rgba{11, 14, 18, 215});
                DrawNavIcon(canvas, Rect{favR.x + 5, favR.y + 5, favS - 10, favS - 10}, NavIcon::Heart, theme::kLime);
            }

            if (isFocused) {
                canvas.DrawRoundedRectOutline(r, cardRad, std::max(2, sx(3)), theme::kLime);
            } else {
                canvas.DrawRoundedRectOutline(r, cardRad, 1, theme::kBorderSubtle);
            }

            const int namePx = std::max(13, sy(17));
            const int nameY = cardY + cardH + sy(14);
            font.DrawTextEllipsis(canvas, baseX + sx(2), nameY, cardW - sx(4),
                                  item.title.c_str(), namePx,
                                  isFocused ? theme::kTextPrimary : theme::kTextSecondary,
                                  TextAlign::Left);
        };

        for (int slot = 0; slot < visible; ++slot) {
            const int gameIdx = start + slot;
            const bool isFocused = (st.focusZone == LibraryFocusZone::Cards && !st.profileMenuOpen &&
                                    gameIdx == st.selectedCard);
            if (isFocused) {
                focusedSlot = slot;
                continue;
            }
            drawCardAt(slot, false);
        }
        if (focusedSlot >= 0) {
            drawCardAt(focusedSlot, true);
        }

        if (start > 0) {
            const int chS = std::max(18, sy(26));
            canvas.FillCircle(static_cast<float>(marginX - sx(24)), static_cast<float>(cardY + cardH / 2),
                              static_cast<float>(chS) * 0.65f, theme::kSurfaceElevated);
            font.DrawText(canvas, marginX - sx(24), cardY + cardH / 2 - sy(10),
                          "<", std::max(14, sy(20)), theme::kLime, TextAlign::Center);
        }
        if (start + visible < count) {
            const int chS = std::max(18, sy(26));
            canvas.FillCircle(static_cast<float>(W - marginX + sx(24)), static_cast<float>(cardY + cardH / 2),
                              static_cast<float>(chS) * 0.65f, theme::kSurfaceElevated);
            DrawNavIcon(canvas, Rect{W - marginX + sx(24) - chS / 2, cardY + cardH / 2 - chS / 2, chS, chS},
                        NavIcon::ChevronRight, theme::kLime);
        }
    } else {
        if (st.catalogLoading) {
            for (int slot = 0; slot < kLibraryVisibleCards; ++slot) {
                const int bx = marginX + slot * (cardW + gap);
                canvas.FillRoundedRect(Rect{bx, cardY, cardW, cardH}, cardRad, theme::kSurface);
                canvas.DrawRoundedRectOutline(Rect{bx, cardY, cardW, cardH}, cardRad, 1, theme::kDivider);
            }
            const int barW = sx(420);
            const int barH = std::max(5, sy(7));
            const int barX = (W - barW) / 2;
            const int barY = cardY + cardH / 2;
            canvas.FillRoundedRect(Rect{barX, barY, barW, barH}, barH / 2, theme::kSurfaceElevated);
            const int segW = barW / 3;
            const int travel = std::max(1, barW - segW);
            const int phase = static_cast<int>((nowMs / 4u) % static_cast<uint32_t>(2 * travel));
            const int segX = barX + (phase <= travel ? phase : 2 * travel - phase);
            canvas.FillRoundedRect(Rect{segX, barY, segW, barH}, barH / 2, theme::kLime);
        } else {
            const Rect emptyBox{marginX, cardY, contentW, std::min(sy(230), cardH)};
            canvas.FillRoundedRect(emptyBox, heroRad, theme::kSurface);
            canvas.DrawRoundedRectOutline(emptyBox, heroRad, 1, theme::kBorderSubtle);
            const char* msg = !st.signedIn
                                  ? (en ? "Press X to sign in to GeForce NOW and load your games"
                                        : "Pulsa X para iniciar sesión en GeForce NOW y cargar tu biblioteca")
                                  : (st.catalogError
                                         ? (en ? "Could not load your library. Press X to retry."
                                               : "No se pudo cargar tu biblioteca. Pulsa X para reintentar.")
                                         : (en ? "No games match this filter. Press □ to switch filter or R1 for Store."
                                               : "No hay juegos en este filtro. Pulsa □ para cambiar filtro o R1 para Tienda."));
            const int msgPx = std::max(15, sy(22));
            font.DrawText(canvas, emptyBox.x + emptyBox.w / 2, emptyBox.y + emptyBox.h / 2 - msgPx / 2,
                          msg, msgPx, theme::kTextSecondary, TextAlign::Center);
        }
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, st.signedIn ? "Jugar" : "Iniciar sesión"},
        {PadGlyph::Square, "Filtro"},
        {PadGlyph::Triangle, st.hasRecoverableSession ? "Reanudar sesión" : "Buscar en Tienda"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, st.signedIn ? "Play" : "Sign In"},
        {PadGlyph::Square, "Filter"},
        {PadGlyph::Triangle, st.hasRecoverableSession ? "Resume Session" : "Search Store"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — VERSION " + (st.appVersion.empty() ? std::string("1.24") : st.appVersion);
    DrawFooterHints(canvas, font, layout.footerRect, en ? hintsEn : hintsEs, 5, rightVer.c_str());

    if (st.profileMenuOpen) {
        ProfileMenuState pm{};
        pm.language = st.language;
        pm.signedIn = st.signedIn;
        pm.hasRecoverableSession = st.hasRecoverableSession;
        pm.selectedIndex = st.profileSelection;
        pm.userName = st.userName;
        pm.userSubtitle = st.userSubtitle;
        pm.linkedSummary = st.linkedSummary;
        const ProfileMenuLayout pml = DrawProfileDropdown(canvas, font, layout.topBar, pm);
        layout.profilePanelRect = pml.panelRect;
        layout.profileItemRects = pml.itemRects;
        layout.profileItemActions = pml.itemActions;
    }

    return layout;
}

LibraryCommand LibraryHandleClick(LibraryViewState& st,
                                  const LibraryLayout& layout,
                                  const std::vector<LibraryGameItem>& games,
                                  int x, int y) {
    LibraryCommand cmd{};

    if (st.profileMenuOpen) {
        for (size_t i = 0; i < layout.profileItemRects.size() && i < layout.profileItemActions.size(); ++i) {
            if (layout.profileItemRects[i].contains(x, y)) {
                st.profileSelection = static_cast<int>(i);
                st.profileMenuOpen = false;
                st.focusZone = LibraryFocusZone::Cards;
                cmd.kind = LibraryCommandKind::ProfileMenuAction;
                cmd.profileAction = layout.profileItemActions[i];
                return cmd;
            }
        }
        st.profileMenuOpen = false;
        st.focusZone = LibraryFocusZone::Cards;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            LibraryToggleProfileMenu(st);
            return cmd;
        }
        if (topHit != static_cast<int>(UiTab::Library)) {
            cmd.kind = LibraryCommandKind::OpenTab;
            cmd.tab = static_cast<UiTab>(topHit);
        }
        return cmd;
    }

    if (st.hasRecoverableSession && layout.resumePillRect.contains(x, y)) {
        cmd.kind = LibraryCommandKind::ResumeActiveSession;
        return cmd;
    }

    if (layout.playButtonRect.contains(x, y)) {
        st.focusZone = LibraryFocusZone::Cards;
        return LibraryActivate(st, games);
    }

    for (size_t i = 0; i < layout.filterRects.size(); ++i) {
        if (layout.filterRects[i].contains(x, y)) {
            st.activeFilter = static_cast<LibraryFilter>(i);
            st.filterCursor = static_cast<int>(i);
            st.selectedCard = 0;
            st.scrollOffset = 0;
            st.focusZone = LibraryFocusZone::Cards;
            cmd.kind = LibraryCommandKind::FilterChanged;
            return cmd;
        }
    }

    for (size_t i = 0; i < layout.visibleCardRects.size() && i < layout.visibleCardIndices.size(); ++i) {
        if (layout.visibleCardRects[i].contains(x, y)) {
            const int gameIdx = layout.visibleCardIndices[i];
            st.focusZone = LibraryFocusZone::Cards;
            if (st.selectedCard == gameIdx && st.signedIn &&
                gameIdx >= 0 && gameIdx < static_cast<int>(games.size())) {
                cmd.kind = LibraryCommandKind::LaunchGame;
                cmd.catalogIndex = games[static_cast<size_t>(gameIdx)].catalogIndex;
            } else {
                st.selectedCard = gameIdx;
            }
            return cmd;
        }
    }

    return cmd;
}

}  // namespace p4n::ui
