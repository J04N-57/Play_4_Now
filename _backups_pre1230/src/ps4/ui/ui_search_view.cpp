/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_search_view.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string ToUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

std::string ShortStore(const std::string& raw) {
    if (raw.empty()) return "GFN";
    const std::string up = ToUpperAscii(raw);
    if (up.find("STEAM") != std::string::npos) return "STEAM";
    if (up.find("EPIC") != std::string::npos) return "EPIC GAMES";
    if (up.find("UBI") != std::string::npos || up.find("UPLAY") != std::string::npos) return "UBISOFT";
    if (up.find("XBOX") != std::string::npos || up.find("MICROSOFT") != std::string::npos) return "XBOX";
    if (up.find("EA") == 0 || up.find("ORIGIN") != std::string::npos) return "EA APP";
    if (up.find("GOG") != std::string::npos) return "GOG";
    return up.size() > 12 ? up.substr(0, 12) : up;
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

inline uint32_t GenreMaskBit(StoreGenre g) {
    return 1u << static_cast<unsigned>(g);
}

}  // namespace

const char* SearchFilterLabel(SearchFilter f, int language) {
    static const char* const kEs[9] = {
        "Todos", "Tu Biblioteca", "Steam", "Epic", "Ubisoft", "Gratuitos", "Acción", "RPG", "Shooter"
    };
    static const char* const kEn[9] = {
        "All", "Your Library", "Steam", "Epic", "Ubisoft", "Free-to-Play", "Action", "RPG", "Shooter"
    };
    const int idx = std::clamp(static_cast<int>(f), 0, static_cast<int>(SearchFilter::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

bool SearchItemMatchesFilter(const StoreGameItem& item, SearchFilter filter) {
    const std::string st = ToUpperAscii(item.store);
    switch (filter) {
    case SearchFilter::All:        return true;
    case SearchFilter::Linked:     return item.linked;
    case SearchFilter::Steam:      return st.find("STEAM") != std::string::npos;
    case SearchFilter::Epic:       return st.find("EPIC") != std::string::npos;
    case SearchFilter::Ubisoft:    return st.find("UBI") != std::string::npos || st.find("UPLAY") != std::string::npos;
    case SearchFilter::FreeToPlay: return item.isFreeToPlay;
    case SearchFilter::Action:     return (item.genreMask & GenreMaskBit(StoreGenre::Action)) != 0;
    case SearchFilter::Rpg:        return (item.genreMask & GenreMaskBit(StoreGenre::Rpg)) != 0;
    case SearchFilter::Shooter:    return (item.genreMask & GenreMaskBit(StoreGenre::Shooter)) != 0;
    default: return true;
    }
}

void ClampSearchState(SearchViewState& st, int resultCount) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 4);
    st.filterCursor = std::clamp(st.filterCursor, 0, static_cast<int>(SearchFilter::Count) - 1);
    const auto actions = BuildProfileMenuActions(st.signedIn);
    st.profileSelection = actions.empty() ? 0 : std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);

    if (resultCount <= 0) {
        st.selectedIndex = 0;
        st.scrollRow = 0;
        return;
    }
    st.selectedIndex = std::clamp(st.selectedIndex, 0, resultCount - 1);
    const int totalRows = (resultCount + kSearchGridCols - 1) / kSearchGridCols;
    const int maxScroll = std::max(0, totalRows - kSearchGridVisibleRows);
    const int selRow = st.selectedIndex / kSearchGridCols;
    st.scrollRow = std::clamp(st.scrollRow, 0, maxScroll);
    if (selRow < st.scrollRow) st.scrollRow = selRow;
    else if (selRow >= st.scrollRow + kSearchGridVisibleRows) st.scrollRow = selRow - kSearchGridVisibleRows + 1;
}

void SearchToggleProfileMenu(SearchViewState& st) {
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = SearchFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = SearchFocusZone::ResultsGrid;
    }
}

