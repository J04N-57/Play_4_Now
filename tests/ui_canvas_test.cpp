/* SPDX-License-Identifier: GPL-3.0-only */
#include "src/ps4/ui/ui_canvas.hpp"
#include "src/ps4/ui/ui_font.hpp"
#include "src/ps4/ui/ui_image_cache.hpp"
#include "src/ps4/ui/ui_image_decode.hpp"
#include "src/ps4/ui/ui_launch_overlay.hpp"
#include "src/ps4/ui/ui_library_view.hpp"
#include "src/ps4/ui/ui_store_view.hpp"
#include "src/ps4/ui/ui_profile_menu.hpp"
#include "src/ps4/ui/ui_settings_view.hpp"
#include "src/ps4/ui/ui_stream_menu.hpp"
#include "src/ps4/ui/ui_virtual_keyboard.hpp"
#include "src/ps4/gyro_aim.hpp"
#include "src/ps4/ui/ui_about_view.hpp"
#include "src/ps4/ui/ui_account_view.hpp"
#include "src/ps4/ui/ui_game_detail_view.hpp"
#include "src/ps4/ui/ui_stats_hud.hpp"
#include <filesystem>
#include "src/ps4/ui/ui_pad_icons.hpp"
#include "src/ps4/ui/ui_topbar.hpp"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace p4n::ui;

static int g_failures = 0;

static void Expect(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "  [FAIL] %s\n", msg);
        ++g_failures;
    }
}

static void TestCanvasPrimitivesAndClip() {
    Canvas c(320, 180);
    c.Clear(theme::kBgBase);

    c.PushClip(Rect{20, 20, 40, 30});
    c.FillRect(Rect{0, 0, 320, 180}, theme::kLime);
    c.PopClip();

    const uint8_t* pOut = c.Data() + (10u * 320u + 10u) * 4u;
    Expect(pOut[0] == theme::kBgBase.r && pOut[1] == theme::kBgBase.g && pOut[2] == theme::kBgBase.b,
           "Pixel fuera de clip no debe modificarse");

    const uint8_t* pIn = c.Data() + (30u * 320u + 30u) * 4u;
    Expect(pIn[0] == theme::kLime.r && pIn[1] == theme::kLime.g && pIn[2] == theme::kLime.b,
           "Pixel dentro de clip debe recibir kLime");

    c.FillRoundedRect(Rect{-12, -8, 120, 64}, 14, theme::kSurface);
    c.DrawRoundedRectOutline(Rect{100, 40, 140, 90}, 14, 3, theme::kLime);
    c.DrawRoundedGlow(Rect{100, 40, 140, 90}, 14, 10, theme::kLimeGlow);
    c.FillRoundedGradientH(Rect{10, 120, 300, 50}, 12, theme::kOverlayScrim, theme::kOverlayScrim.withAlpha(0));
    c.FillRoundedGradientV(Rect{200, 10, 110, 100}, 10, theme::kSurfaceElevated, theme::kBgBase);
    c.FillCircle(290.0f, 30.0f, 18.0f, theme::kOnline);
    c.DrawCircleOutline(290.0f, 30.0f, 22.0f, 2.0f, theme::kLimeBright);
    c.DrawLine(-10.0f, 10.0f, 330.0f, 170.0f, 2.5f, theme::kTextPrimary);
    c.FillTriangle(50.0f, 80.0f, 80.0f, 95.0f, 50.0f, 110.0f, theme::kLime);
}

static void TestImageCoverFastPathAndCanaries() {
    RgbaImage img{};
    img.width = 64;
    img.height = 64;
    img.pixels.assign(64u * 64u * 4u, 255u);
    for (size_t i = 0; i < img.pixels.size(); i += 4) {
        img.pixels[i + 0] = 0x12;
        img.pixels[i + 1] = 0x34;
        img.pixels[i + 2] = 0x56;
        img.pixels[i + 3] = 0xFF;
    }

    Canvas c(128, 96);
    c.Clear(theme::kBgBase);
    // 1:1 exact size fast path with rounded corners
    c.BlitImageCover(img, Rect{16, 16, 64, 64}, 10, 255);
    const uint8_t* mid = c.Data() + (48u * 128u + 48u) * 4u;
    Expect(mid[0] == 0x12 && mid[1] == 0x34 && mid[2] == 0x56,
           "BlitImageCover ruta rapida 1:1 debe copiar los canales exactamente");

    constexpr size_t kCanary = 256;
    const int pitch = 128 * 4;
    const size_t body = static_cast<size_t>(pitch) * 96u;
    std::vector<uint8_t> rgbaBuf(kCanary + body + kCanary, 0xAA);
    c.CopyToRgbaPitch(rgbaBuf.data() + kCanary, 128, 96, pitch);
    bool ok = true;
    for (size_t i = 0; i < kCanary; ++i) {
        if (rgbaBuf[i] != 0xAA || rgbaBuf[kCanary + body + i] != 0xAA) ok = false;
    }
    Expect(ok, "CopyToRgbaPitch no escribe fuera de canarios");

    std::vector<uint8_t> bgraBuf(kCanary + body + kCanary, 0x55);
    c.CopyToBgraPitch(bgraBuf.data() + kCanary, 128, 96, pitch);
    ok = true;
    for (size_t i = 0; i < kCanary; ++i) {
        if (bgraBuf[i] != 0x55 || bgraBuf[kCanary + body + i] != 0x55) ok = false;
    }
    Expect(ok, "CopyToBgraPitch no escribe fuera de canarios");
}

static void TestImageCacheLruAndClear() {
    UiImageCache cache;
    RgbaImage sample{};
    sample.width = 4;
    sample.height = 4;
    sample.pixels.assign(4u * 4u * 4u, 200u);

    for (int i = 0; i < 70; ++i) {
        cache.InjectForTest("https://example.invalid/cover_" + std::to_string(i), ImageSlotKind::Cover, sample);
    }
    // v1.25: el limite LRU de portadas de Biblioteca es 64
    Expect(cache.RequestCover("https://example.invalid/cover_0") == nullptr,
           "UiImageCache LRU debe desalojar portadas mas antiguas por encima de 64");
    Expect(cache.RequestCover("https://example.invalid/cover_69") != nullptr,
           "UiImageCache LRU debe conservar portadas mas recientes");

    for (int i = 0; i < 80; ++i) {
        cache.InjectForTest("https://example.invalid/scover_" + std::to_string(i), ImageSlotKind::StoreCover, sample);
    }
    Expect(cache.RequestStoreCover("https://example.invalid/scover_0") == nullptr,
           "UiImageCache LRU de Tienda debe desalojar por encima de 72");
    Expect(cache.RequestStoreCover("https://example.invalid/scover_79") != nullptr,
           "UiImageCache LRU de Tienda debe conservar portadas recientes");

    cache.InjectForTest("https://example.invalid/hero_1", ImageSlotKind::Hero, sample);
    Expect(cache.RequestHeroDebounced("https://example.invalid/hero_1", 1000, 150) != nullptr,
           "RequestHeroDebounced devuelve al instante si el banner ya esta en RAM");

    cache.ClearRamCache();
    Expect(cache.RequestCover("https://example.invalid/cover_69") == nullptr,
           "ClearRamCache debe vaciar toda la RAM antes del stream");
}

