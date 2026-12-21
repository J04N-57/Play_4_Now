/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista principal de Biblioteca estilo PSBox limpio (v1.25)
 *
 * Sin banner superior ni filtros invasivos:
 *   - Fila "Seguir jugando" (ordenados por ultima partida)
 *   - Cuadricula "Tu Biblioteca" (6 columnas con scroll vertical fluido)
 *   - Al pulsar X sobre cualquier caratula se abre la vista dedicada de detalle.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_image_cache.hpp"
#include "ui_pad_icons.hpp"
#include "ui_profile_menu.hpp"
#include "ui_topbar.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class LibraryFocusZone : int {
    TopBar = 0,
    RecentRow = 1,
    LibraryGrid = 2,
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
    std::string minTier;
};

// Nivel de suscripcion GFN: 0 = Gratis/desconocido, 1 = Performance/Priority/Founders, 2 = Ultimate
int MembershipTierRank(const std::string& tierLabel);
// Texto de insignia para portada ("PERFORMANCE" / "ULTIMATE") o "" si no exige plan de pago
const char* RequiredTierBadgeText(const std::string& minTierLabel);
// true si el juego exige un plan superior al actual del usuario
bool GameRequiresTierUpgrade(const std::string& minTierLabel, const std::string& userTier);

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

    LibraryFocusZone focusZone = LibraryFocusZone::LibraryGrid;
    int topBarSelection = 0;

    int recentSelected = 0;
    int recentScroll = 0;

    int gridSelected = 0;
    int gridScrollRow = 0;

    bool profileMenuOpen = false;
    int profileSelection = 0;
};

struct LibraryLayout {
    TopBarLayout topBar{};
    Rect resumePillRect{};
    std::vector<Rect> recentCardRects;
    std::vector<int> recentCardIndices;
    std::vector<Rect> gridCardRects;
    std::vector<int> gridCardIndices;
    Rect emptyCtaRect{};
    Rect profilePanelRect{};
    std::vector<Rect> profileItemRects;
    std::vector<ProfileAction> profileItemActions;
    Rect footerRect{};
};

enum class LibraryCommandKind : int {
    None = 0,
    OpenTab,
    OpenGameDetail,
    LaunchGame,
    ResumeActiveSession,
    OpenLogin,
    RefreshLibrary,
    ToggleFavorite,
    OpenSearch,
    ProfileMenuAction,
};

struct LibraryCommand {
    LibraryCommandKind kind = LibraryCommandKind::None;
    UiTab tab = UiTab::Library;
    int catalogIndex = -1;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

inline constexpr int kLibraryVisibleCards = 7;
inline constexpr int kLibraryGridCols = 7;
inline constexpr int kLibraryGridVisibleRows = 2;

void ClampLibraryState(LibraryViewState& st, int recentCount, int allCount);
int LibraryFocusedCatalogIndex(const LibraryViewState& st,
                               const std::vector<LibraryGameItem>& recentGames,
                               const std::vector<LibraryGameItem>& allGames);

LibraryCommand LibraryMoveHorizontal(LibraryViewState& st, int recentCount, int allCount, int dir);
LibraryCommand LibraryMoveVertical(LibraryViewState& st, int recentCount, int allCount, int dir);
LibraryCommand LibraryActivate(LibraryViewState& st,
                               const std::vector<LibraryGameItem>& recentGames,
                               const std::vector<LibraryGameItem>& allGames);
bool LibraryCancel(LibraryViewState& st);
void LibraryToggleProfileMenu(LibraryViewState& st);

LibraryLayout DrawLibraryView(Canvas& canvas,
                              const FontRenderer& font,
                              const LibraryViewState& st,
                              const std::vector<LibraryGameItem>& recentGames,
                              const std::vector<LibraryGameItem>& allGames,
                              UiImageCache* imageCache,
                              const RgbaImage* brandLogo,
                              uint32_t nowMs);

LibraryCommand LibraryHandleClick(LibraryViewState& st,
                                  const LibraryLayout& layout,
                                  const std::vector<LibraryGameItem>& recentGames,
                                  const std::vector<LibraryGameItem>& allGames,
                                  int x, int y);

}  // namespace p4n::ui
