/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista modular de Tienda (v1.26.12)
 *
 * Catalogo independiente de Biblioteca con:
 *   - Banner destacado rotativo estilo GeForce NOW (juegos nuevos / destacados,
 *     boton verde VER DETALLES, flecha lateral y puntos indicadores).
 *   - Categorias rapidas + busqueda instantanea en vivo (sin esperar portadas).
 *   - Logos vectoriales de tienda e iconos de mando/teclado en caratulas.
 *   - Modal QR multi-tienda sin permitir cola en juegos que no se poseen.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_image_cache.hpp"
#include "ui_library_view.hpp"
#include "ui_pad_icons.hpp"
#include "ui_topbar.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace p4n::ui {

enum class StoreCategory : int {
    All         = 0,
    GfnThursday = 1,
    TopSellers  = 2,
    MostPopular = 3,
    NewReleases = 4,
    FreeToPlay  = 5,
    Count       = 6,
};

enum class StoreGenre : int {
    All          = 0,
    Action       = 1,
    Rpg          = 2,
    Shooter      = 3,
    Adventure    = 4,
    Strategy     = 5,
    SportsRacing = 6,
    Indie        = 7,
    Count        = 8,
};

enum class StoreFocusZone : int {
    TopBar      = 0,
    Hero        = 1,
    Categories  = 2,
    Grid        = 3,
    ProfileMenu = 4,
    QrModal     = 5,
};

struct QrMatrix {
    int size = 0;
    std::vector<uint8_t> modules;  // size * size (1 = modulo oscuro, 0 = claro)

    bool valid() const {
        return size >= 21 && modules.size() == static_cast<size_t>(size) * static_cast<size_t>(size);
    }
    bool at(int x, int y) const {
        if (x < 0 || y < 0 || x >= size || y >= size) return false;
        return modules[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] != 0;
    }
};

using QrEncoderFn = std::function<bool(const std::string& text, QrMatrix& out)>;

struct StoreGameItem {
    int catalogIndex = -1;
    std::string title;
    std::string description;
    std::string store;
    std::vector<std::string> availableStores;
    std::string publisher;
    std::string imageUrl;
    std::string heroImageUrl;
    std::string storeUrl;
    std::string genresText;
    bool linked = false;
    bool favorite = false;
    bool hasLaunchId = false;

    bool isFreeToPlay = false;
    bool isGfnThursday = false;
    bool isTopSeller = false;
    bool isNewRelease = false;
    uint8_t supportedControls = 0;  // Bitmask real GFN: kUiControlGamepad | kUiControlKeyboardMouse
    uint32_t genreMask = 0;
    std::string minTier;
};

struct StoreViewState {
    int language = 0;
    bool signedIn = false;
    bool catalogLoading = false;
    bool catalogError = false;
    bool fullCatalogLoaded = false;
    bool liveSearching = false;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;
    bool hasRecoverableSession = false;
    std::string recoverableTitle;
    std::string appVersion;

    StoreFocusZone focusZone = StoreFocusZone::Grid;
    int topBarSelection = 1;  // UiTab::Store
    StoreCategory activeCategory = StoreCategory::All;
    int categoryCursor = 0;
    StoreGenre activeGenre = StoreGenre::All;
    int genreCursor = 0;

    int heroIndex = 0;
    int heroCount = 0;

    int selectedIndex = 0;
    int scrollRow = 0;

    bool profileMenuOpen = false;
    int profileSelection = 0;

    std::string searchQuery;
    bool searchKeyboardActive = false;

    bool qrModalOpen = false;
    int qrModalGameIndex = -1;
    StoreGameItem qrModalItem{};
};

struct StoreLayout {
    TopBarLayout topBar{};
    Rect heroRect{};
    Rect heroPrimaryBtnRect{};
    Rect heroSecondaryBtnRect{};
    Rect heroNextBtnRect{};
    std::vector<Rect> heroDotRects;
    std::vector<int> heroGameIndices;
    Rect searchPillRect{};
    Rect clearSearchRect{};
    std::array<Rect, static_cast<size_t>(StoreCategory::Count)> categoryRects{};
    std::array<Rect, static_cast<size_t>(StoreGenre::Count)> genreRects{};
    Rect gridRect{};
    std::vector<Rect> visibleCardRects;
    std::vector<int> visibleCardIndices;
    Rect qrModalRect{};
    Rect qrCloseBtnRect{};
    Rect qrLaunchBtnRect{};
    Rect profilePanelRect{};
    std::vector<Rect> profileItemRects;
    std::vector<ProfileAction> profileItemActions;
    Rect footerRect{};
};

enum class StoreCommandKind : int {
    None = 0,
    OpenTab,
    OpenGameDetail,
    LaunchGame,
    CategoryChanged,
    RefreshStore,
    OpenSearch,
    ClearSearch,
    ToggleFavorite,
    ProfileMenuAction,
};

struct StoreCommand {
    StoreCommandKind kind = StoreCommandKind::None;
    UiTab tab = UiTab::Store;
    int catalogIndex = -1;
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

inline constexpr int kStoreGridCols = 6;
inline constexpr int kStoreGridVisibleRows = 3;
inline constexpr int kStoreHeroMaxSlides = 7;

const char* StoreCategoryLabel(StoreCategory cat, int language);
const char* StoreGenreLabel(StoreGenre genre, int language);

void ClassifyStoreGame(StoreGameItem& item, int indexInCatalog, int totalCatalogCount);
bool StoreItemMatchesCategory(const StoreGameItem& item, StoreCategory cat, StoreGenre genre = StoreGenre::All);
bool StoreItemMatchesSearch(const StoreGameItem& item, const std::string& query);
std::string BuildStorePurchaseUrl(const std::string& title, const std::string& store, const std::string& explicitUrl);
std::vector<int> BuildStoreHeroSlides(const std::vector<StoreGameItem>& games);

void ClampStoreState(StoreViewState& st, int gameCount);
StoreCommand StoreMoveHorizontal(StoreViewState& st, int gameCount, int dir);
StoreCommand StoreMoveVertical(StoreViewState& st, int gameCount, int dir);
StoreCommand StoreActivate(StoreViewState& st, const std::vector<StoreGameItem>& games);
bool StoreCancel(StoreViewState& st);
StoreCommand StoreCycleCategory(StoreViewState& st, int gameCount, int dir);
bool StoreOpenQrForSelected(StoreViewState& st, const std::vector<StoreGameItem>& games);
void StoreToggleProfileMenu(StoreViewState& st);

StoreLayout DrawStoreView(Canvas& canvas,
                          const FontRenderer& font,
                          const StoreViewState& st,
                          const std::vector<StoreGameItem>& games,
                          UiImageCache* imageCache,
                          const RgbaImage* brandLogo,
                          const QrEncoderFn& qrEncoder,
                          uint32_t nowMs);

StoreCommand StoreHandleClick(StoreViewState& st,
                              const StoreLayout& layout,
                              const std::vector<StoreGameItem>& games,
                              int x, int y);

}  // namespace p4n::ui