static void TestLibraryNavigationAndLaunchOverlay() {
    std::vector<LibraryGameItem> recentGames;
    std::vector<LibraryGameItem> games;
    for (int i = 0; i < 18; ++i) {
        LibraryGameItem item{};
        item.catalogIndex = i * 3;
        item.title = "Juego de Prueba " + std::to_string(i + 1);
        item.description = "Descripcion breve de prueba.";
        item.store = (i % 2 == 0) ? "STEAM" : "EPIC";
        item.favorite = (i == 0 || i == 4);
        if (i < 10) recentGames.push_back(item);
        games.push_back(std::move(item));
    }

    LibraryViewState st{};
    st.signedIn = true;
    st.userName = "JugadorPS4";
    st.hasRecoverableSession = true;
    st.recoverableTitle = "Cyberpunk 2077";
    st.appVersion = "1.27.1";
    st.focusZone = LibraryFocusZone::LibraryGrid;

    const int rc = 0;
    const int ac = static_cast<int>(games.size());
    Expect(kLibraryVisibleCards == 7 && kLibraryGridCols == 7,
           "Biblioteca v1.26.12 debe mostrar exactamente 7 portadas horizontales");
    for (int i = 0; i < 5; ++i) {
        (void)LibraryMoveHorizontal(st, rc, ac, 1);
    }
    Expect(st.gridSelected == 5, "LibraryMoveHorizontal debe avanzar a columna 5 en fila 0 (7 cols)");

    const LibraryCommand detailCmd = LibraryActivate(st, recentGames, games);
    Expect(detailCmd.kind == LibraryCommandKind::OpenGameDetail && detailCmd.catalogIndex == 15,
           "LibraryActivate en Biblioteca 7 cols debe emitir OpenGameDetail con el catalogIndex exacto");

    // Bajar 1 fila (+7)
    (void)LibraryMoveVertical(st, rc, ac, 1);
    Expect(st.gridSelected == 5 + kLibraryGridCols, "Abajo en LibraryGrid avanza 1 fila (+7)");

    // Subir desde fila 0 directo a TopBar (sin fila Seguir jugando) y abrir Perfil
    st.gridSelected = 0;
    st.gridScrollRow = 0;
    (void)LibraryMoveVertical(st, rc, ac, -1);
    Expect(st.focusZone == LibraryFocusZone::TopBar, "Arriba desde fila 0 pasa directo a TopBar (sin Seguir jugando)");
    st.topBarSelection = static_cast<int>(UiTab::Profile);
    (void)LibraryActivate(st, recentGames, games);
    Expect(st.profileMenuOpen && st.focusZone == LibraryFocusZone::ProfileMenu,
           "Activar Perfil en TopBar abre el menu desplegable");
    Expect(LibraryCancel(st) && !st.profileMenuOpen && st.focusZone == LibraryFocusZone::LibraryGrid,
           "LibraryCancel cierra el desplegable de Perfil y devuelve foco a LibraryGrid");

    FontRenderer font;
    UiImageCache cache;
    Canvas c1080(1920, 1080);
    const LibraryLayout lay = DrawLibraryView(c1080, font, st, recentGames, games, &cache, nullptr, 1000);
    Expect(lay.recentCardRects.empty(), "Biblioteca v1.26.12 no debe dibujar fila Seguir jugando");
    Expect(lay.gridCardRects.size() == 14u, "DrawLibraryView debe dibujar 2 filas x 7 columnas = 14 portadas visibles");

    const LibraryCommand clickCard = LibraryHandleClick(
        st, lay, recentGames, games, lay.gridCardRects[0].x + 20, lay.gridCardRects[0].y + 20);
    Expect(clickCard.kind == LibraryCommandKind::OpenGameDetail,
           "Clic en caratula de Biblioteca debe emitir OpenGameDetail");

    for (int lState = 1; lState <= 3; ++lState) {
        LaunchOverlayState lo{};
        lo.launchState = lState;
        lo.cloudStatus = (lState == 1) ? 1 : 2;
        lo.queuePosition = (lState == 1) ? 14 : 0;
        lo.rawQueuePosition = (lState == 1) ? 29 : 0;
        lo.serverSwitchCount = (lState == 1) ? 2 : 0;
        lo.countdownSec = 7;
        lo.animMs = 1234;
        lo.gameTitle = "Juego de Prueba 1";
        lo.storeName = "STEAM";
        lo.serverHost = "NP-ATL-03";
        lo.profileLine = "1080P • 60 FPS • 30 MBPS";
        lo.errorMessage = "Error de prueba controlado";
        RgbaImage heroBg{}; heroBg.width = 16; heroBg.height = 9; heroBg.pixels.assign(16u * 9u * 4u, 90u);
        const Rect modal = DrawLaunchOverlay(c1080, font, lo, nullptr, true, &heroBg);
        Expect(!modal.empty() && modal.right() < 1920 && modal.bottom() < 1080,
               "DrawLaunchOverlay debe centrar el modal dentro del lienzo 1080p");
    }

    // v1.26.1: Suavizado de saltos de cola en el mismo servidor + reinicio al reasignar nodo
    {
        QueuePositionSmoother qs{};
        Expect(!qs.Update(194, "NP-ASH-04") && qs.displayedQueue == 194, "Primera lectura fija cola inicial");
        Expect(!qs.Update(88, "NP-ASH-04") && qs.displayedQueue == 88, "Avance de cola baja de inmediato");
        // Dos picos temporales al alza en el mismo servidor se absorben sin saltar
        Expect(!qs.Update(148, "NP-ASH-04") && qs.displayedQueue == 88, "Pico 1 al alza se absorbe");
        Expect(!qs.Update(144, "NP-ASH-04") && qs.displayedQueue == 88, "Pico 2 al alza se absorbe");
        // Tercer poll consecutivo alto empuja suavemente sin saltar de golpe al maximo
        Expect(!qs.Update(153, "NP-ASH-04") && qs.displayedQueue > 88 && qs.displayedQueue < 153,
               "Retroceso sostenido de 3 consultas ajusta gradualmente");
        // Reasignacion de nodo por NVIDIA reinicia base de cola e incrementa serverSwitchCount
        Expect(qs.Update(117, "NP-ATL-03") && qs.displayedQueue == 117 && qs.serverSwitchCount == 1,
               "Reasignacion de nodo actualiza cola real y cuenta el cambio de servidor");
    }

    // v1.25.1: En Biblioteca vacia sin sesion, pulsar X sobre la pestana Biblioteca debe abrir Login directo
    {
        std::vector<LibraryGameItem> emptyList;
        LibraryViewState emptySt{};
        emptySt.signedIn = false;
        emptySt.focusZone = LibraryFocusZone::RecentRow;
        emptySt.topBarSelection = 0;
        const LibraryCommand loginCmd = LibraryActivate(emptySt, emptyList, emptyList);
        Expect(loginCmd.kind == LibraryCommandKind::OpenLogin,
               "Biblioteca vacia sin sesion debe emitir OpenLogin al pulsar X");
        emptySt.signedIn = true;
        const LibraryCommand refreshCmd = LibraryActivate(emptySt, emptyList, emptyList);
        Expect(refreshCmd.kind == LibraryCommandKind::RefreshLibrary,
               "Biblioteca vacia con sesion iniciada debe emitir RefreshLibrary al pulsar X");
    }

    st.profileMenuOpen = true;
    Canvas c720(1280, 720);
    const LibraryLayout lay720 = DrawLibraryView(c720, font, st, recentGames, games, &cache, nullptr, 1500);
    Expect(lay720.profilePanelRect.right() <= 1280 && lay720.profilePanelRect.bottom() <= 720,
           "Desplegable de Perfil a 720p debe caber dentro de 1280x720");
}


static void TestCoverPreScaleFixedPoint() {
    std::vector<uint8_t> src(40u * 20u * 4u, 0u);
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 40; ++x) {
            uint8_t* p = src.data() + (static_cast<size_t>(y) * 40u + static_cast<size_t>(x)) * 4u;
            p[0] = (x >= 10 && x < 30) ? 200u : 20u;
            p[1] = 100u;
            p[2] = 50u;
            p[3] = 255u;
        }
    }
    std::vector<uint8_t> dst;
    Expect(ResizeRgbaCoverBilinear(src.data(), 40, 20, 20, 20, dst),
           "ResizeRgbaCoverBilinear debe escalar y recortar 40x20 -> 20x20");
    Expect(dst.size() == 20u * 20u * 4u, "ResizeRgbaCoverBilinear tamano exacto de salida");
    const uint8_t* center = dst.data() + (10u * 20u + 10u) * 4u;
    Expect(center[0] >= 190u && center[1] == 100u && center[2] == 50u,
           "Recorte Cover centrado debe conservar el bloque central");
}