SearchCommand SearchMoveHorizontal(SearchViewState& st, int resultCount, int dir) {
    SearchCommand cmd{};
    if (dir == 0 || st.profileMenuOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.focusZone == SearchFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 5) % 5;
        return cmd;
    }
    if (st.focusZone == SearchFocusZone::QuickFilters) {
        constexpr int kFilters = static_cast<int>(SearchFilter::Count);
        st.filterCursor = (st.filterCursor + step + kFilters) % kFilters;
        st.activeFilter = static_cast<SearchFilter>(st.filterCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        cmd.kind = SearchCommandKind::FilterChanged;
        return cmd;
    }
    if (st.focusZone == SearchFocusZone::ResultsGrid && resultCount > 0) {
        const int row = st.selectedIndex / kSearchGridCols;
        const int rowStart = row * kSearchGridCols;
        const int rowEnd = std::min(resultCount, rowStart + kSearchGridCols);
        const int rowLen = std::max(1, rowEnd - rowStart);
        const int col = st.selectedIndex - rowStart;
        st.selectedIndex = rowStart + ((col + step + rowLen) % rowLen);
        ClampSearchState(st, resultCount);
    }
    return cmd;
}

SearchCommand SearchMoveVertical(SearchViewState& st, int resultCount, int dir) {
    SearchCommand cmd{};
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
        if (st.focusZone == SearchFocusZone::ResultsGrid) {
            const int row = st.selectedIndex / kSearchGridCols;
            if (row > 0) {
                st.selectedIndex = std::max(0, st.selectedIndex - kSearchGridCols);
                ClampSearchState(st, resultCount);
            } else {
                st.focusZone = SearchFocusZone::QuickFilters;
                st.filterCursor = static_cast<int>(st.activeFilter);
            }
        } else if (st.focusZone == SearchFocusZone::QuickFilters) {
            st.focusZone = SearchFocusZone::SearchBar;
        } else if (st.focusZone == SearchFocusZone::SearchBar) {
            st.focusZone = SearchFocusZone::TopBar;
            st.topBarSelection = static_cast<int>(UiTab::Search);
        }
    } else {
        if (st.focusZone == SearchFocusZone::TopBar) {
            st.focusZone = SearchFocusZone::SearchBar;
        } else if (st.focusZone == SearchFocusZone::SearchBar) {
            st.focusZone = SearchFocusZone::QuickFilters;
            st.filterCursor = static_cast<int>(st.activeFilter);
        } else if (st.focusZone == SearchFocusZone::QuickFilters) {
            if (resultCount > 0) {
                st.focusZone = SearchFocusZone::ResultsGrid;
                ClampSearchState(st, resultCount);
            }
        } else if (st.focusZone == SearchFocusZone::ResultsGrid && resultCount > 0) {
            const int next = st.selectedIndex + kSearchGridCols;
            if (next < resultCount) {
                st.selectedIndex = next;
                ClampSearchState(st, resultCount);
            } else {
                const int lastRowStart = ((resultCount - 1) / kSearchGridCols) * kSearchGridCols;
                if (st.selectedIndex < lastRowStart) {
                    st.selectedIndex = resultCount - 1;
                    ClampSearchState(st, resultCount);
                }
            }
        }
    }
    return cmd;
}

SearchCommand SearchActivate(SearchViewState& st, const std::vector<StoreGameItem>& results) {
    SearchCommand cmd{};

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = SearchFocusZone::ResultsGrid;
            cmd.kind = SearchCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }

    if (st.focusZone == SearchFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            SearchToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = SearchCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3));
        if (cmd.tab == UiTab::Search) {
            st.focusZone = SearchFocusZone::SearchBar;
            cmd.kind = SearchCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == SearchFocusZone::SearchBar) {
        cmd.kind = SearchCommandKind::OpenKeyboard;
        return cmd;
    }

    if (st.focusZone == SearchFocusZone::QuickFilters) {
        st.activeFilter = static_cast<SearchFilter>(st.filterCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        st.focusZone = results.empty() ? SearchFocusZone::SearchBar : SearchFocusZone::ResultsGrid;
        cmd.kind = SearchCommandKind::FilterChanged;
        return cmd;
    }

    if (!results.empty()) {
        const int idx = std::clamp(st.selectedIndex, 0, static_cast<int>(results.size()) - 1);
        const auto& item = results[static_cast<size_t>(idx)];
        if (item.linked && st.signedIn && item.hasLaunchId) {
            cmd.kind = SearchCommandKind::LaunchGame;
            cmd.catalogIndex = item.catalogIndex;
        } else {
            cmd.kind = SearchCommandKind::OpenStoreQr;
            cmd.catalogIndex = item.catalogIndex;
        }
    }
    return cmd;
}

