/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista dedicada de Busqueda rapida (Fase 3, v1.20)
 *
 * Integrada con el teclado nativo de PS4 (sceImeDialog) y teclado USB,
 * chips de filtro rapido y cuadricula de resultados con portadas reales.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_image_cache.hpp"
#include "ui_library_view.hpp"
#include "ui_pad_icons.hpp"
#include "ui_store_view.hpp"
#include "ui_topbar.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class SearchFilter : int {
    All        = 0,
    Linked     = 1,
    Steam      = 2,
    Epic       = 3,
    Ubisoft    = 4,
    FreeToPlay = 5,
    Action     = 6,
    Rpg        = 7,
    Shooter    = 8,
    Count      = 9,
};

enum class SearchFocusZone : int {
    TopBar       = 0,
    SearchBar    = 1,
    QuickFilters = 2,
    ResultsGrid  = 3,
    ProfileMenu  = 4,
};

struct SearchViewState {
    int language = 0;
    bool signedIn = false;
    bool catalogLoading = false;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;
    bool hasRecoverableSession = false;
    std::string appVersion;

    std::string query;
    bool keyboardActive = false;

    SearchFocusZone focusZone = SearchFocusZone::SearchBar;
    int topBarSelection = 1;  // UiTab::Store (Buscar fusionado)
    SearchFilter activeFilter = SearchFilter::All;
    int filterCursor = 0;

    int selectedIndex = 0;
    int scrollRow = 0;

    bool profileMenuOpen = false;
    int profileSelection = 0;
};

struct SearchLayout {
    TopBarLayout topBar{};
    Rect searchBarRect{};
    Rect clearBtnRect{};
    std::array<Rect, static_cast<size_t>(SearchFilter::Count)> filterRects{};
    Rect gridRect{};
    std::vector<Rect> visibleCardRects;
    std::vector<int> visibleCardIndices;
    Rect detailStripRect{};
    Rect profilePanelRect{};
    std::vector<Rect> profileItemRects;
    std::vector<ProfileAction> profileItemActions;
    Rect footerRect{};
};

enum class SearchCommandKind : int {
    None = 0,
    OpenTab,
    OpenKeyboard,
    ClearQuery,
    FilterChanged,
    LaunchGame,
    OpenStoreQr,
    ProfileMenuAction,
};

struct SearchCommand {
    SearchCommandKind kind = SearchCommandKind::None;
    UiTab tab = UiTab::Search;
    int catalogIndex = -1;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

inline constexpr int kSearchGridCols = 7;
inline constexpr int kSearchGridVisibleRows = 2;

const char* SearchFilterLabel(SearchFilter f, int language);
bool SearchItemMatchesFilter(const StoreGameItem& item, SearchFilter filter);

void ClampSearchState(SearchViewState& st, int resultCount);
SearchCommand SearchMoveHorizontal(SearchViewState& st, int resultCount, int dir);
SearchCommand SearchMoveVertical(SearchViewState& st, int resultCount, int dir);
SearchCommand SearchActivate(SearchViewState& st, const std::vector<StoreGameItem>& results);
bool SearchCancel(SearchViewState& st);
SearchCommand SearchCycleFilter(SearchViewState& st, int resultCount, int dir);
void SearchToggleProfileMenu(SearchViewState& st);

SearchLayout DrawSearchView(Canvas& canvas,
                            const FontRenderer& font,
                            const SearchViewState& st,
                            const std::vector<StoreGameItem>& results,
                            UiImageCache* imageCache,
                            const RgbaImage* brandLogo,
                            uint32_t nowMs);

SearchCommand SearchHandleClick(SearchViewState& st,
                                const SearchLayout& layout,
                                const std::vector<StoreGameItem>& results,
                                int x, int y);

}  // namespace p4n::ui