static void TestStoreAndSearchViewsV120() {
    std::vector<StoreGameItem> catalog;
    const char* titles[18] = {
        "Cyberpunk 2077", "Fortnite", "Apex Legends", "The Witcher 3", "DOOM Eternal",
        "Battlefield 1", "Assassin's Creed Mirage", "Baldur's Gate 3", "Forza Horizon 5",
        "Civilization VI", "Hades", "Warframe", "Starfield", "Control",
        "Rocket League", "Halo Infinite", "Hollow Knight", "Ghost Recon Wildlands"
    };
    const char* stores[18] = {
        "STEAM", "EPIC", "STEAM", "GOG", "STEAM",
        "EA", "UBISOFT", "STEAM", "XBOX",
        "STEAM", "STEAM", "STEAM", "XBOX", "EPIC",
        "EPIC", "XBOX", "STEAM", "UBISOFT"
    };
    for (int i = 0; i < 18; ++i) {
        StoreGameItem item{};
        item.catalogIndex = i;
        item.title = titles[i];
        item.store = stores[i];
        item.publisher = (i % 3 == 0) ? "CD PROJEKT RED" : "Ubisoft";
        item.linked = (i % 3 == 0);
        item.hasLaunchId = true;
        item.favorite = (i == 0);
        ClassifyStoreGame(item, i, 18);
        catalog.push_back(std::move(item));
    }

    Expect(catalog[1].isFreeToPlay && catalog[2].isFreeToPlay && catalog[11].isFreeToPlay,
           "ClassifyStoreGame debe identificar juegos gratuitos conocidos (Fortnite, Apex, Warframe)");
    Expect(BuildStorePurchaseUrl("Cyberpunk 2077", "STEAM", "").find("store.steampowered.com") != std::string::npos,
           "BuildStorePurchaseUrl debe generar URL valida de Steam");
    Expect(BuildStorePurchaseUrl("Fortnite", "EPIC", "").find("store.epicgames.com") != std::string::npos,
           "BuildStorePurchaseUrl debe generar URL valida de Epic Games");

    StoreViewState st{};
    st.signedIn = true;
    st.fullCatalogLoaded = true;
    st.userName = "JugadorPS4";
    st.appVersion = "1.20";

    (void)StoreMoveHorizontal(st, static_cast<int>(catalog.size()), 1);
    Expect(st.selectedIndex == 1, "StoreMoveHorizontal derecha avanza al indice 1");
    (void)StoreMoveVertical(st, static_cast<int>(catalog.size()), 1);
    Expect(st.selectedIndex == 1 + kStoreGridCols && kStoreGridCols == 6 && kStoreGridVisibleRows == 3,
           "StoreMoveVertical abajo avanza exactamente 1 fila (+6) en rejilla 6x3");
    (void)StoreMoveVertical(st, static_cast<int>(catalog.size()), 1);
    Expect(st.selectedIndex == 1 + kStoreGridCols * 2 && st.scrollRow == 1,
           "Al bajar a fila 2 en Tienda con banner, scrollRow avanza a 1 ocultando el banner para mostrar la fila 3");
    // Probar navegacion al banner destacado (StoreFocusZone::Hero)
    st.selectedIndex = 0; st.scrollRow = 0; st.focusZone = StoreFocusZone::Grid;
    (void)StoreMoveVertical(st, static_cast<int>(catalog.size()), -1);
    Expect(st.focusZone == StoreFocusZone::Categories, "Arriba desde fila 0 de Tienda pasa a Categories");
    (void)StoreMoveVertical(st, static_cast<int>(catalog.size()), -1);
    Expect(st.focusZone == StoreFocusZone::Hero, "Arriba desde Categories pasa al banner destacado Hero");
    (void)StoreMoveHorizontal(st, static_cast<int>(catalog.size()), 1);
    Expect(st.heroIndex == 1, "Derecha en Hero avanza al siguiente juego destacado");
    const StoreCommand heroAct = StoreActivate(st, catalog);
    Expect(heroAct.kind == StoreCommandKind::OpenGameDetail, "Activar banner Hero abre la Ficha de Detalle");
    st.focusZone = StoreFocusZone::Grid;

    st.selectedIndex = 1;
    const StoreCommand actStore = StoreActivate(st, catalog);
    Expect(actStore.kind == StoreCommandKind::OpenGameDetail && actStore.catalogIndex == 1,
           "Activar juego en Tienda v1.25 abre la vista dedicada de detalle (OpenGameDetail)");
    Expect(StoreOpenQrForSelected(st, catalog) && st.qrModalOpen && st.focusZone == StoreFocusZone::QrModal,
           "StoreOpenQrForSelected abre el modal QR de compra");

    auto testQrEncoder = [](const std::string&, QrMatrix& out) -> bool {
        out.size = 25;
        out.modules.assign(25u * 25u, 0u);
        for (int y = 0; y < 25; ++y)
            for (int x = 0; x < 25; ++x)
                out.modules[static_cast<size_t>(y) * 25u + static_cast<size_t>(x)] = static_cast<uint8_t>((x + y) & 1);
        return true;
    };

    FontRenderer font;
    UiImageCache cache;
    Canvas c1080(1920, 1080);
    const StoreLayout sLay = DrawStoreView(c1080, font, st, catalog, &cache, nullptr, testQrEncoder, 2000);
    Expect(!sLay.qrModalRect.empty() && sLay.qrModalRect.right() < 1920 && sLay.qrModalRect.bottom() < 1080,
           "Modal QR de Tienda debe renderizar dentro de 1920x1080");
    Expect(StoreCancel(st) && !st.qrModalOpen && st.focusZone == StoreFocusZone::Grid,
           "StoreCancel cierra el modal QR y devuelve el foco a la cuadricula");

    Expect(static_cast<int>(StoreCategory::Count) == 6, "Tienda v1.24 debe tener exactamente 6 categorias (sin Proximamente ni Generos)");
    Expect(std::string(StoreCategoryLabel(StoreCategory::All, 0)) == "Todos", "Primera categoria de Tienda debe ser Todos");
    st.activeCategory = StoreCategory::All;
    Canvas c720(1280, 720);
    st.searchQuery = "Cyber";
    Expect(StoreItemMatchesSearch(catalog[0], st.searchQuery) && !StoreItemMatchesSearch(catalog[1], st.searchQuery),
           "StoreItemMatchesSearch debe filtrar el catalogo de Tienda en vivo");
    const StoreLayout sLay720 = DrawStoreView(c720, font, st, catalog, &cache, nullptr, testQrEncoder, 2200);
    Expect(sLay720.heroRect.h == 0 && !sLay720.gridRect.empty() && !sLay720.searchPillRect.empty() && !sLay720.clearSearchRect.empty() && sLay720.footerRect.bottom() == 720,
           "Tienda con busqueda activa oculta el banner y ajusta 6x3 limpiamente a 1280x720");
    st.searchQuery.clear(); st.scrollRow = 0;
    const StoreLayout sLayHero720 = DrawStoreView(c720, font, st, catalog, &cache, nullptr, testQrEncoder, 2300);
    Expect(sLayHero720.heroRect.h > 0 && !sLayHero720.heroPrimaryBtnRect.empty() && !sLayHero720.heroDotRects.empty(),
           "Tienda sin busqueda en scrollRow 0 debe renderizar el banner destacado GFN con boton y puntos");
}

static void TestSettingsAndProfileViewsV121() {
    using namespace p4n::ui;
    FontRenderer font;

    // Saneamiento de ping de regiones (nunca mostrar codigos Orbis negativos como -2143223530)
    Expect(FormatRegionPingText(-2143223530, 0) == "-- ms", "Ping Orbis negativo debe sanearse a -- ms");
    Expect(FormatRegionPingText(-1, 1) == "-- ms", "Ping -1 debe sanearse a -- ms");
    Expect(FormatRegionPingText(0, 0) == "-- ms", "Ping 0 debe sanearse a -- ms");
    Expect(FormatRegionPingText(12000, 1) == "-- ms", "Ping > 9999 debe sanearse a -- ms");
    Expect(FormatRegionPingText(48, 0) == "48 ms", "Ping valido 48 ms debe formatearse correctamente");

    // Menu de Perfil unificado (signedOut vs signedIn)
    const auto actionsOut = BuildProfileMenuActions(false);
    const auto actionsIn = BuildProfileMenuActions(true);
    Expect(actionsIn.size() == actionsOut.size() + 1, "Menu de perfil conectado incluye Cerrar sesion");

    // 4 bloques de Configuracion y elementos no vacios
    for (int b = 0; b < static_cast<int>(SettingsBlock::Count); ++b) {
        const auto items = BuildSettingsBlockItems(static_cast<SettingsBlock>(b));
        Expect(!items.empty(), "Cada bloque de configuracion debe declarar al menos un ajuste");
    }

    std::vector<SettingsRegionEntry> regions = {
        {"US Southeast", "https://us-southeast.cloudmatchbeta.nvidiagrid.net", 52},
        {"EU Central", "https://eu-central.cloudmatchbeta.nvidiagrid.net", -2143223530},
        {"US South", "https://us-south.cloudmatchbeta.nvidiagrid.net", -1},
    };

    SettingsViewState st{};
    st.language = 0;
    st.signedIn = true;
    st.userName = "Play4NowTester";
    st.userSubtitle = "GeForce NOW Performance";
    st.linkedSummary = "24 juegos en tu biblioteca";
    st.appVersion = "1.21";

    SettingsValues vals{};
    vals.resolution = 2;
    vals.fps = 60;
    vals.bitrate = 35;
    vals.regionState = 2;
    vals.hasUnsavedChanges = true;

    Canvas c1080(1920, 1080);
    Canvas c720(1280, 720);

    for (int b = 0; b < static_cast<int>(SettingsBlock::Count); ++b) {
        st.activeBlock = static_cast<SettingsBlock>(b);
        st.selectedItem = 0;
        ClampSettingsState(st, static_cast<int>(regions.size()));
        const SettingsLayout l1080 = DrawSettingsView(c1080, font, st, vals, regions, nullptr, 3000);
        Expect(!l1080.itemRects.empty() && l1080.itemRects.size() == l1080.itemIds.size(),
               "DrawSettingsView 1080p debe dibujar todos los ajustes del bloque");
        const SettingsLayout l720 = DrawSettingsView(c720, font, st, vals, regions, nullptr, 3100);
        Expect(!l720.contentRect.empty() && l720.footerRect.bottom() == 720,
               "DrawSettingsView 720p debe ajustarse limpiamente al lienzo");
    }

    // Desplegable de Perfil desde Configuracion
    SettingsToggleProfileMenu(st);
    Expect(st.profileMenuOpen && st.focusZone == SettingsFocusZone::ProfileMenu,
           "SettingsToggleProfileMenu abre el menu de perfil");
    const SettingsLayout lPm = DrawSettingsView(c1080, font, st, vals, regions, nullptr, 3200);
    Expect(lPm.profileMenu.itemRects.size() == actionsIn.size(),
           "DrawProfileDropdown en Configuracion debe listar todas las acciones");
    const SettingsCommand pmCmd = SettingsActivate(st, static_cast<int>(regions.size()));
    Expect(pmCmd.kind == SettingsCommandKind::ProfileMenuAction && !st.profileMenuOpen,
           "Activar opcion de perfil en Configuracion devuelve ProfileMenuAction y cierra el menu");

    // Modal de seleccion de region
    SettingsOpenRegionPicker(st, regions[0].url, regions);
    Expect(st.regionPickerOpen && st.regionSelection == 1,
           "SettingsOpenRegionPicker preselecciona la region activa");
    const SettingsLayout lReg = DrawSettingsView(c1080, font, st, vals, regions, nullptr, 3300);
    Expect(!lReg.regionRowRects.empty(), "Modal de region debe renderizar filas seleccionables");
    const SettingsCommand regCmd = SettingsActivate(st, static_cast<int>(regions.size()));
    Expect(regCmd.kind == SettingsCommandKind::CommitRegion && regCmd.regionIndex == 1 && !st.regionPickerOpen,
           "Confirmar region devuelve CommitRegion y cierra el modal");
}

