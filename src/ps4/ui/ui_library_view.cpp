/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_library_view.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string LibUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

std::string LibShortStore(const std::string& raw) {
    if (raw.empty()) return "GFN";
    const std::string up = LibUpperAscii(raw);
    if (up.find("STEAM") != std::string::npos) return "STEAM";
    if (up.find("EPIC") != std::string::npos) return "EPIC";
    if (up.find("UBI") != std::string::npos || up.find("UPLAY") != std::string::npos) return "UBISOFT";
    if (up.find("XBOX") != std::string::npos || up.find("MICROSOFT") != std::string::npos) return "XBOX";
    if (up.find("EA") == 0 || up.find("ORIGIN") != std::string::npos) return "EA";
    if (up.find("GOG") != std::string::npos) return "GOG";
    if (up.find("BATTLE") != std::string::npos) return "B.NET";
    return up.size() > 8 ? up.substr(0, 8) : up;
}

Rgba LibStoreBg(const std::string& store) {
    const std::string up = LibShortStore(store);
    if (up == "STEAM") return Rgba{32, 58, 82, 232};
    if (up == "EPIC") return Rgba{38, 42, 50, 232};
    if (up == "UBISOFT") return Rgba{36, 58, 112, 232};
    if (up == "XBOX") return Rgba{22, 102, 40, 232};
    if (up == "GOG") return Rgba{92, 42, 118, 232};
    if (up == "EA") return Rgba{122, 34, 42, 232};
    if (up == "B.NET") return Rgba{22, 74, 128, 232};
    return Rgba{24, 32, 42, 232};
}

void DrawLibraryCard(Canvas& canvas,
                     const FontRenderer& font,
                     const Rect& r,
                     const LibraryGameItem& item,
                     bool focused,
                     const std::shared_ptr<const RgbaImage>& coverImg,
                     int W, int H) {
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const int rad = std::max(8, sy(13));

    if (focused) {
        canvas.DrawRoundedGlow(r, rad, std::max(5, sx(10)), theme::kLimeGlow);
    }

    canvas.FillRoundedRect(r, rad, theme::kSurfaceElevated);

    if (coverImg && coverImg->valid()) {
        canvas.BlitImageCover(*coverImg, r, rad, 255);
    } else {
        canvas.FillRoundedGradientV(r, rad, Rgba{26, 35, 44, 255}, Rgba{14, 19, 25, 255});
        const int phPx = std::max(12, sy(17));
        font.DrawTextWrapped(canvas, Rect{r.x + sx(12), r.y + r.h / 2 - sy(28), r.w - sx(24), sy(64)},
                             item.title.c_str(), phPx, theme::kTextSecondary, 3, sy(4));
    }

    const int gradH = std::max(sy(54), (r.h * 34) / 100);
    canvas.FillGradientV(Rect{r.x, r.bottom() - gradH, r.w, gradH},
                         Rgba{8, 11, 15, 0}, Rgba{8, 11, 15, 236});

    // Logo vectorial de la tienda + etiqueta compacta en esquina superior izquierda (v1.26.12)
    const int pad = sx(9);
    const int badgeH = sy(24);
    const int logoS = std::max(13, sy(16));
    const int badgePx = std::max(9, sy(11));
    const std::string stLbl = LibShortStore(item.store);
    const StoreLogo sLogo = ParseStoreLogo(item.store);
    const int txtW = font.MeasureText(stLbl.c_str(), badgePx).width;
    const int stW = std::min(r.w - pad * 2 - (item.favorite ? sx(30) : 0),
                             sx(8) + logoS + sx(5) + txtW + sx(8));
    const Rect stR{r.x + pad, r.y + pad, std::max(logoS + sx(10), stW), badgeH};
    canvas.FillRoundedRect(stR, sy(7), LibStoreBg(item.store));
    canvas.DrawRoundedRectOutline(stR, sy(7), 1, Rgba{255, 255, 255, 42});
    DrawStoreLogo(canvas, Rect{stR.x + sx(5), stR.y + (badgeH - logoS) / 2, logoS, logoS},
                  sLogo, theme::kTextPrimary);
    if (stR.w > logoS + sx(18)) {
        font.DrawTextEllipsis(canvas, stR.x + sx(5) + logoS + sx(4), stR.y + (badgeH - badgePx) / 2,
                              stR.w - logoS - sx(14), stLbl.c_str(), badgePx, theme::kTextPrimary);
    }

    const char* tierTxt = RequiredTierBadgeText(item.minTier);
    const bool hasTier = (tierTxt && tierTxt[0] != '\0');
    int rightEdge = r.right() - pad;
    if (hasTier) {
        const bool isUlt = (MembershipTierRank(item.minTier) >= 2);
        const int tPx = std::max(8, sy(10));
        const int tw = font.MeasureText(tierTxt, tPx).width + sx(12);
        const Rect tR{rightEdge - tw, r.y + pad, tw, badgeH};
        const Rgba tBg = isUlt ? Rgba{42, 18, 66, 235} : Rgba{14, 38, 62, 235};
        const Rgba tFg = isUlt ? Rgba{206, 130, 255, 255} : Rgba{86, 196, 255, 255};
        canvas.FillRoundedRect(tR, sy(6), tBg);
        canvas.DrawRoundedRectOutline(tR, sy(6), 1, tFg);
        font.DrawText(canvas, tR.x + tR.w / 2, tR.y + (badgeH - tPx) / 2, tierTxt, tPx, tFg, TextAlign::Center);
        rightEdge = tR.x - sx(5);
    }

    if (item.favorite) {
        const int hs = std::max(13, sy(17));
        const Rect hBg{rightEdge - hs - sx(6), r.y + pad, hs + sx(6), badgeH};
        canvas.FillRoundedRect(hBg, sy(7), Rgba{12, 16, 22, 205});
        DrawNavIcon(canvas, Rect{hBg.x + sx(3), hBg.y + (badgeH - hs) / 2, hs, hs}, NavIcon::Heart, theme::kLime);
    }

    const int titlePx = std::max(11, sy(15));
    font.DrawTextEllipsis(canvas, r.x + pad, r.bottom() - sy(27), r.w - pad * 2,
                          item.title.c_str(), titlePx,
                          focused ? Rgba{255, 255, 255, 255} : theme::kTextPrimary);

    if (focused) {
        canvas.DrawRoundedRectOutline(r, rad, 3, theme::kLime);
    } else {
        canvas.DrawRoundedRectOutline(r, rad, 1, theme::kBorderSubtle);
    }
}

}  // namespace

