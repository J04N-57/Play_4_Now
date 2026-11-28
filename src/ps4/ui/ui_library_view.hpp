/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista principal de Biblioteca + Banner dinamico + Perfil (Fase 2, v1.19)
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_image_cache.hpp"
#include "ui_pad_icons.hpp"
#include "ui_profile_menu.hpp"
#include "ui_topbar.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class LibraryFilter : int {
    All = 0,
    Recent = 1,
    Favorites = 2,
    Steam = 3,
    Epic = 4,
    Ubisoft = 5,
    Other = 6,
    Count = 7,
};

enum class LibraryFocusZone : int {
    TopBar = 0,
    Filters = 1,
    Cards = 2,
    ProfileMenu = 3,
};

struct LibraryGameItem {
    int catalogIndex = -1;
    std::string title;
    std::string description;
    std::string store;
    std::string imageUrl;
    std::string heroImageUrl;
    std::string lastPlayed;
    bool favorite = false;
    uint8_t supportedControls = 0;  // Bitmask real GFN: kUiControlGamepad | kUiControlKeyboardMouse
};

struct LibraryViewState {
    int language = 0;
    bool signedIn = false;
    bool catalogLoading = false;
    bool catalogError = false;
    std::string catalogErrorMsg;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;

    bool hasRecoverableSession = false;
    std::string recoverableTitle;
    std::string appVersion;

    LibraryFocusZone focusZone = LibraryFocusZone::Cards;
    int topBarSelection = 0;
    LibraryFilter activeFilter = LibraryFilter::All;
    int filterCursor = 0;

    int selectedCard = 0;
    int scrollOffset = 0;

    bool profileMenuOpen = false;
    int profileSelection = 0;
};

struct LibraryLayout {
    TopBarLayout topBar{};
    Rect heroRect{};
    Rect playButtonRect{};
    Rect resumePillRect{};
    std::array<Rect, static_cast<size_t>(LibraryFilter::Count)> filterRects{};
    Rect cardsRowRect{};
    std::vector<Rect> visibleCardRects;
    std::vector<int> visibleCardIndices;
    Rect profilePanelRect{};
    std::vector<Rect> profileItemRects;
    std::vector<ProfileAction> profileItemActions;
    Rect footerRect{};
};

enum class LibraryCommandKind : int {
    None = 0,
    OpenTab,
    LaunchGame,
    ResumeActiveSession,
    OpenLogin,
    RefreshLibrary,
    ToggleFavorite,
    OpenSearch,
    ProfileMenuAction,
    FilterChanged,
};

struct LibraryCommand {
    LibraryCommandKind kind = LibraryCommandKind::None;
    UiTab tab = UiTab::Library;
    int catalogIndex = -1;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

inline constexpr int kLibraryVisibleCards = 7;

void ClampLibraryState(LibraryViewState& st, int gameCount);
const char* LibraryFilterLabel(LibraryFilter filter, int language);

LibraryCommand LibraryMoveHorizontal(LibraryViewState& st, int gameCount, int dir);
LibraryCommand LibraryMoveVertical(LibraryViewState& st, int gameCount, int dir);
LibraryCommand LibraryActivate(LibraryViewState& st, const std::vector<LibraryGameItem>& games);
bool LibraryCancel(LibraryViewState& st);
LibraryCommand LibraryCycleFilter(LibraryViewState& st, int gameCount, int dir);
void LibraryToggleProfileMenu(LibraryViewState& st);

LibraryLayout DrawLibraryView(Canvas& canvas,
                              const FontRenderer& font,
                              const LibraryViewState& st,
                              const std::vector<LibraryGameItem>& games,
                              UiImageCache* imageCache,
                              const RgbaImage* brandLogo,
                              uint32_t nowMs);

LibraryCommand LibraryHandleClick(LibraryViewState& st,
                                  const LibraryLayout& layout,
                                  const std::vector<LibraryGameItem>& games,
                                  int x, int y);

}  // namespace p4n::ui