static void TestStreamMenuV122() {
    using namespace p4n::ui;
    FontRenderer font;

    // 1. Limite de tiempo de sesion 100% automatico por plan de cuenta GFN (v1.25)
    Expect(InferSessionLimitMinutes("FREE", true) == 60, "Plan Free debe estimar 60 min");
    Expect(InferSessionLimitMinutes("Performance", false) == 360, "Plan Performance debe estimar 360 min");
    Expect(InferSessionLimitMinutes("Ultimate", false) == 480, "Plan Ultimate debe estimar 480 min");

    // 2. Pestana General tiene 7 acciones (v1.26.3: incluye Microfono con vumetro y quita Solicitar cuadro clave)
    const auto genItems = BuildStreamMenuTabItems(StreamMenuTab::General);
    Expect(genItems.size() == 7, "Pestana General del menu lateral v1.26.3 debe tener 7 opciones");
    Expect(genItems.front() == StreamMenuItemId::ResumeGame, "Primera opcion debe ser Reanudar juego");
    Expect(genItems[2] == StreamMenuItemId::ToggleMic, "Tercera opcion de General debe ser Microfono");
    Expect(genItems[5] == StreamMenuItemId::BackToCatalog, "Penultima opcion debe ser Volver al catalogo");
    Expect(genItems.back() == StreamMenuItemId::EndSession, "Ultima opcion debe ser Finalizar sesion GFN");

    // 3. Reconocedor de gestos del panel tactil DualShock 4
    TouchpadGestureTracker tr{};
    // OPTIONS + deslizar hacia arriba -> abre teclado PS4 incluso en modo Raton tactil
    Expect(tr.Update(true, false, true, 900, 720, TouchpadMode::Mouse, TouchpadGestureMode::Disabled) == TouchpadGestureEvent::None,
           "Inicio de toque con OPTIONS no debe disparar de golpe");
    Expect(tr.Update(true, false, true, 910, 380, TouchpadMode::Mouse, TouchpadGestureMode::Disabled) == TouchpadGestureEvent::OpenKeyboard,
           "OPTIONS + deslizar hacia arriba debe abrir el teclado PS4 en cualquier modo");
    Expect(tr.suppressOptionsUntilRelease, "Tras abrir teclado, OPTIONS debe quedar suprimido hasta soltar");
    Expect(tr.Update(false, false, false, 0, 0, TouchpadMode::Mouse, TouchpadGestureMode::Disabled) == TouchpadGestureEvent::None,
           "Al soltar dedo y OPTIONS se rearma el tracker");
    Expect(!tr.suppressOptionsUntilRelease, "Al soltar OPTIONS se libera la supresion");

    // Deslizar arriba directo (sin OPTIONS) en modo Gestos -> OpenKeyboard (v1.23)
    (void)tr.Update(true, false, false, 900, 720, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft);
    Expect(tr.Update(true, false, false, 905, 360, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft) == TouchpadGestureEvent::OpenKeyboard,
           "Deslizar hacia arriba en modo Gestos debe abrir el teclado PS4 directamente");
    (void)tr.Update(false, false, false, 0, 0, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft);

    // Deslizar abajo en modo Gestos -> ToggleMenu
    (void)tr.Update(true, false, false, 900, 180, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft);
    Expect(tr.Update(true, false, false, 910, 560, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft) == TouchpadGestureEvent::ToggleMenu,
           "Deslizar hacia abajo en modo Gestos debe abrir/cerrar el menu lateral");
    (void)tr.Update(false, false, false, 0, 0, TouchpadMode::Gestures, TouchpadGestureMode::DownAndLeft);

    // Deslizar abajo en modo Raton tactil NO debe abrir el menu lateral
    (void)tr.Update(true, false, false, 900, 180, TouchpadMode::Mouse, TouchpadGestureMode::DownAndLeft);
    Expect(tr.Update(true, false, false, 910, 560, TouchpadMode::Mouse, TouchpadGestureMode::DownAndLeft) == TouchpadGestureEvent::None,
           "Deslizar hacia abajo en modo Raton tactil no debe disparar el menu");

    // 4. Renderizado del panel lateral en 1080p y 720p con telemetria y minigrafica
    StreamMenuState st{};
    st.language = 0;
    st.hudEnabled = true;
    st.sharpnessLevel = 1;
    st.appVersion = "1.22";

    StreamTelemetrySnapshot tel{};
    tel.gameTitle = "Tom Clancy's Ghost Recon Wildlands";
    tel.regionName = "US Florida | 48 ms";
    tel.membershipTier = "FREE";
    tel.adsRequired = true;
    tel.elapsedSec = 18 * 60;
    tel.limitMinutes = 60;
    tel.fps = 60;
    tel.decodeFps = 60;
    tel.kbps = 28500;
    tel.rttMs = 48;
    tel.lossPercent10 = 2;
    tel.resW = 1920;
    tel.resH = 1080;
    tel.hardwareDecode = true;
    tel.directVideoOut = true;
    tel.frametimeCount = 30;
    for (int i = 0; i < 30; ++i) tel.frametimeMs[static_cast<size_t>(i)] = 16.6f + static_cast<float>(i % 4);

    for (auto fb : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
        int pw = 0, ph = 0, ox = 0, oy = 0;
        ComputeStreamMenuDimensions(fb.first, fb.second, pw, ph, ox, oy);
        Expect(pw > 0 && ph > 0 && ox + pw <= fb.first && oy + ph <= fb.second,
               "ComputeStreamMenuDimensions debe caber dentro del framebuffer");
        Canvas c(pw, ph);
        st.activeTab = StreamMenuTab::General;
        st.selectedItem = 2;
        const StreamMenuCommand micCmd = StreamMenuMoveHorizontal(st, 1);
        Expect(micCmd.kind == StreamMenuCommandKind::ToggleMic,
               "Ajuste horizontal en Microfono debe emitir ToggleMic");
        const StreamMenuCommand micAct = StreamMenuActivate(st);
        Expect(micAct.kind == StreamMenuCommandKind::ToggleMic,
               "Pulsar X en Microfono debe emitir ToggleMic");
        // Validar dibujo del vumetro de microfono en los 3 estados (silenciado, sin micro, activo con nivel)
        st.micEnabled = true;
        st.micDeviceOpen = false;
        st.micLevelPct = 0;
        (void)DrawStreamMenu(c, font, st, tel, nullptr, 4800);
        st.micDeviceOpen = true;
        st.micLevelPct = 65;
        st.micRateHz = 16000;

        st.selectedItem = 6;
        st.confirmEndSession = false;
        const StreamMenuCommand endFirst = StreamMenuActivate(st);
        Expect(endFirst.kind == StreamMenuCommandKind::None && st.confirmEndSession,
               "Primera pulsacion en Finalizar sesion debe pedir confirmacion");
        const StreamMenuLayout lGen = DrawStreamMenu(c, font, st, tel, nullptr, 5000);
        Expect(lGen.itemRects.size() == 7, "DrawStreamMenu General v1.26.3 debe dibujar 7 opciones");
        Expect(lGen.itemRects.back().bottom() <= lGen.footerRect.y,
               "Las 7 filas de General deben caber sin pisar el pie del menu lateral");
        const StreamMenuCommand endSecond = StreamMenuActivate(st);
        Expect(endSecond.kind == StreamMenuCommandKind::EndSession && !st.confirmEndSession,
               "Segunda pulsacion en Finalizar sesion debe emitir EndSession");
        StreamMenuSwitchTab(st, 1);
        const StreamMenuLayout lCtl = DrawStreamMenu(c, font, st, tel, nullptr, 5500);
        Expect(lCtl.itemRects.size() == 7, "DrawStreamMenu Controles v1.26.9 debe dibujar 7 opciones (+3 de giroscopio)");
        Expect(lCtl.pillRects.size() == 7, "DrawStreamMenu Controles debe reportar 7 pillRects centradas");
        for (size_t pi = 0; pi < lCtl.pillRects.size(); ++pi) {
            Expect(lCtl.pillRects[pi].x >= lCtl.itemRects[pi].x &&
                   lCtl.pillRects[pi].right() <= lCtl.itemRects[pi].right(),
                   "Cada pildora debe quedar completamente dentro de su fila");
        }
        // Validar menu de seleccion desplegable (v1.26.8) en Modo del panel tactil (item 0)
        st.selectedItem = 0;
        const StreamMenuCommand openPickerCmd = StreamMenuActivate(st);
        Expect(openPickerCmd.kind == StreamMenuCommandKind::None && st.pickerOpen &&
               st.pickerItem == StreamMenuItemId::TouchpadMode,
               "Pulsar X en Modo del panel tactil debe abrir el menu de seleccion");
        const StreamMenuLayout lPick = DrawStreamMenu(c, font, st, tel, nullptr, 5550);
        Expect(!lPick.pickerModalRect.empty() && lPick.pickerOptionRects.size() == 2,
               "El menu de seleccion de TouchpadMode debe dibujar 2 opciones dentro del panel");
        StreamMenuMoveVertical(st, 1);
        const StreamMenuCommand commitPick = StreamMenuActivate(st);
        Expect(!st.pickerOpen && commitPick.kind == StreamMenuCommandKind::SetTouchpadMode &&
               commitPick.value == static_cast<int>(TouchpadMode::Mouse),
               "Confirmar segunda opcion en picker debe emitir SetTouchpadMode=Mouse y cerrar");
        // Cancelar picker con Circulo sin cerrar el menu lateral
        st.selectedItem = 3; // Zona muerta
        (void)StreamMenuActivate(st);
        Expect(st.pickerOpen, "Zona muerta debe abrir su menu de seleccion");
        Expect(StreamMenuCancel(st) && !st.pickerOpen, "StreamMenuCancel debe cerrar el picker");
        // Validar interaccion en Controles: item 2 = Vibracion DS4, item 3 = Zona muerta sticks
        st.selectedItem = 2;
        const StreamMenuCommand cmdRumble = StreamMenuMoveHorizontal(st, 1);
        Expect(cmdRumble.kind == StreamMenuCommandKind::ToggleRumble,
               "Ajuste horizontal en Vibracion DS4 debe emitir ToggleRumble");
        st.selectedItem = 3;
        const StreamMenuCommand cmdDz = StreamMenuMoveHorizontal(st, -1);
        Expect(cmdDz.kind == StreamMenuCommandKind::AdjustStickDeadzone && cmdDz.direction == -1,
               "Ajuste horizontal en Zona muerta debe emitir AdjustStickDeadzone");
        StreamMenuSwitchTab(st, 1);
        Expect(st.activeTab == StreamMenuTab::Shortcuts, "Tercera pestana del menu lateral debe ser Atajos");
        const StreamMenuLayout lSh = DrawStreamMenu(c, font, st, tel, nullptr, 6000);
        Expect(lSh.itemRects.size() == 2, "DrawStreamMenu Atajos debe dibujar 2 atajos (Steam y Ubisoft)");
        const StreamMenuCommand cmdSteamOv = StreamMenuActivate(st);
        Expect(cmdSteamOv.kind == StreamMenuCommandKind::TriggerSteamOverlay,
               "Primer atajo de la pestana Atajos debe disparar Overlay de Steam (Shift + Tab)");
        StreamMenuMoveVertical(st, 1);
        const StreamMenuCommand cmdUbiShiftF2 = StreamMenuActivate(st);
        Expect(cmdUbiShiftF2.kind == StreamMenuCommandKind::TriggerUbisoftShiftF2,
               "Segundo atajo debe disparar Overlay Ubisoft Connect (Shift + F2)");
    }
}