int MembershipTierRank(const std::string& tierLabel) {
    if (tierLabel.empty()) return 0;
    std::string up;
    up.reserve(tierLabel.size());
    for (unsigned char c : tierLabel) {
        up.push_back((c >= 'a' && c <= 'z') ? static_cast<char>(c - ('a' - 'A')) : static_cast<char>(c));
    }
    if (up.find("ULTIMATE") != std::string::npos ||
        up.find("4080") != std::string::npos ||
        up.find("3080") != std::string::npos) {
        return 2;
    }
    if (up.find("PERFORMANCE") != std::string::npos ||
        up.find("PRIORITY") != std::string::npos ||
        up.find("PREMIUM") != std::string::npos ||
        up.find("FOUNDERS") != std::string::npos) {
        return 1;
    }
    return 0;
}

const char* RequiredTierBadgeText(const std::string& minTierLabel) {
    const int rank = MembershipTierRank(minTierLabel);
    if (rank >= 2) return "ULTIMATE";
    if (rank == 1) return "PREMIUM";
    return "";
}

bool GameRequiresTierUpgrade(const std::string& minTierLabel, const std::string& userTier) {
    const int req = MembershipTierRank(minTierLabel);
    if (req <= 0) return false;
    return MembershipTierRank(userTier) < req;
}