bool SearchCancel(SearchViewState& st) {
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = SearchFocusZone::ResultsGrid;
        return true;
    }
    if (st.focusZone == SearchFocusZone::ResultsGrid || st.focusZone == SearchFocusZone::QuickFilters) {
        st.focusZone = SearchFocusZone::SearchBar;
        return true;
    }
    return false;
}

SearchCommand SearchCycleFilter(SearchViewState& st, int resultCount, int dir) {
    SearchCommand cmd{};
    constexpr int kFilters = static_cast<int>(SearchFilter::Count);
    const int step = (dir >= 0) ? 1 : -1;
    const int next = (static_cast<int>(st.activeFilter) + step + kFilters) % kFilters;
    st.activeFilter = static_cast<SearchFilter>(next);
    st.filterCursor = next;
    st.selectedIndex = 0;
    st.scrollRow = 0;
    ClampSearchState(st, resultCount);
    cmd.kind = SearchCommandKind::FilterChanged;
    return cmd;
}

SearchLayout DrawSearchView(Canvas& canvas,
                            const FontRenderer& font,
                            const SearchViewState& st,
                            const std::vector<StoreGameItem>& results,
                            UiImageCache* imageCache,
                            const RgbaImage* brandLogo,
                            uint32_t nowMs) {
    SearchLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    TopBarState tb{};
    tb.activeTab = (st.focusZone == SearchFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 4))
                       : UiTab::Search;
    tb.topBarFocused = (st.focusZone == SearchFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;

    const int barY = layout.topBar.barRect.bottom() + sy(22);
    const int barH = sy(64);
    const int barRad = barH / 2;
    const int clearW = sx(178);
    layout.searchBarRect = Rect{marginX, barY, contentW - clearW - sx(16), barH};
    layout.clearBtnRect = Rect{layout.searchBarRect.right() + sx(16), barY, clearW, barH};

    const bool barFocused = (st.focusZone == SearchFocusZone::SearchBar && !st.profileMenuOpen);
    if (barFocused) {
        canvas.DrawRoundedGlow(layout.searchBarRect, barRad, std::max(4, sx(8)), theme::kLimeGlow);
    }
    canvas.FillRoundedRect(layout.searchBarRect, barRad, theme::kSurfaceElevated);
    canvas.DrawRoundedRectOutline(layout.searchBarRect, barRad, barFocused ? 2 : 1,
                                  barFocused ? theme::kLime : theme::kBorderStrong);

    const int iconS = std::max(20, sy(26));
    DrawNavIcon(canvas, Rect{layout.searchBarRect.x + sx(22), barY + (barH - iconS) / 2, iconS, iconS},
                NavIcon::Search, barFocused ? theme::kLime : theme::kTextSecondary);

    const int queryPx = std::max(16, sy(24));
    const int queryX = layout.searchBarRect.x + sx(62);
    const int queryMaxW = layout.searchBarRect.w - sx(230);
    if (st.query.empty()) {
        const char* ph = en ? "Press X to search games with PS4 keyboard..."
                            : "Pulsa X para buscar juegos con el teclado de PS4...";
        font.DrawTextEllipsis(canvas, queryX, barY + (barH - queryPx) / 2, queryMaxW, ph, queryPx, theme::kTextMuted);
    } else {
        std::string shown = st.query;
        if (st.keyboardActive && ((nowMs / 450u) % 2u == 0u)) shown.push_back('|');
        font.DrawTextEllipsis(canvas, queryX, barY + (barH - queryPx) / 2, queryMaxW, shown.c_str(), queryPx, theme::kTextPrimary);
    }

    char resBuf[48];
    std::snprintf(resBuf, sizeof(resBuf), en ? "%zu results" : "%zu resultados", results.size());
    const int resPx = std::max(12, sy(16));
    font.DrawText(canvas, layout.searchBarRect.right() - sx(24), barY + (barH - resPx) / 2,
                  resBuf, resPx, theme::kLime, TextAlign::Right);

    canvas.FillRoundedRect(layout.clearBtnRect, barRad, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.clearBtnRect, barRad, 1,
                                  st.query.empty() ? theme::kBorderSubtle : theme::kBorderStrong);
    const int clrPx = std::max(13, sy(17));
    font.DrawText(canvas, layout.clearBtnRect.x + layout.clearBtnRect.w / 2,
                  layout.clearBtnRect.y + (barH - clrPx) / 2,
                  en ? "[□] Clear" : "[□] Limpiar", clrPx,
                  st.query.empty() ? theme::kTextMuted : theme::kTextPrimary, TextAlign::Center);

    const int filtY = barY + barH + sy(16);
    const int filtH = sy(36);
    const int filtPx = std::max(12, sy(16));
    int fx = marginX;
    for (int i = 0; i < static_cast<int>(SearchFilter::Count); ++i) {
        const auto f = static_cast<SearchFilter>(i);
        const char* lbl = SearchFilterLabel(f, st.language);
        const int pw = font.MeasureText(lbl, filtPx).width + sx(24);
        const Rect pr{fx, filtY, pw, filtH};
        layout.filterRects[static_cast<size_t>(i)] = pr;

        const bool isAct = (st.activeFilter == f);
        const bool isFoc = (st.focusZone == SearchFocusZone::QuickFilters && st.filterCursor == i && !st.profileMenuOpen);
        if (isFoc) {
            canvas.DrawRoundedGlow(pr, filtH / 2, std::max(3, sx(6)), theme::kLimeGlow);
            canvas.FillRoundedRect(pr, filtH / 2, theme::kLime);
            canvas.DrawRoundedRectOutline(pr, filtH / 2, 2, theme::kLimeBright);
        } else if (isAct) {
            canvas.FillRoundedRect(pr, filtH / 2, theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(pr, filtH / 2, 1, theme::kLime);
        } else {
            canvas.FillRoundedRect(pr, filtH / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(pr, filtH / 2, 1, theme::kBorderSubtle);
        }
        font.DrawText(canvas, pr.x + pr.w / 2, pr.y + (filtH - filtPx) / 2,
                      lbl, filtPx, isFoc ? theme::kTextOnLime : (isAct ? theme::kLime : theme::kTextSecondary),
                      TextAlign::Center);
        fx += pw + sx(10);
    }

    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};
    const int stripH = sy(66);
    layout.detailStripRect = Rect{marginX, layout.footerRect.y - stripH - sy(12), contentW, stripH};

    const int gridTop = filtY + filtH + sy(18);
    const int gridAvailH = std::max(120, layout.detailStripRect.y - gridTop - sy(14));
    layout.gridRect = Rect{marginX, gridTop, contentW, gridAvailH};

    const int gapX = sx(20);
    const int gapY = sy(16);
    const int cardW = (contentW - gapX * (kSearchGridCols - 1)) / kSearchGridCols;
    const int titleSpace = sy(26);
    const int rowH = (gridAvailH - gapY) / kSearchGridVisibleRows;
    const int cardH = std::max(sy(120), rowH - titleSpace);
    const int cardRad = std::max(8, sy(12));

    const StoreGameItem* focusedItem = nullptr;
    if (!results.empty()) {
        const int totalCount = static_cast<int>(results.size());
        const int clampedSel = std::clamp(st.selectedIndex, 0, totalCount - 1);
        focusedItem = &results[static_cast<size_t>(clampedSel)];

        const int startIdx = std::clamp(st.scrollRow * kSearchGridCols, 0, std::max(0, totalCount - 1));
        const int visible = std::min(kSearchGridCols * kSearchGridVisibleRows, totalCount - startIdx);

        if (imageCache) {
            const int preEnd = std::min(totalCount, startIdx + visible + kSearchGridCols);
            for (int idx = startIdx; idx < preEnd; ++idx) {
                if (!results[static_cast<size_t>(idx)].imageUrl.empty()) {
                    (void)imageCache->RequestCover(results[static_cast<size_t>(idx)].imageUrl, idx < startIdx + visible);
                }
            }
        }

        layout.visibleCardRects.resize(static_cast<size_t>(visible));
        layout.visibleCardIndices.resize(static_cast<size_t>(visible));
        int focusedSlot = -1;

        auto drawCard = [&](int slot, bool isFocused) {
            const int idx = startIdx + slot;
            const auto& item = results[static_cast<size_t>(idx)];
            const int rIdx = slot / kSearchGridCols;
            const int cIdx = slot % kSearchGridCols;
            const int baseX = marginX + cIdx * (cardW + gapX);
            const int baseY = gridTop + rIdx * (rowH + gapY);
            const int exX = isFocused ? sx(6) : 0;
            const int exY = isFocused ? sy(6) : 0;
            const Rect r{baseX - exX, baseY - exY, cardW + exX * 2, cardH + exY * 2};
            layout.visibleCardRects[static_cast<size_t>(slot)] = r;
            layout.visibleCardIndices[static_cast<size_t>(slot)] = idx;

            if (isFocused) {
                canvas.DrawRoundedGlow(r, cardRad, std::max(4, sx(9)), theme::kLimeGlow);
            }

            std::shared_ptr<const RgbaImage> cover;
            if (imageCache && !item.imageUrl.empty()) {
                cover = imageCache->RequestCover(item.imageUrl, true);
            }
            if (cover && cover->valid()) {
                canvas.BlitImageCover(*cover, r, cardRad, 255);
                const int scrimH = r.h / 3;
                canvas.FillRoundedGradientV(Rect{r.x, r.bottom() - scrimH, r.w, scrimH},
                                            cardRad, Rgba{10, 14, 18, 0}, Rgba{10, 14, 18, 175});
            } else {
                canvas.FillRoundedGradientV(r, cardRad, theme::kSurfaceElevated, theme::kCardPlaceholder);
                const std::string init = MakeInitials(item.title);
                const int initPx = std::max(20, sy(38));
                font.DrawText(canvas, r.x + r.w / 2, r.y + r.h / 2 - initPx / 2,
                              init.c_str(), initPx, isFocused ? theme::kLime : theme::kBorderStrong, TextAlign::Center);
            }

            const std::string stShort = ShortStore(item.store);
            const int tagPx = std::max(9, sy(12));
            const int tagW = std::min(r.w - sx(16), font.MeasureText(stShort.c_str(), tagPx).width + sx(12));
            const int tagH = sy(20);
            const Rect tagR{r.x + sx(8), r.bottom() - tagH - sy(8), tagW, tagH};
            canvas.FillRoundedRect(tagR, 5, Rgba{11, 14, 18, 215});
            font.DrawTextEllipsis(canvas, tagR.x + sx(6), tagR.y + (tagH - tagPx) / 2,
                                  tagR.w - sx(12), stShort.c_str(), tagPx, theme::kTextSecondary);

            if (item.linked) {
                const char* own = en ? "LIBRARY" : "BIBLIOTECA";
                const int ow = font.MeasureText(own, tagPx).width + sx(12);
                const Rect oR{r.x + sx(8), r.y + sy(8), ow, tagH};
                canvas.FillRoundedRect(oR, 5, Rgba{22, 42, 12, 230});
                canvas.DrawRoundedRectOutline(oR, 5, 1, theme::kLime);
                font.DrawText(canvas, oR.x + oR.w / 2, oR.y + (tagH - tagPx) / 2, own, tagPx, theme::kLime, TextAlign::Center);
            }

            if (item.favorite) {
                const int favS = std::max(20, sy(24));
                const Rect favR{r.right() - favS - sx(8), r.y + sy(8), favS, favS};
                canvas.FillCircle(static_cast<float>(favR.x) + favS * 0.5f,
                                  static_cast<float>(favR.y) + favS * 0.5f,
                                  favS * 0.5f, Rgba{11, 14, 18, 215});
                DrawNavIcon(canvas, Rect{favR.x + 4, favR.y + 4, favS - 8, favS - 8}, NavIcon::Heart, theme::kLime);
            }

            canvas.DrawRoundedRectOutline(r, cardRad, isFocused ? std::max(2, sx(3)) : 1,
                                          isFocused ? theme::kLime : theme::kBorderSubtle);

            const int namePx = std::max(12, sy(16));
            font.DrawTextEllipsis(canvas, baseX + sx(2), baseY + cardH + sy(6), cardW - sx(4),
                                  item.title.c_str(), namePx,
                                  isFocused ? theme::kTextPrimary : theme::kTextSecondary);
        };

        for (int slot = 0; slot < visible; ++slot) {
            const int idx = startIdx + slot;
            const bool isFocused = (st.focusZone == SearchFocusZone::ResultsGrid && !st.profileMenuOpen &&
                                    idx == st.selectedIndex);
            if (isFocused) {
                focusedSlot = slot;
                continue;
            }
            drawCard(slot, false);
        }
        if (focusedSlot >= 0) drawCard(focusedSlot, true);

        const int totalRows = (totalCount + kSearchGridCols - 1) / kSearchGridCols;
        if (totalRows > kSearchGridVisibleRows) {
            const int sbX = W - marginX + sx(16);
            const int sbW = std::max(4, sx(5));
            const int sbH = gridAvailH - sy(10);
            canvas.FillRoundedRect(Rect{sbX, gridTop, sbW, sbH}, sbW / 2, theme::kSurfaceElevated);
            const int thumbH = std::max(sy(36), (sbH * kSearchGridVisibleRows) / totalRows);
            const int maxScroll = std::max(1, totalRows - kSearchGridVisibleRows);
            const int thumbY = gridTop + ((sbH - thumbH) * st.scrollRow) / maxScroll;
            canvas.FillRoundedRect(Rect{sbX, thumbY, sbW, thumbH}, sbW / 2, theme::kLime);
        }
    } else {
        const Rect emptyBox{marginX, gridTop, contentW, std::min(sy(260), gridAvailH)};
        canvas.FillRoundedRect(emptyBox, sy(16), theme::kSurface);
        canvas.DrawRoundedRectOutline(emptyBox, sy(16), 1, theme::kBorderSubtle);
        const char* msg = st.catalogLoading
                              ? (en ? "Loading full catalog for search..." : "Cargando catálogo completo para búsqueda...")
                              : (en ? "No matching games. Press X to edit search or □ to clear."
                                    : "Sin coincidencias. Pulsa X para editar la búsqueda o □ para limpiar.");
        const int msgPx = std::max(15, sy(21));
        font.DrawText(canvas, emptyBox.x + emptyBox.w / 2, emptyBox.y + emptyBox.h / 2 - msgPx / 2,
                      msg, msgPx, theme::kTextSecondary, TextAlign::Center);
    }

    canvas.FillRoundedRect(layout.detailStripRect, sy(12), theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.detailStripRect, sy(12), 1, theme::kBorderSubtle);
    if (focusedItem) {
        const int dTitlePx = std::max(14, sy(20));
        const int dSubPx = std::max(12, sy(15));
        font.DrawTextEllipsis(canvas, layout.detailStripRect.x + sx(20), layout.detailStripRect.y + sy(10),
                              (layout.detailStripRect.w * 52) / 100, focusedItem->title.c_str(),
                              dTitlePx, theme::kTextPrimary);
        const std::string meta = ShortStore(focusedItem->store) + "  •  " +
                                 (focusedItem->linked ? (en ? "In Your Library — Press X to Play" : "En tu Biblioteca — Pulsa X para jugar")
                                                      : (en ? "Store Catalog — Press X for Purchase QR" : "Catálogo Tienda — Pulsa X para ver QR de compra"));
        font.DrawTextEllipsis(canvas, layout.detailStripRect.x + sx(20), layout.detailStripRect.y + sy(38),
                              layout.detailStripRect.w - sx(40), meta.c_str(),
                              dSubPx, focusedItem->linked ? theme::kLime : theme::kTextSecondary);
    } else {
        font.DrawText(canvas, layout.detailStripRect.x + sx(20), layout.detailStripRect.y + (stripH - std::max(13, sy(17))) / 2,
                      en ? "Type with USB keyboard or press X on the search bar for PS4 on-screen keyboard."
                         : "Escribe con teclado USB o pulsa X en la barra para abrir el teclado en pantalla de PS4.",
                      std::max(13, sy(17)), theme::kTextMuted);
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, (st.focusZone == SearchFocusZone::SearchBar) ? "Teclado PS4" : "Abrir / Jugar"},
        {PadGlyph::Triangle, "Teclado PS4"},
        {PadGlyph::Square, "Limpiar"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, (st.focusZone == SearchFocusZone::SearchBar) ? "PS4 Keyboard" : "Open / Play"},
        {PadGlyph::Triangle, "PS4 Keyboard"},
        {PadGlyph::Square, "Clear"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — BUSCAR v" + (st.appVersion.empty() ? std::string("1.20") : st.appVersion);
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

SearchCommand SearchHandleClick(SearchViewState& st,
                                const SearchLayout& layout,
                                const std::vector<StoreGameItem>& results,
                                int x, int y) {
    SearchCommand cmd{};

    if (st.profileMenuOpen) {
        for (size_t i = 0; i < layout.profileItemRects.size() && i < layout.profileItemActions.size(); ++i) {
            if (layout.profileItemRects[i].contains(x, y)) {
                st.profileSelection = static_cast<int>(i);
                st.profileMenuOpen = false;
                st.focusZone = SearchFocusZone::ResultsGrid;
                cmd.kind = SearchCommandKind::ProfileMenuAction;
                cmd.profileAction = layout.profileItemActions[i];
                return cmd;
            }
        }
        st.profileMenuOpen = false;
        st.focusZone = SearchFocusZone::ResultsGrid;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            SearchToggleProfileMenu(st);
            return cmd;
        }
        if (topHit != static_cast<int>(UiTab::Search)) {
            cmd.kind = SearchCommandKind::OpenTab;
            cmd.tab = static_cast<UiTab>(topHit);
        }
        return cmd;
    }

    if (layout.searchBarRect.contains(x, y)) {
        st.focusZone = SearchFocusZone::SearchBar;
        cmd.kind = SearchCommandKind::OpenKeyboard;
        return cmd;
    }

    if (layout.clearBtnRect.contains(x, y)) {
        st.query.clear();
        st.selectedIndex = 0;
        st.scrollRow = 0;
        cmd.kind = SearchCommandKind::ClearQuery;
        return cmd;
    }

    for (size_t i = 0; i < layout.filterRects.size(); ++i) {
        if (layout.filterRects[i].contains(x, y)) {
            st.activeFilter = static_cast<SearchFilter>(i);
            st.filterCursor = static_cast<int>(i);
            st.selectedIndex = 0;
            st.scrollRow = 0;
            st.focusZone = SearchFocusZone::ResultsGrid;
            cmd.kind = SearchCommandKind::FilterChanged;
            return cmd;
        }
    }

    for (size_t i = 0; i < layout.visibleCardRects.size() && i < layout.visibleCardIndices.size(); ++i) {
        if (layout.visibleCardRects[i].contains(x, y)) {
            const int idx = layout.visibleCardIndices[i];
            st.focusZone = SearchFocusZone::ResultsGrid;
            if (st.selectedIndex == idx) {
                return SearchActivate(st, results);
            }
            st.selectedIndex = idx;
            return cmd;
        }
    }

    return cmd;
}

}  // namespace p4n::ui