static void TestV124ViewsAndControls() {
    using namespace p4n::ui;
    FontRenderer font;
    UiImageCache cache;
    cache.SetTargetSizes(236, 334, 1808, 360);
    cache.SetStoreCoverTargetSize(236, 226);

    // 1. Ranura StoreCover separada de Cover para copia 1:1 en Tienda
    RgbaImage img{}; img.width = 4; img.height = 4; img.pixels.assign(4u * 4u * 4u, 220u);
    cache.InjectForTest("https://example.invalid/store_1", ImageSlotKind::StoreCover, img);
    Expect(cache.RequestStoreCover("https://example.invalid/store_1") != nullptr,
           "RequestStoreCover debe recuperar la textura pre-escalada de Tienda");
    Expect(cache.RequestCover("https://example.invalid/store_1") == nullptr,
           "StoreCover no debe colisionar con la ranura Cover de Biblioteca");

    // 2. Iconos de mando/teclado en carátulas de Biblioteca y Tienda
    std::vector<LibraryGameItem> lgames(2);
    lgames[0].catalogIndex = 0; lgames[0].title = "Game Pad + KB"; lgames[0].store = "STEAM";
    lgames[0].supportedControls = kUiControlGamepad | kUiControlKeyboardMouse;
    lgames[1].catalogIndex = 1; lgames[1].title = "Game No Meta"; lgames[1].store = "EPIC";
    lgames[1].supportedControls = 0;
    LibraryViewState lst{}; lst.signedIn = true; lst.appVersion = "1.24";

    AboutViewState aboutSt{};
    aboutSt.signedIn = true; aboutSt.userName = "Joan"; aboutSt.appVersion = "1.24";
    aboutSt.titleId = "JOAN00001"; aboutSt.dataPath = "/data/p4ncloud";

    AccountViewState accSignedIn{};
    accSignedIn.authState = 3; accSignedIn.userName = "Joan"; accSignedIn.userEmail = "joan@example.com";
    accSignedIn.membershipTier = "Performance"; accSignedIn.linkedSummary = "28 juegos en tu biblioteca";
    accSignedIn.regionLabel = "US Florida | 45 ms"; accSignedIn.rememberLogin = true; accSignedIn.appVersion = "1.24";

    AccountViewState accQr{};
    accQr.authState = 2; accQr.qrVerificationUri = "https://nvidia.com/login"; accQr.qrUserCode = "ABCD-1234";
    accQr.appVersion = "1.24";

    auto testQr = [](const std::string&, QrMatrix& out) -> bool {
        out.size = 25; out.modules.assign(25u * 25u, 0u);
        for (int i = 0; i < 625; ++i) out.modules[static_cast<size_t>(i)] = static_cast<uint8_t>(i & 1);
        return true;
    };

    for (auto res : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
        Canvas c(res.first, res.second);
        (void)DrawLibraryView(c, font, lst, lgames, lgames, &cache, nullptr, 4000);
        const AboutLayout aLay = DrawAboutView(c, font, aboutSt, nullptr);
        Expect(!aLay.leftCardRect.empty() && !aLay.rightCardRect.empty() && aLay.footerRect.bottom() == res.second,
               "DrawAboutView (sin QR) debe renderizar limpiamente en 1080p y 720p");
        const AccountLayout pIn = DrawAccountView(c, font, accSignedIn, nullptr, testQr, 4100);
        Expect(!pIn.mainCardRect.empty() && pIn.primaryBtnRect.bottom() < pIn.footerRect.y,
               "DrawAccountView conectado debe caber limpiamente en 1080p y 720p");
        const AccountLayout pQr = DrawAccountView(c, font, accQr, nullptr, testQr, 4200);
        Expect(!pQr.mainCardRect.empty() && pQr.rememberRowRect.bottom() < pQr.primaryBtnRect.y,
               "DrawAccountView en modo QR debe caber limpiamente en 1080p y 720p");
    }

    Expect(AboutActivate(aboutSt).kind == AboutCommandKind::BackToLibrary,
           "AboutActivate debe regresar a Biblioteca");
    AccountMoveVertical(accSignedIn, -1);
    Expect(accSignedIn.focusZone == AccountFocusZone::RememberRow,
           "Subir desde botones de Perfil debe enfocar Mantener sesion iniciada");
    Expect(AccountActivate(accSignedIn).kind == AccountCommandKind::ToggleRemember,
           "Activar fila Mantener sesion en Perfil debe emitir ToggleRemember");
}