void ClampLibraryState(LibraryViewState& st, int recentCount, int allCount) {
    (void)recentCount;
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 3);
    const auto pActions = BuildProfileMenuActions(st.signedIn);
    if (pActions.empty()) {
        st.profileSelection = 0;
    } else {
        st.profileSelection = std::clamp(st.profileSelection, 0, static_cast<int>(pActions.size()) - 1);
    }

    st.recentSelected = 0;
    st.recentScroll = 0;

    if (allCount <= 0) {
        st.gridSelected = 0;
        st.gridScrollRow = 0;
    } else {
        st.gridSelected = std::clamp(st.gridSelected, 0, allCount - 1);
        const int totalRows = (allCount + kLibraryGridCols - 1) / kLibraryGridCols;
        const int curRow = st.gridSelected / kLibraryGridCols;
        if (curRow < st.gridScrollRow) st.gridScrollRow = curRow;
        if (curRow >= st.gridScrollRow + kLibraryGridVisibleRows) {
            st.gridScrollRow = curRow - kLibraryGridVisibleRows + 1;
        }
        const int maxRowScroll = std::max(0, totalRows - kLibraryGridVisibleRows);
        st.gridScrollRow = std::clamp(st.gridScrollRow, 0, maxRowScroll);
    }

    if (st.profileMenuOpen) {
        st.focusZone = LibraryFocusZone::ProfileMenu;
    } else {
        if (st.focusZone == LibraryFocusZone::ProfileMenu || st.focusZone == LibraryFocusZone::RecentRow) {
            st.focusZone = (allCount > 0) ? LibraryFocusZone::LibraryGrid : LibraryFocusZone::TopBar;
        } else if (st.focusZone == LibraryFocusZone::LibraryGrid && allCount <= 0) {
            st.focusZone = LibraryFocusZone::TopBar;
        }
    }
}

int LibraryFocusedCatalogIndex(const LibraryViewState& st,
                               const std::vector<LibraryGameItem>& recentGames,
                               const std::vector<LibraryGameItem>& allGames) {
    (void)recentGames;
    if (!allGames.empty()) {
        const int idx = std::clamp(st.gridSelected, 0, static_cast<int>(allGames.size()) - 1);
        return allGames[static_cast<size_t>(idx)].catalogIndex;
    }
    return -1;
}

LibraryCommand LibraryMoveHorizontal(LibraryViewState& st, int recentCount, int allCount, int dir) {
    LibraryCommand cmd{};
    if (dir == 0 || st.profileMenuOpen) return cmd;
    ClampLibraryState(st, recentCount, allCount);
    const int step = (dir > 0) ? 1 : -1;

    switch (st.focusZone) {
        case LibraryFocusZone::TopBar:
            st.topBarSelection = (st.topBarSelection + step + 4) % 4;
            break;
        case LibraryFocusZone::RecentRow:
        case LibraryFocusZone::LibraryGrid:
            if (allCount > 0) {
                const int row = st.gridSelected / kLibraryGridCols;
                const int col = st.gridSelected % kLibraryGridCols;
                const int rowStart = row * kLibraryGridCols;
                const int rowEnd = std::min(allCount - 1, rowStart + kLibraryGridCols - 1);
                st.gridSelected = rowStart + std::clamp(col + step, 0, rowEnd - rowStart);
                ClampLibraryState(st, recentCount, allCount);
            }
            break;
        case LibraryFocusZone::ProfileMenu:
            break;
    }
    return cmd;
}

LibraryCommand LibraryMoveVertical(LibraryViewState& st, int recentCount, int allCount, int dir) {
    LibraryCommand cmd{};
    if (dir == 0) return cmd;
    ClampLibraryState(st, recentCount, allCount);
    const int step = (dir > 0) ? 1 : -1;

    if (st.profileMenuOpen) {
        const auto pActions = BuildProfileMenuActions(st.signedIn);
        if (!pActions.empty()) {
            const int n = static_cast<int>(pActions.size());
            st.profileSelection = (st.profileSelection + step + n) % n;
        }
        return cmd;
    }

    if (dir > 0) {
        if (st.focusZone == LibraryFocusZone::TopBar) {
            if (allCount > 0) st.focusZone = LibraryFocusZone::LibraryGrid;
        } else if (st.focusZone == LibraryFocusZone::LibraryGrid && allCount > 0) {
            const int next = st.gridSelected + kLibraryGridCols;
            if (next < allCount) {
                st.gridSelected = next;
            } else {
                const int curRow = st.gridSelected / kLibraryGridCols;
                const int lastRow = (allCount - 1) / kLibraryGridCols;
                if (curRow < lastRow) st.gridSelected = allCount - 1;
            }
        }
    } else {
        if (st.focusZone == LibraryFocusZone::LibraryGrid && allCount > 0) {
            if (st.gridSelected >= kLibraryGridCols) {
                st.gridSelected -= kLibraryGridCols;
            } else {
                st.focusZone = LibraryFocusZone::TopBar;
                st.topBarSelection = static_cast<int>(UiTab::Library);
            }
        }
    }

    ClampLibraryState(st, recentCount, allCount);
    return cmd;
}

