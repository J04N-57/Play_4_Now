/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista dedicada de detalle del juego (v1.26.12)
 *
 * - Muestra TODAS las tiendas disponibles con logos vectoriales y selector QR.
 * - Muestra descripcion en el idioma de la interfaz e iconos de mando/teclado.
 * - Bloquea por completo la cola si no se posee un juego de pago, mostrando
 *   aviso claro para adquirirlo en la tienda.
 * - Permite reclamar juegos Free-to-Play directamente desde la app.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_image_cache.hpp"
#include "ui_pad_icons.hpp"
#include "ui_store_view.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

struct GameDetailState {
    int language = 0;  // 0 = Español, 1 = English
    bool signedIn = false;
    std::string userName;
    std::string userTier;
    std::string regionLabel;
    std::string appVersion;

    int catalogIndex = -1;
    bool fromStore = false;
    std::string title;
    std::string publisher;
    std::string store;
    std::vector<std::string> availableStores;
    int selectedStoreIndex = 0;
    std::string genresText;
    std::string description;
    std::string imageUrl;
    std::string heroImageUrl;
    std::vector<std::string> screenshotUrls;
    std::string storeUrl;
    std::string launchAppId;
    bool linked = false;
    bool favorite = false;
    bool hasLaunchId = false;
    bool isFreeToPlay = false;
    bool isActiveRecoverableGame = false;
    bool justClaimed = false;
    bool metadataLoading = false;
    uint8_t supportedControls = 0;
    std::string minTier;

    int focusRow = 0;            // 0 = botones principales, 1 = tira de capturas
    int selectedAction = 0;
    int selectedScreenshot = 0;
    int screenshotScroll = 0;
    bool qrModalOpen = false;
    bool screenshotModalOpen = false;
};

struct GameDetailLayout {
    Rect primaryBtnRect{};
    Rect secondaryBtnRect{};
    Rect favBtnRect{};
    std::vector<Rect> storeChipRects;
    std::vector<Rect> screenshotRects;
    std::vector<int> screenshotIndices;
    Rect screenshotModalRect{};
    Rect screenshotPrevRect{};
    Rect screenshotNextRect{};
    Rect screenshotCloseRect{};
    Rect qrModalRect{};
    Rect qrLaunchBtnRect{};
    Rect qrCloseBtnRect{};
    Rect qrPrevStoreRect{};
    Rect qrNextStoreRect{};
    Rect footerRect{};
};

enum class GameDetailCommandKind : int {
    None = 0,
    LaunchGame,
    ResumeSession,
    OpenLogin,
    ClaimFreeGame,
    ToggleFavorite,
    Back,
};

struct GameDetailCommand {
    GameDetailCommandKind kind = GameDetailCommandKind::None;
    int catalogIndex = -1;
    bool fromStore = false;
    std::string selectedStore;
};

void ClampGameDetailState(GameDetailState& st);
std::string GameDetailActiveStore(const GameDetailState& st);
void GameDetailCycleStore(GameDetailState& st, int dir);
GameDetailCommand GameDetailMoveVertical(GameDetailState& st, int dir);
GameDetailCommand GameDetailMoveHorizontal(GameDetailState& st, int dir);
GameDetailCommand GameDetailActivate(GameDetailState& st);
GameDetailCommand GameDetailCancel(GameDetailState& st);

GameDetailLayout DrawGameDetailView(Canvas& canvas,
                                    const FontRenderer& font,
                                    const GameDetailState& st,
                                    UiImageCache* imageCache,
                                    const RgbaImage* brandLogo,
                                    const QrEncoderFn& qrEncoder,
                                    uint32_t nowMs);

GameDetailCommand GameDetailHandleClick(GameDetailState& st,
                                        const GameDetailLayout& layout,
                                        int x, int y);

}  // namespace p4n::ui