static void TestV125DetailHudAndThumbCache() {
    using namespace p4n::ui;
    FontRenderer font;
    UiImageCache cache;

    // 1. Miniatura RGB565 persistente en disco (.t565)
    {
        const std::string tmpDir = "build/tmp_t565_test";
        std::error_code ec;
        std::filesystem::remove_all(tmpDir, ec);
        std::filesystem::create_directories(tmpDir, ec);
        RgbaImage src{};
        src.width = 48; src.height = 64;
        src.pixels.resize(48u * 64u * 4u);
        for (size_t i = 0; i < 48u * 64u; ++i) {
            src.pixels[i * 4 + 0] = static_cast<uint8_t>((i * 5) & 0xF8);
            src.pixels[i * 4 + 1] = static_cast<uint8_t>((i * 9) & 0xFC);
            src.pixels[i * 4 + 2] = static_cast<uint8_t>((i * 13) & 0xF8);
            src.pixels[i * 4 + 3] = 255u;
        }
        const std::string tp = UiImageCache::ThumbPathFor(tmpDir, "https://cdn.example/boxart.jpg", ImageSlotKind::Cover);
        Expect(UiImageCache::SaveRgb565Thumb(tmpDir, tp, src), "SaveRgb565Thumb debe guardar .t565");
        RgbaImage dst{};
        Expect(UiImageCache::LoadRgb565Thumb(tp, 48, 64, dst) && dst.valid(), "LoadRgb565Thumb debe recargar exactamente");
        Expect(!UiImageCache::LoadRgb565Thumb(tp, 64, 64, dst), "LoadRgb565Thumb debe rechazar tamano distinto");
        std::filesystem::remove_all(tmpDir, ec);
    }

    // 2. Vista dedicada de detalle del juego (page 10) + QR modal
    {
        auto testQr = [](const std::string&, QrMatrix& out) -> bool {
            out.size = 25; out.modules.assign(25u * 25u, 0u);
            for (int i = 0; i < 625; ++i) out.modules[static_cast<size_t>(i)] = static_cast<uint8_t>(i & 1);
            return true;
        };
        GameDetailState gd{};
        gd.signedIn = true;
        gd.catalogIndex = 7;
        gd.fromStore = true;
        gd.title = "Cyberpunk 2077";
        gd.publisher = "CD PROJEKT RED";
        gd.store = "STEAM";
        gd.genresText = "RPG, Accion";
        gd.availableStores = {"STEAM", "EPIC", "GOG"};
        gd.linked = false;
        gd.isFreeToPlay = false;
        gd.hasLaunchId = true;
        gd.supportedControls = kUiControlGamepad | kUiControlKeyboardMouse;

        // Juego de pago no poseido: abre modal QR multi-tienda y NO permite lanzar/hacer cola
        const GameDetailCommand c1 = GameDetailActivate(gd);
        Expect(c1.kind == GameDetailCommandKind::None && gd.qrModalOpen,
               "Activar juego de pago no poseido en GameDetail abre el modal de tiendas/QR");
        (void)GameDetailMoveHorizontal(gd, 1);
        Expect(gd.selectedStoreIndex == 1 && GameDetailActiveStore(gd) == "EPIC",
               "Derecha en modal QR multi-tienda cambia a la siguiente tienda disponible");
        for (auto res : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
            Canvas c(res.first, res.second);
            const GameDetailLayout lay = DrawGameDetailView(c, font, gd, &cache, nullptr, testQr, 5000);
            Expect(!lay.primaryBtnRect.empty() && !lay.qrModalRect.empty() && lay.qrLaunchBtnRect.empty() &&
                       lay.storeChipRects.size() == 3u && lay.qrModalRect.bottom() < res.second,
                   "GameDetail muestra todas las tiendas y bloquea el boton de cola en juegos no poseidos");
        }
        const GameDetailCommand qrConfirm = GameDetailActivate(gd);
        Expect(qrConfirm.kind == GameDetailCommandKind::None && !gd.qrModalOpen,
               "Confirmar en modal QR de juego no poseido NO lanza cola, solo cierra modal");
        Expect(GameDetailCancel(gd).kind == GameDetailCommandKind::Back,
               "GameDetailCancel vuelve a la pantalla anterior");

        // Juego Free-to-Play no reclamado: emite ClaimFreeGame directamente desde la app
        gd.isFreeToPlay = true;
        gd.selectedAction = 0;
        const GameDetailCommand cClaim = GameDetailActivate(gd);
        Expect(cClaim.kind == GameDetailCommandKind::ClaimFreeGame && cClaim.selectedStore == "EPIC",
               "Activar juego Free-to-Play no reclamado debe emitir ClaimFreeGame con la tienda seleccionada");

        // Una vez reclamado/vinculado lanza directamente
        gd.linked = true;
        gd.selectedAction = 0;
        const GameDetailCommand cLaunch = GameDetailActivate(gd);
        Expect(cLaunch.kind == GameDetailCommandKind::LaunchGame && cLaunch.catalogIndex == 7,
               "Juego vinculado en GameDetail lanza directamente");

        // Tira inferior de capturas y visor Lightbox en GameDetail
        gd.description = "Descripcion oficial de prueba desde GeForce NOW.";
        gd.screenshotUrls = {
            "https://example.invalid/s1.jpg", "https://example.invalid/s2.jpg",
            "https://example.invalid/s3.jpg", "https://example.invalid/s4.jpg",
            "https://example.invalid/s5.jpg", "https://example.invalid/s6.jpg"
        };
        RgbaImage shotImg{}; shotImg.width = 16; shotImg.height = 9; shotImg.pixels.assign(16u * 9u * 4u, 180u);
        cache.InjectForTest("https://example.invalid/s1.jpg", ImageSlotKind::Screenshot, shotImg);
        Expect(cache.RequestScreenshot("https://example.invalid/s1.jpg") != nullptr,
               "RequestScreenshot debe recuperar captura cacheada");

        (void)GameDetailMoveVertical(gd, 1);
        Expect(gd.focusRow == 1 && gd.selectedScreenshot == 0,
               "Abajo en GameDetail mueve el foco a la tira de capturas");
        for (int i = 0; i < 5; ++i) (void)GameDetailMoveHorizontal(gd, 1);
        Expect(gd.selectedScreenshot == 5 && gd.screenshotScroll == 2,
               "Derecha en tira de capturas avanza y desplaza screenshotScroll");

        const GameDetailCommand openShot = GameDetailActivate(gd);
        Expect(openShot.kind == GameDetailCommandKind::None && gd.screenshotModalOpen,
               "Activar captura en GameDetail abre el visor ampliado");
        for (auto res : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
            Canvas c(res.first, res.second);
            const GameDetailLayout lay = DrawGameDetailView(c, font, gd, &cache, nullptr, testQr, 5200);
            Expect(lay.screenshotRects.size() == 4u &&
                       lay.primaryBtnRect.bottom() < lay.screenshotRects[0].y &&
                       lay.screenshotRects[0].bottom() < lay.footerRect.y &&
                       !lay.screenshotModalRect.empty() && lay.screenshotModalRect.bottom() < res.second,
                   "Tira de capturas y visor Lightbox deben encajar sin solapes en 1080p y 720p");
        }
        const GameDetailCommand closeShot = GameDetailCancel(gd);
        Expect(closeShot.kind == GameDetailCommandKind::None && !gd.screenshotModalOpen,
               "GameDetailCancel cierra el visor Lightbox antes de salir");
        (void)GameDetailMoveVertical(gd, -1);
        Expect(gd.focusRow == 0, "Arriba desde capturas devuelve el foco a los botones principales");
    }

    // 3. HUD flotante moderno (ui_stats_hud) en 1080p y 720p
    {
        StatsHudData hd{};
        hd.streamFps = 60;
        hd.nvidiaFps = 60;
        hd.packetLossPct10 = 4;
        hd.packetLossCount = 2;
        hd.droppedFps = 0;
        hd.totalDroppedFrames = 3;
        hd.rttMs = 21;
        hd.bitrateKbps = 34200;
        hd.resW = 1920;
        hd.resH = 1080;
        hd.serverRegion = "US Florida · NP-MIA-02";
        for (auto res : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
            int hw = 0, hh = 0, ox = 0, oy = 0;
            ComputeStatsHudDimensions(res.first, res.second, hw, hh, ox, oy);
            Expect(hw > 0 && hh > 0 && ox + hw <= res.first && oy + hh <= res.second,
                   "ComputeStatsHudDimensions debe caber en 1080p y 720p");
            Canvas c(hw, hh);
            DrawStatsHud(c, font, hd);
            Expect(!c.Empty(), "DrawStatsHud debe rellenar el lienzo");
        }
    }
}