LibraryCommand LibraryActivate(LibraryViewState& st,
                               const std::vector<LibraryGameItem>& recentGames,
                               const std::vector<LibraryGameItem>& allGames) {
    LibraryCommand cmd{};
    ClampLibraryState(st, static_cast<int>(recentGames.size()), static_cast<int>(allGames.size()));

    if (st.profileMenuOpen) {
        const auto pActions = BuildProfileMenuActions(st.signedIn);
        if (!pActions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(pActions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = !allGames.empty() ? LibraryFocusZone::LibraryGrid : LibraryFocusZone::TopBar;
            cmd.kind = LibraryCommandKind::ProfileMenuAction;
            cmd.profileAction = pActions[static_cast<size_t>(idx)];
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
            if (allGames.empty()) {
                cmd.kind = st.signedIn ? LibraryCommandKind::RefreshLibrary : LibraryCommandKind::OpenLogin;
                return cmd;
            }
            st.focusZone = LibraryFocusZone::LibraryGrid;
            cmd.kind = LibraryCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == LibraryFocusZone::LibraryGrid &&
        st.gridSelected >= 0 && st.gridSelected < static_cast<int>(allGames.size())) {
        cmd.kind = LibraryCommandKind::OpenGameDetail;
        cmd.catalogIndex = allGames[static_cast<size_t>(st.gridSelected)].catalogIndex;
        return cmd;
    }

    if (!st.signedIn) {
        cmd.kind = LibraryCommandKind::OpenLogin;
    } else {
        cmd.kind = LibraryCommandKind::RefreshLibrary;
    }
    return cmd;
}

bool LibraryCancel(LibraryViewState& st) {
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = LibraryFocusZone::LibraryGrid;
        return true;
    }
    if (st.focusZone == LibraryFocusZone::TopBar) {
        st.focusZone = LibraryFocusZone::LibraryGrid;
        return true;
    }
    return false;
}

void LibraryToggleProfileMenu(LibraryViewState& st) {
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.profileSelection = 0;
        st.focusZone = LibraryFocusZone::ProfileMenu;
    } else {
        st.focusZone = LibraryFocusZone::LibraryGrid;
    }
}