static void TestVirtualKeyboardV1268() {
    using namespace p4n::ui;
    FontRenderer font;

    VirtualKeyboardState vk{};
    ResetVirtualKeyboardState(vk, 0);  // Espanol
    Expect(vk.open && vk.language == 0 && !vk.symbolsLayer, "ResetVirtualKeyboardState ES debe abrir en QWERTY");
    Expect(VirtualKeyboardRowCount() == 5, "Teclado virtual debe tener 5 filas");

    // Dimensiones validas en 1080p y 720p y renderizado ES / EN / Simbolos
    for (auto fb : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
        int kw = 0, kh = 0, ox = 0, oy = 0;
        ComputeVirtualKeyboardDimensions(fb.first, fb.second, kw, kh, ox, oy);
        Expect(kw > 0 && kh > 0 && (kw % 4) == 0 && ox >= 0 && oy >= 0 &&
               ox + kw <= fb.first && oy + kh <= fb.second,
               "ComputeVirtualKeyboardDimensions debe encajar en la franja inferior con ancho multiplo de 4");
        Canvas c(kw, kh);
        vk.language = 0; vk.symbolsLayer = false;
        const VirtualKeyboardLayout lEs = DrawVirtualKeyboard(c, font, vk, 1000);
        Expect(lEs.keyRects.size() >= 50, "Capa QWERTY ES debe renderizar todas las teclas");
        vk.language = 1; vk.symbolsLayer = true;
        const VirtualKeyboardLayout lSym = DrawVirtualKeyboard(c, font, vk, 1100);
        Expect(lSym.keyRects.size() >= 50, "Capa Simbolos/F1-F12 EN debe renderizar todas las teclas");
    }

    // Probar Shift adherente + tecla alfabetica (A -> Shift+A y auto-liberacion de Shift)
    ResetVirtualKeyboardState(vk, 0);
    VirtualKeyboardToggleShift(vk);
    Expect(vk.shiftOnce, "ToggleShift debe activar shiftOnce");
    vk.cursorRow = 2; vk.cursorCol = 1;  // tecla 'a'/'A'
    const VirtualKeyEvent evA = VirtualKeyboardActivateFocused(vk);
    Expect(evA.action == VirtualKeyAction::SendKey && evA.keycode == 'A' &&
           evA.scancode == 0x1eu && (evA.modifiers & 0x0001u) != 0 && !vk.shiftOnce,
           "Shift+A debe emitir VK='A', scan=0x1e, Shift y auto-soltar shiftOnce");

    // Probar Ctrl+C
    vk.cursorRow = 4; vk.cursorCol = 0;  // Ctrl
    const VirtualKeyEvent evCtrl = VirtualKeyboardActivateFocused(vk);
    Expect(evCtrl.action == VirtualKeyAction::ToggleCtrl && vk.ctrlHeld, "Pulsar Ctrl debe activar ctrlHeld");
    vk.cursorRow = 3; vk.cursorCol = 3;  // 'c'
    const VirtualKeyEvent evCtrlC = VirtualKeyboardActivateFocused(vk);
    Expect(evCtrlC.action == VirtualKeyAction::SendKey && evCtrlC.keycode == 'C' &&
           (evCtrlC.modifiers & 0x0002u) != 0 && !vk.ctrlHeld,
           "Ctrl+C debe emitir VK='C' con modificador Ctrl y liberar ctrlHeld");

    // Probar capa de simbolos (F2 en row=0, col=2)
    VirtualKeyboardToggleSymbols(vk);
    Expect(vk.symbolsLayer, "ToggleSymbols debe activar la capa Simbolos/F1-F12");
    vk.cursorRow = 0; vk.cursorCol = 2;
    const VirtualKeyEvent evF2 = VirtualKeyboardActivateFocused(vk);
    Expect(evF2.action == VirtualKeyAction::SendKey && evF2.keycode == 0x71u && evF2.scancode == 0x3cu,
           "Tecla F2 en capa Simbolos debe emitir VK=0x71, scan=0x3c");

    // Probar atajos rapidos DS4 (Backspace, Space, Enter)
    const VirtualKeyEvent evBs = VirtualKeyboardQuickBackspace(vk);
    const VirtualKeyEvent evSp = VirtualKeyboardQuickSpace(vk);
    const VirtualKeyEvent evEn = VirtualKeyboardQuickEnter(vk);
    Expect(evBs.keycode == 0x08u && evSp.keycode == 0x20u && evEn.keycode == 0x0du,
           "Atajos rapidos de teclado virtual (Bksp/Space/Enter) deben emitir codigos reales");

    // Probar tecla Cerrar (row=4, ultima columna)
    vk.cursorRow = 4; vk.cursorCol = VirtualKeyboardColCount(vk, 4) - 1;
    const VirtualKeyEvent evClose = VirtualKeyboardActivateFocused(vk);
    Expect(evClose.action == VirtualKeyAction::Close, "Ultima tecla de fila 4 debe emitir Close");
}


static void TestGyroAimAndSettingsV1269() {
    using namespace p4n::gyro;
    using namespace p4n::ui;

    Expect(IsGyroButtonHeld(GyroButtonId::L2, 0u, 45u, 0u), "L2 analogico >= 30 debe activar giroscopio");
    Expect(!IsGyroButtonHeld(GyroButtonId::L2, 0u, 10u, 0u), "L2 en reposo no debe activar giroscopio");
    Expect(IsGyroButtonHeld(GyroButtonId::R1, 0x0800u, 0u, 0u), "R1 digital debe activar giroscopio");
    GyroButtonId cap = GyroButtonId::L2;
    Expect(DetectPressedGyroButton(0x0400u, 0u, 0u, cap) && cap == GyroButtonId::L1,
           "Modo escucha debe capturar L1");
    Expect(!DetectPressedGyroButton(0x2000u, 0u, 0u, cap),
           "Circulo debe quedar reservado para cancelar, no para asignar");

    GyroConfig cfg{};
    cfg.enabled = true;
    cfg.outputMode = GyroOutputMode::RightStick;
    cfg.sensitivityPct = 100;
    cfg.accelMode = GyroAccelMode::Low;
    cfg.axisMode = GyroAxisMode::Combined;

    GyroCalibrator cal{};
    cal.Start(1000u, 1500u, 350u);
    // Pico al pulsar/soltar X dentro de los primeros 350 ms debe ignorarse
    (void)cal.Update(1100u, 2.50f, -1.80f, 0.90f, cfg);
    for (int i = 0; i < 60; ++i) {
        (void)cal.Update(1360u + static_cast<uint32_t>(i * 25), 0.02f, -0.03f, 0.01f, cfg);
    }
    const bool calDone = cal.Update(2900u, 0.02f, -0.03f, 0.01f, cfg);
    Expect(calDone && cal.lastResult == 1, "Calibracion estable (ignorando pico de 350 ms al soltar X) debe completarse con exito");
    Expect(std::abs(cfg.biasX - 0.02f) < 0.002f && std::abs(cfg.biasY - (-0.03f)) < 0.002f,
           "Calibracion debe medir el sesgo exacto de biasX y biasY");
    Expect(DecodeGyroBiasMrad10(EncodeGyroBiasMrad10(cfg.biasY)) < -0.029f,
           "Codificacion entera de sesgo para settings.cfg debe preservar precision");

    GyroFilterState flt{};
    const float flatAccel[3] = {0.0f, 1.0f, 0.0f};
    const float tiltedAccel[3] = {0.0f, 0.866f, 0.5f};
    const GyroOutput restOut = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY, cfg.biasZ, 0.008f, true, 0.0f, 0.0f, flatAccel);
    Expect(restOut.active && restOut.outRx == 0.0f && restOut.outRy == 0.0f,
           "En reposo compensado con bias el giroscopio no debe mover la mira");
    const GyroOutput turnRight = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 0.60f, cfg.biasZ, 0.008f, true, 0.10f, 0.0f, tiltedAccel);
    Expect(turnRight.active && turnRight.outRx > 0.25f && turnRight.outRx <= 1.0f,
           "Girar a la derecha (-vel.y) en Player-Space debe sumar desplazamiento fluido al stick derecho");
    // Pausa momentanea al mover el joystick derecho (> 0.12): pasa el pulgar puro sin salto de camara
    const GyroOutput withThumb = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 0.80f, cfg.biasZ, 0.008f, true, 0.45f, 0.0f, tiltedAccel);
    Expect(!withThumb.active && withThumb.pausedByManualInput &&
               std::abs(withThumb.outRx - 0.45f) < 0.001f && withThumb.gyroX == 0.0f,
           "Mover el joystick derecho debe pausar momentaneamente el giroscopio dejando pasar el pulgar puro");
    // Durante el cooldown (~120 ms) tras soltar el stick, el giroscopio sigue pausado sin acumular salto
    for (int i = 0; i < 15; ++i) {
        const GyroOutput cd = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 0.80f, cfg.biasZ, 0.008f, true, 0.0f, 0.0f, tiltedAccel);
        Expect(!cd.active && cd.pausedByManualInput && cd.outRx == 0.0f,
               "Durante los ~120 ms de cooldown tras soltar stick el giroscopio debe permanecer en pausa");
    }
    // Tras el cooldown, reentrada suave en rampa (~60 ms) sin salto brusco
    const GyroOutput rampStart = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 0.80f, cfg.biasZ, 0.008f, true, 0.0f, 0.0f, tiltedAccel);
    GyroOutput rampFull{};
    for (int i = 0; i < 9; ++i) {
        rampFull = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 0.80f, cfg.biasZ, 0.008f, true, 0.0f, 0.0f, tiltedAccel);
    }
    Expect(rampStart.active && !rampStart.pausedByManualInput && rampFull.active && rampFull.outRx > rampStart.outRx,
           "Tras el cooldown el giroscopio debe reanudar suavemente en rampa (~60 ms) sin salto brusco");

    const GyroOutput released = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 1.0f, cfg.biasZ, 0.008f, false, 0.15f, -0.20f, tiltedAccel);
    Expect(!released.active && !released.pausedByManualInput &&
               std::abs(released.outRx - 0.15f) < 0.001f && std::abs(released.outRy - (-0.20f)) < 0.001f,
           "Al soltar el boton mantener el stick fisico debe pasar intacto");

    cfg.outputMode = GyroOutputMode::Mouse;
    flt.Reset();
    const GyroOutput mouseOut = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 1.2f, cfg.biasZ, 0.016f, true, 0.0f, 0.0f);
    Expect(mouseOut.active && mouseOut.mouseDx > 0 && mouseOut.mouseDy == 0,
           "Modo Raton 1:1 debe generar mouseDx positivo al girar a la derecha");
    // Pausa momentanea al mover un raton externo (USB o touchpad) + cooldown ~120 ms + rampa suave
    const GyroOutput mousePaused = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 1.2f, cfg.biasZ, 0.016f, true, 0.0f, 0.0f, nullptr, true);
    Expect(!mousePaused.active && mousePaused.pausedByManualInput && mousePaused.mouseDx == 0 && mousePaused.mouseDy == 0,
           "Mover el raton externo debe pausar momentaneamente la salida de giroscopio");
    for (int i = 0; i < 8; ++i) {
        const GyroOutput mcd = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 1.2f, cfg.biasZ, 0.016f, true, 0.0f, 0.0f, nullptr, false);
        Expect(!mcd.active && mcd.pausedByManualInput && mcd.mouseDx == 0,
               "El cooldown de ~120 ms tras mover raton debe suprimir deltas del giroscopio");
    }
    GyroOutput mouseResumed{};
    for (int i = 0; i < 5; ++i) {
        mouseResumed = ProcessGyroSample(cfg, flt, cfg.biasX, cfg.biasY - 1.2f, cfg.biasZ, 0.016f, true, 0.0f, 0.0f, nullptr, false);
    }
    Expect(mouseResumed.active && !mouseResumed.pausedByManualInput && mouseResumed.mouseDx > 0,
           "Tras finalizar el cooldown del raton, el giroscopio debe retomar suavemente");

    FontRenderer font;
    SettingsViewState st{};
    st.language = 0;
    st.activeBlock = SettingsBlock::Gyro;
    st.focusZone = SettingsFocusZone::Items;
    st.selectedItem = 1;
    const SettingsCommand listenCmd = SettingsActivate(st, 0);
    Expect(listenCmd.kind == SettingsCommandKind::StartGyroButtonListen,
           "Activar Boton de activacion en Configuracion debe iniciar modo escucha");
    st.selectedItem = 6;
    const SettingsCommand calCmd = SettingsActivate(st, 0);
    Expect(calCmd.kind == SettingsCommandKind::StartGyroCalibration,
           "Activar Calibrar giroscopio debe iniciar la rutina de calibracion");

    SettingsValues vals{};
    vals.gyroEnabled = true;
    vals.gyroCalibrating = true;
    vals.gyroCalibProgressPct = 65;
    vals.gyroLiveMotionPct = 12;
    std::vector<SettingsRegionEntry> emptyRegs;
    for (auto fb : std::array<std::pair<int,int>, 2>{{{1920, 1080}, {1280, 720}}}) {
        Canvas c(fb.first, fb.second);
        const SettingsLayout lay = DrawSettingsView(c, font, st, vals, emptyRegs, nullptr, 4000);
        Expect(lay.itemRects.size() == 7, "Bloque Giroscopio debe renderizar las 7 filas");
        Expect(lay.blockRects.back().bottom() <= lay.saveBtnRect.y,
               "Los 5 bloques de Configuracion deben caber sin pisar el boton Guardar");
        Expect(lay.itemRects.back().bottom() <= lay.contentRect.bottom(),
               "Las 7 filas de Giroscopio deben caber dentro del panel derecho");
    }
}