LibraryLayout DrawLibraryView(Canvas& canvas,
                              const FontRenderer& font,
                              const LibraryViewState& st,
                              const std::vector<LibraryGameItem>& recentGames,
                              const std::vector<LibraryGameItem>& allGames,
                              UiImageCache* imageCache,
                              const RgbaImage* brandLogo,
                              uint32_t nowMs) {
    (void)recentGames;
    LibraryLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    // Fondo dinamico segun la portada enfocada en Biblioteca (v1.26.12), cacheado en Canvas
    std::shared_ptr<const RgbaImage> dynBg;
    if (imageCache && !allGames.empty()) {
        const int fIdx = std::clamp(st.gridSelected, 0, static_cast<int>(allGames.size()) - 1);
        const auto& focusedGame = allGames[static_cast<size_t>(fIdx)];
        const std::string& heroUrl = !focusedGame.heroImageUrl.empty() ? focusedGame.heroImageUrl : focusedGame.imageUrl;
        if (!heroUrl.empty()) {
            dynBg = imageCache->RequestHeroDebounced(heroUrl, nowMs, 220);
            if (!dynBg && !focusedGame.imageUrl.empty()) {
                dynBg = imageCache->RequestCover(focusedGame.imageUrl, false);
            }
        }
    }
    const RgbaImage* bgPtr = (dynBg && dynBg->valid()) ? dynBg.get() : nullptr;
    if (bgPtr) {
        static Canvas s_cachedLibBg;
        static const RgbaImage* s_cachedLibPtr = nullptr;
        static int s_cachedLibW = 0, s_cachedLibH = 0;
        if (s_cachedLibW != W || s_cachedLibH != H || s_cachedLibPtr != bgPtr || s_cachedLibBg.Empty()) {
            s_cachedLibBg.Resize(W, H);
            s_cachedLibBg.BlitImageCover(*bgPtr, Rect{0, 0, W, H}, 0, 255);
            s_cachedLibBg.FillGradientV(Rect{0, 0, W, H}, Rgba{8, 11, 15, 198}, Rgba{8, 11, 14, 244});
            s_cachedLibPtr = bgPtr;
            s_cachedLibW = W;
            s_cachedLibH = H;
        }
        canvas.BlitRawCanvas(s_cachedLibBg);
    } else {
        canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});
    }

    TopBarState tb{};
    tb.activeTab = (st.focusZone == LibraryFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3))
                       : UiTab::Library;
    tb.topBarFocused = (st.focusZone == LibraryFocusZone::TopBar && !st.profileMenuOpen);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;
    const int topY = layout.topBar.barRect.bottom() + sy(18);
    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    int curY = topY;

    if (st.hasRecoverableSession) {
        const int pillH = sy(42);
        layout.resumePillRect = Rect{marginX, curY, contentW, pillH};
        canvas.FillRoundedRect(layout.resumePillRect, sy(10), Rgba{42, 34, 14, 232});
        canvas.DrawRoundedRectOutline(layout.resumePillRect, sy(10), 1, theme::kWarning);
        const int pPx = std::max(12, sy(16));
        const std::string recMsg = (en ? "ACTIVE SESSION READY TO RESUME: " : "SESIÓN ACTIVA LISTA PARA REANUDAR: ") +
                                   (!st.recoverableTitle.empty() ? st.recoverableTitle : "GeForce NOW");
        font.DrawTextEllipsis(canvas, layout.resumePillRect.x + sx(18), curY + (pillH - pPx) / 2,
                              contentW - sx(240), recMsg.c_str(), pPx, theme::kWarning);
        font.DrawText(canvas, layout.resumePillRect.right() - sx(18), curY + (pillH - pPx) / 2,
                      en ? "[△] Resume" : "[△] Reanudar", pPx, theme::kTextPrimary, TextAlign::Right);
        curY += pillH + sy(14);
    }

    if (allGames.empty()) {
        const Rect box{marginX, curY + sy(80), contentW, sy(320)};
        canvas.FillRoundedRect(box, sy(18), theme::kSurface);
        canvas.DrawRoundedRectOutline(box, sy(18), 1, theme::kBorderSubtle);

        if (st.catalogLoading) {
            font.DrawText(canvas, W / 2, box.y + sy(76),
                          en ? "Loading your GeForce NOW library..." : "Cargando tu biblioteca de GeForce NOW...",
                          std::max(18, sy(28)), theme::kTextPrimary, TextAlign::Center);
            const int barW = sx(380);
            const int barH = std::max(5, sy(7));
            const Rect barBg{(W - barW) / 2, box.y + sy(146), barW, barH};
            canvas.FillRoundedRect(barBg, barH / 2, theme::kSurfaceElevated);
            const int segW = barW / 3;
            const int span = barW + segW;
            const int pos = static_cast<int>((nowMs / 3u) % static_cast<uint32_t>(span)) - segW;
            canvas.PushClip(barBg);
            canvas.FillRoundedRect(Rect{barBg.x + pos, barBg.y, segW, barH}, barH / 2, theme::kLime);
            canvas.PopClip();
        } else if (!st.signedIn) {
            font.DrawText(canvas, W / 2, box.y + sy(66),
                          en ? "Sign in to GeForce NOW" : "Inicia sesión en GeForce NOW",
                          std::max(20, sy(30)), theme::kTextPrimary, TextAlign::Center);
            font.DrawText(canvas, W / 2, box.y + sy(118),
                          en ? "Connect your NVIDIA account to view your library and play in the cloud."
                             : "Conecta tu cuenta NVIDIA para ver tus juegos vinculados y jugar en la nube.",
                          std::max(13, sy(19)), theme::kTextSecondary, TextAlign::Center);
            const Rect cta{(W - sx(280)) / 2, box.y + sy(186), sx(280), sy(52)};
            layout.emptyCtaRect = cta;
            const bool ctaReady = (st.focusZone == LibraryFocusZone::TopBar && st.topBarSelection == 0 && !st.profileMenuOpen);
            if (ctaReady) {
                canvas.DrawRoundedGlow(cta, cta.h / 2, std::max(5, sx(9)), theme::kLimeGlow);
            }
            canvas.FillRoundedRect(cta, cta.h / 2, theme::kLime);
            if (ctaReady) {
                canvas.DrawRoundedRectOutline(cta, cta.h / 2, 2, Rgba{255, 255, 255, 225});
            }
            font.DrawText(canvas, cta.x + cta.w / 2, cta.y + (cta.h - std::max(14, sy(19))) / 2,
                          en ? "[X] Sign In" : "[X] Iniciar sesión",
                          std::max(14, sy(19)), theme::kTextOnLime, TextAlign::Center);
        } else {
            font.DrawText(canvas, W / 2, box.y + sy(72),
                          st.catalogError
                              ? (en ? "Could not load your library" : "No se pudo cargar tu biblioteca")
                              : (en ? "Your library is empty" : "Tu biblioteca está vacía"),
                          std::max(18, sy(28)), theme::kTextPrimary, TextAlign::Center);
            font.DrawText(canvas, W / 2, box.y + sy(124),
                          en ? "Open Store to browse games or press Cross to refresh."
                             : "Abre Tienda para explorar el catálogo o pulsa X para actualizar.",
                          std::max(13, sy(19)), theme::kTextSecondary, TextAlign::Center);
            const Rect cta{(W - sx(260)) / 2, box.y + sy(188), sx(260), sy(50)};
            layout.emptyCtaRect = cta;
            canvas.FillRoundedRect(cta, cta.h / 2, theme::kLime);
            font.DrawText(canvas, cta.x + cta.w / 2, cta.y + (cta.h - std::max(14, sy(19))) / 2,
                          en ? "Refresh Library" : "Actualizar biblioteca",
                          std::max(14, sy(19)), theme::kTextOnLime, TextAlign::Center);
        }
    } else {
        const int secTitlePx = std::max(18, sy(26));
        const int secCountPx = std::max(12, sy(16));
        const char* libHdr = en ? "Your Library" : "Tu Biblioteca";
        const int hw = font.DrawText(canvas, marginX, curY, libHdr, secTitlePx, theme::kTextPrimary);
        char cntBuf[72];
        std::snprintf(cntBuf, sizeof(cntBuf), "%d / %zu %s",
                      std::clamp(st.gridSelected, 0, static_cast<int>(allGames.size()) - 1) + 1,
                      allGames.size(), en ? "games" : "juegos");
        font.DrawText(canvas, marginX + hw + sx(16), curY + sy(7), cntBuf, secCountPx, theme::kTextSecondary);

        const int fIdx = std::clamp(st.gridSelected, 0, static_cast<int>(allGames.size()) - 1);
        const auto& selItem = allGames[static_cast<size_t>(fIdx)];
        if (st.focusZone == LibraryFocusZone::LibraryGrid && !selItem.title.empty()) {
            font.DrawTextEllipsis(canvas, W - marginX, curY + sy(7), contentW / 2,
                                  selItem.title.c_str(), secCountPx, theme::kLime, TextAlign::Right);
        }
        curY += sy(42);

        const int gapX = sx(18);
        const int gapY = sy(20);
        const int cardW = (contentW - gapX * (kLibraryVisibleCards - 1)) / kLibraryVisibleCards;
        const int availH = std::max(sy(220), layout.footerRect.y - curY - sy(16));
        const int visRows = kLibraryGridVisibleRows;
        const int gridCardH = std::min(sy(374), (availH - gapY * (visRows - 1)) / visRows);

        const int totalRows = (static_cast<int>(allGames.size()) + kLibraryGridCols - 1) / kLibraryGridCols;
        const int startRow = st.gridScrollRow;

        for (int rIdx = 0; rIdx < visRows; ++rIdx) {
            const int row = startRow + rIdx;
            if (row >= totalRows) break;
            const int rowY = curY + rIdx * (gridCardH + gapY);
            for (int col = 0; col < kLibraryGridCols; ++col) {
                const int idx = row * kLibraryGridCols + col;
                if (idx >= static_cast<int>(allGames.size())) break;
                const auto& g = allGames[static_cast<size_t>(idx)];
                const Rect cr{marginX + col * (cardW + gapX), rowY, cardW, gridCardH};
                const bool focused = (st.focusZone == LibraryFocusZone::LibraryGrid &&
                                      !st.profileMenuOpen && idx == st.gridSelected);
                std::shared_ptr<const RgbaImage> img;
                if (imageCache && !g.imageUrl.empty()) {
                    img = imageCache->RequestCover(g.imageUrl, focused || rIdx == 0);
                }
                DrawLibraryCard(canvas, font, cr, g, focused, img, W, H);
                layout.gridCardRects.push_back(cr);
                layout.gridCardIndices.push_back(idx);
            }
        }

        if (imageCache) {
            const int preStart = (startRow + visRows) * kLibraryGridCols;
            const int preEnd = std::min(static_cast<int>(allGames.size()), preStart + kLibraryGridCols);
            for (int i = preStart; i < preEnd; ++i) {
                const auto& g = allGames[static_cast<size_t>(i)];
                if (!g.imageUrl.empty()) (void)imageCache->RequestCover(g.imageUrl, false);
            }
        }

        if (totalRows > visRows) {
            const int sbX = W - marginX + sx(16);
            const int sbW = std::max(4, sx(5));
            const int sbH = visRows * gridCardH + (visRows - 1) * gapY;
            canvas.FillRoundedRect(Rect{sbX, curY, sbW, sbH}, sbW / 2, Rgba{24, 30, 38, 200});
            const int thumbH = std::max(sy(40), (sbH * visRows) / totalRows);
            const int maxScroll = std::max(1, totalRows - visRows);
            const int thumbY = curY + ((sbH - thumbH) * startRow) / maxScroll;
            canvas.FillRoundedRect(Rect{sbX, thumbY, sbW, thumbH}, sbW / 2, theme::kLime);
        }
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, "Detalles"},
        {PadGlyph::Triangle, st.hasRecoverableSession ? "Reanudar" : "Buscar"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, "Details"},
        {PadGlyph::Triangle, st.hasRecoverableSession ? "Resume" : "Search"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — BIBLIOTECA v" + (st.appVersion.empty() ? std::string("1.29") : st.appVersion);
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
        const ProfileMenuLayout pml = DrawProfileDropdown(canvas, font, layout.topBar, pm);
        layout.profilePanelRect = pml.panelRect;
        layout.profileItemRects = pml.itemRects;
        layout.profileItemActions = pml.itemActions;
    }

    return layout;
}