static void TestCanvasSimdOptimizations() {
    // 1. Verificar que FillRect (SSE2 + Div255Round) coincide bit a bit con (src*a + dst*(255-a) + 127)/255
    const std::array<uint8_t, 5> alphas = {1u, 64u, 128u, 175u, 254u};
    for (uint8_t a : alphas) {
        Canvas c(19, 3);
        const Rgba base{31, 97, 211, 255};
        c.Clear(base);
        const Rgba fg{203, 55, 19, a};
        c.FillRect(Rect{1, 1, 15, 1}, fg);
        const auto ref = [](uint8_t s, uint8_t d, uint8_t al) -> uint8_t {
            return static_cast<uint8_t>((static_cast<uint32_t>(s) * al + static_cast<uint32_t>(d) * (255u - al) + 127u) / 255u);
        };
        const uint8_t expR = ref(fg.r, base.r, a);
        const uint8_t expG = ref(fg.g, base.g, a);
        const uint8_t expB = ref(fg.b, base.b, a);
        bool match = true;
        for (int x = 1; x < 16; ++x) {
            const uint8_t* px = c.Data() + (1u * 19u + static_cast<size_t>(x)) * 4u;
            if (px[0] != expR || px[1] != expG || px[2] != expB || px[3] != 255u) {
                match = false;
                break;
            }
        }
        Expect(match, "FillRect SSE2 alpha blending debe coincidir exactamente con referencia /255");
    }

    // 2. Verificar BlitAlphaMask con recorte y CopyToBgraPitch SSE2 (ancho > 4 + cola impar)
    Canvas c(17, 6);
    c.Clear(Rgba{10, 20, 30, 255});
    const uint8_t mask[4 * 4] = {
        255, 255, 255, 255,
        255, 128,   0, 255,
        255, 255, 255, 255,
        255, 255, 255, 255
    };
    c.PushClip(Rect{2, 1, 2, 2});
    c.BlitAlphaMask(1, 0, 4, 4, mask, 4, Rgba{200, 100, 50, 255});
    c.PopClip();
    const uint8_t* outClip = c.Data() + (0u * 17u + 1u) * 4u;
    const uint8_t* inClip  = c.Data() + (1u * 17u + 2u) * 4u;
    Expect(outClip[0] == 10 && outClip[1] == 20 && outClip[2] == 30,
           "BlitAlphaMask no debe escribir fuera de CurrentClip");
    Expect(inClip[0] > 100 && inClip[3] == 255,
           "BlitAlphaMask debe mezclar correctamente dentro de CurrentClip");

    std::vector<uint8_t> bgra(17u * 6u * 4u, 0u);
    c.CopyToBgraPitch(bgra.data(), 17, 6, 17 * 4);
    const uint8_t* p0 = bgra.data();
    Expect(p0[0] == 30 && p0[1] == 20 && p0[2] == 10 && p0[3] == 255,
           "CopyToBgraPitch SSE2 debe rotar R<->B manteniendo G y A");
}

static void TestReleaseUpdateTagCompare() {
    Expect(p4n::ui::IsNewerReleaseTag("v1.29", "1.28"), "v1.29 > 1.28");
    Expect(p4n::ui::IsNewerReleaseTag("1.28.1", "1.28"), "1.28.1 > 1.28");
    Expect(!p4n::ui::IsNewerReleaseTag("v1.28", "1.28"), "v1.28 == 1.28");
    Expect(!p4n::ui::IsNewerReleaseTag("v1.27.1", "1.28"), "v1.27.1 < 1.28");
    Expect(!p4n::ui::IsNewerReleaseTag("", "1.28"), "empty tag is not newer");
}

static void TestMembershipTierGating() {
    Expect(p4n::ui::MembershipTierRank("") == 0, "empty tier is free");
    Expect(p4n::ui::MembershipTierRank("FREE") == 0, "FREE is rank 0");
    Expect(p4n::ui::MembershipTierRank("PERFORMANCE") == 1, "PERFORMANCE is rank 1");
    Expect(p4n::ui::MembershipTierRank("PRIORITY") == 1, "PRIORITY is rank 1");
    Expect(p4n::ui::MembershipTierRank("Premium") == 1, "Premium is rank 1");
    Expect(p4n::ui::MembershipTierRank("ULTIMATE") == 2, "ULTIMATE is rank 2");
    Expect(std::string(p4n::ui::RequiredTierBadgeText("FREE")).empty(), "FREE has no badge");
    Expect(std::string(p4n::ui::RequiredTierBadgeText("Premium")) == "PREMIUM", "Premium badge");
    Expect(std::string(p4n::ui::RequiredTierBadgeText("PERFORMANCE")) == "PREMIUM", "PERFORMANCE badge");
    Expect(std::string(p4n::ui::RequiredTierBadgeText("ULTIMATE")) == "ULTIMATE", "ULTIMATE badge");
    Expect(p4n::ui::GameRequiresTierUpgrade("Premium", "FREE"), "FREE blocked on Premium");
    Expect(p4n::ui::GameRequiresTierUpgrade("PERFORMANCE", "FREE"), "FREE blocked on PERFORMANCE");
    Expect(p4n::ui::GameRequiresTierUpgrade("ULTIMATE", "PERFORMANCE"), "PERFORMANCE blocked on ULTIMATE");
    Expect(!p4n::ui::GameRequiresTierUpgrade("PERFORMANCE", "PERFORMANCE"), "PERFORMANCE allowed");
    Expect(!p4n::ui::GameRequiresTierUpgrade("PERFORMANCE", "ULTIMATE"), "ULTIMATE allowed on PERFORMANCE");
    Expect(!p4n::ui::GameRequiresTierUpgrade("FREE", "FREE"), "FREE allowed on FREE");
}

int main() {
    TestCanvasPrimitivesAndClip();
    TestCanvasSimdOptimizations();
    TestCoverPreScaleFixedPoint();
    TestStoreAndSearchViewsV120();
    TestSettingsAndProfileViewsV121();
    TestStreamMenuV122();
    TestImageCoverFastPathAndCanaries();
    TestImageCacheLruAndClear();
    TestLibraryNavigationAndLaunchOverlay();
    TestV124ViewsAndControls();
    TestV125DetailHudAndThumbCache();
    TestVirtualKeyboardV1268();
    TestGyroAimAndSettingsV1269();
    TestReleaseUpdateTagCompare();
    TestMembershipTierGating();
    if (g_failures > 0) {
        std::fprintf(stderr, "ui_canvas_test: %d fallo(s)\n", g_failures);
        return 1;
    }
    return 0;
}