LibraryCommand LibraryHandleClick(LibraryViewState& st,
                                  const LibraryLayout& layout,
                                  const std::vector<LibraryGameItem>& recentGames,
                                  const std::vector<LibraryGameItem>& allGames,
                                  int x, int y) {
    LibraryCommand cmd{};
    if (st.profileMenuOpen) {
        ProfileMenuLayout pml{};
        pml.panelRect = layout.profilePanelRect;
        pml.itemRects = layout.profileItemRects;
        pml.itemActions = layout.profileItemActions;
        const int hit = HitTestProfileDropdown(pml, x, y);
        if (hit >= 0) {
            st.profileSelection = hit;
            return LibraryActivate(st, recentGames, allGames);
        }
        st.profileMenuOpen = false;
        st.focusZone = LibraryFocusZone::LibraryGrid;
        return cmd;
    }

    const int tbHit = HitTestTopBar(layout.topBar, x, y);
    if (tbHit >= 0) {
        st.focusZone = LibraryFocusZone::TopBar;
        st.topBarSelection = tbHit;
        return LibraryActivate(st, recentGames, allGames);
    }

    if (!layout.resumePillRect.empty() && layout.resumePillRect.contains(x, y)) {
        cmd.kind = LibraryCommandKind::ResumeActiveSession;
        return cmd;
    }

    for (size_t i = 0; i < layout.gridCardRects.size(); ++i) {
        if (layout.gridCardRects[i].contains(x, y)) {
            st.focusZone = LibraryFocusZone::LibraryGrid;
            st.gridSelected = layout.gridCardIndices[i];
            return LibraryActivate(st, recentGames, allGames);
        }
    }
    if (!layout.emptyCtaRect.empty() && layout.emptyCtaRect.contains(x, y)) {
        cmd.kind = st.signedIn ? LibraryCommandKind::RefreshLibrary : LibraryCommandKind::OpenLogin;
        return cmd;
    }
    return cmd;
}

}  // namespace p4n::ui
