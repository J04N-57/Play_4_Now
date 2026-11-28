/* SPDX-License-Identifier: GPL-3.0-only */
#include "src/ps4/ui/ui_canvas.hpp"
#include "src/ps4/ui/ui_font.hpp"
#include "src/ps4/ui/ui_image_cache.hpp"
#include "src/ps4/ui/ui_image_decode.hpp"
#include "src/ps4/ui/ui_launch_overlay.hpp"
#include "src/ps4/ui/ui_library_view.hpp"
#include "src/ps4/ui/ui_store_view.hpp"
#include "src/ps4/ui/ui_profile_menu.hpp"
#include "src/ps4/ui/ui_search_view.hpp"
#include "src/ps4/ui/ui_settings_view.hpp"
#include "src/ps4/ui/ui_stream_menu.hpp"
#include "src/ps4/ui/ui_about_view.hpp"
#include "src/ps4/ui/ui_account_view.hpp"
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

    for (int i = 0; i < 40; ++i) {
        cache.InjectForTest("https://example.invalid/cover_" + std::to_string(i), ImageSlotKind::Cover, sample);
    }
    // El limite LRU de portadas es 32: la primera debe haberse desalojado y la ultima debe existir
    Expect(cache.RequestCover("https://example.invalid/cover_0") == nullptr,
           "UiImageCache LRU debe desalojar portadas mas antiguas por encima de 32");
    Expect(cache.RequestCover("https://example.invalid/cover_39") != nullptr,
           "UiImageCache LRU debe conservar portadas mas recientes");

    cache.InjectForTest("https://example.invalid/hero_1", ImageSlotKind::Hero, sample);
    Expect(cache.RequestHeroDebounced("https://example.invalid/hero_1", 1000, 150) != nullptr,
           "RequestHeroDebounced devuelve al instante si el banner ya esta en RAM");

    cache.ClearRamCache();
    Expect(cache.RequestCover("https://example.invalid/cover_39") == nullptr,
           "ClearRamCache debe vaciar toda la RAM antes del stream");
}

static void TestLibraryNavigationAndLaunchOverlay() {
    std::vector<LibraryGameItem> games;
    for (int i = 0; i < 12; ++i) {
        LibraryGameItem item{};
        item.catalogIndex = i * 3;
        item.title = "Juego de Prueba " + std::to_string(i + 1);
        item.description = "Descripcion breve de prueba para el banner dinamico.";
        item.store = (i % 2 == 0) ? "STEAM" : "EPIC";
        item.favorite = (i == 0 || i == 4);
        games.push_back(std::move(item));
    }

    LibraryViewState st{};
    st.signedIn = true;
    st.userName = "JugadorPS4";
    st.hasRecoverableSession = true;
    st.recoverableTitle = "Cyberpunk 2077";
    st.appVersion = "1.19";

    // Desplazamiento horizontal en tarjetas actualiza seleccion y scroll
    for (int i = 0; i < 9; ++i) {
        (void)LibraryMoveHorizontal(st, static_cast<int>(games.size()), 1);
    }
    Expect(st.selectedCard == 9, "LibraryMoveHorizontal debe avanzar al indice 9");
    Expect(st.scrollOffset == 3, "scrollOffset debe mantener visible la tarjeta 9 en ventana de 7");

    // Wrap-around a la izquierda desde 0 -> ultimo juego
    st.selectedCard = 0;
    st.scrollOffset = 0;
    (void)LibraryMoveHorizontal(st, static_cast<int>(games.size()), -1);
    Expect(st.selectedCard == 11, "LibraryMoveHorizontal izquierda desde 0 envuelve al ultimo juego");

    // Activar juego seleccionado devuelve su catalogIndex real
    const LibraryCommand launchCmd = LibraryActivate(st, games);
    Expect(launchCmd.kind == LibraryCommandKind::LaunchGame && launchCmd.catalogIndex == 33,
           "LibraryActivate debe lanzar el catalogIndex exacto del juego seleccionado");

    // Subir: Cards -> Filters -> TopBar
    (void)LibraryMoveVertical(st, static_cast<int>(games.size()), -1);
    Expect(st.focusZone == LibraryFocusZone::Filters, "Arriba desde Cards pasa a Filters");
    const LibraryCommand fCmd = LibraryMoveHorizontal(st, static_cast<int>(games.size()), 1);
    Expect(fCmd.kind == LibraryCommandKind::FilterChanged && st.activeFilter == LibraryFilter::Recent,
           "Derecha en Filters cambia filtro a Recent");

    (void)LibraryMoveVertical(st, static_cast<int>(games.size()), -1);
    Expect(st.focusZone == LibraryFocusZone::TopBar, "Arriba desde Filters pasa a TopBar");
    st.topBarSelection = static_cast<int>(UiTab::Profile);
    (void)LibraryActivate(st, games);
    Expect(st.profileMenuOpen && st.focusZone == LibraryFocusZone::ProfileMenu,
           "Activar Perfil en TopBar abre el menu desplegable");
    Expect(LibraryCancel(st) && !st.profileMenuOpen && st.focusZone == LibraryFocusZone::Cards,
           "LibraryCancel cierra el desplegable de Perfil y devuelve foco a Cards");

    // Render completo en 1080p y 720p + LaunchOverlay en los 3 estados
    FontRenderer font;
    UiImageCache cache;
    Canvas c1080(1920, 1080);
    const LibraryLayout lay = DrawLibraryView(c1080, font, st, games, &cache, nullptr, 1000);
    Expect(lay.visibleCardRects.size() == kLibraryVisibleCards,
           "DrawLibraryView debe mostrar exactamente kLibraryVisibleCards cuando hay >= 7 juegos");

    // Hit-test de clic sobre boton JUGAR del banner
    const LibraryCommand clickPlay = LibraryHandleClick(
        st, lay, games, lay.playButtonRect.x + 20, lay.playButtonRect.y + 20);
    Expect(clickPlay.kind == LibraryCommandKind::LaunchGame,
           "Clic en boton JUGAR del banner debe lanzar el juego seleccionado");

    // LaunchOverlay sobre Biblioteca en los 3 estados (preparando, listo, error)
    for (int lState = 1; lState <= 3; ++lState) {
        LaunchOverlayState lo{};
        lo.launchState = lState;
        lo.cloudStatus = (lState == 1) ? 1 : 2;
        lo.queuePosition = (lState == 1) ? 14 : 0;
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

    // Verificar render limpio a 720p con Perfil abierto
    st.profileMenuOpen = true;
    Canvas c720(1280, 720);
    const LibraryLayout lay720 = DrawLibraryView(c720, font, st, games, &cache, nullptr, 1500);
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
    Expect(st.selectedIndex == 1 + kStoreGridCols, "StoreMoveVertical abajo avanza exactamente 1 fila (+7)");
    (void)StoreMoveVertical(st, static_cast<int>(catalog.size()), 1);
    Expect(st.selectedIndex == 1 + kStoreGridCols * 2 && st.scrollRow == 1,
           "StoreMoveVertical a la fila 3 desplaza scrollRow=1");

    st.selectedIndex = 1;
    const StoreCommand actNonLinked = StoreActivate(st, catalog);
    Expect(actNonLinked.kind == StoreCommandKind::None && st.qrModalOpen && st.focusZone == StoreFocusZone::QrModal,
           "Activar juego no vinculado en Tienda abre el modal QR de compra");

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
    Expect(!sLay720.gridRect.empty() && !sLay720.searchPillRect.empty() && !sLay720.clearSearchRect.empty() && sLay720.footerRect.bottom() == 720,
           "Tienda con categoria Todos y busqueda integrada debe ajustarse limpiamente a 1280x720");

    SearchViewState sst{};
    sst.signedIn = true;
    sst.query = "Cyber";
    sst.appVersion = "1.20";
    sst.focusZone = SearchFocusZone::SearchBar;

    const SearchCommand openKbd = SearchActivate(sst, catalog);
    Expect(openKbd.kind == SearchCommandKind::OpenKeyboard,
           "Activar la barra de Busqueda solicita abrir el teclado nativo de PS4");

    (void)SearchMoveVertical(sst, static_cast<int>(catalog.size()), 1);
    Expect(sst.focusZone == SearchFocusZone::QuickFilters, "Abajo desde SearchBar pasa a QuickFilters");
    (void)SearchMoveVertical(sst, static_cast<int>(catalog.size()), 1);
    Expect(sst.focusZone == SearchFocusZone::ResultsGrid, "Abajo desde QuickFilters pasa a ResultsGrid");

    const SearchCommand launchOwned = SearchActivate(sst, catalog);
    Expect(launchOwned.kind == SearchCommandKind::LaunchGame && launchOwned.catalogIndex == 0,
           "Activar juego vinculado en Buscar lanza el juego directamente");

    const SearchLayout srLay = DrawSearchView(c1080, font, sst, catalog, &cache, nullptr, 2400);
    Expect(srLay.visibleCardRects.size() == static_cast<size_t>(kSearchGridCols * kSearchGridVisibleRows),
           "DrawSearchView debe mostrar 14 tarjetas (2x7) cuando hay >= 14 resultados");
    const SearchLayout srLay720 = DrawSearchView(c720, font, sst, catalog, &cache, nullptr, 2500);
    Expect(!srLay720.detailStripRect.empty() && srLay720.footerRect.bottom() == 720,
           "DrawSearchView debe caber limpiamente en 1280x720");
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

    // 1. Limite de tiempo de sesion automatico por plan y manual
    Expect(InferSessionLimitMinutes("FREE", true, SessionLimitPreset::Auto) == 60, "Plan Free debe estimar 60 min");
    Expect(InferSessionLimitMinutes("Performance", false, SessionLimitPreset::Auto) == 360, "Plan Performance debe estimar 360 min");
    Expect(InferSessionLimitMinutes("Ultimate", false, SessionLimitPreset::Auto) == 480, "Plan Ultimate debe estimar 480 min");
    Expect(InferSessionLimitMinutes("FREE", true, SessionLimitPreset::Hour2) == 120, "Preset manual 2h debe devolver 120 min");

    // 2. Pestana General tiene 8 acciones e incluye Finalizar sesion GFN con confirmacion
    const auto genItems = BuildStreamMenuTabItems(StreamMenuTab::General);
    Expect(genItems.size() == 8, "Pestana General del menu lateral debe tener 8 opciones");
    Expect(genItems.front() == StreamMenuItemId::ResumeGame, "Primera opcion debe ser Reanudar juego");
    Expect(genItems[6] == StreamMenuItemId::BackToCatalog, "Penultima opcion debe ser Volver al catalogo");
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
        st.selectedItem = 7;
        st.confirmEndSession = false;
        const StreamMenuCommand endFirst = StreamMenuActivate(st);
        Expect(endFirst.kind == StreamMenuCommandKind::None && st.confirmEndSession,
               "Primera pulsacion en Finalizar sesion debe pedir confirmacion");
        const StreamMenuLayout lGen = DrawStreamMenu(c, font, st, tel, nullptr, 5000);
        Expect(lGen.itemRects.size() == 8, "DrawStreamMenu General debe dibujar 8 opciones");
        Expect(lGen.itemRects.back().bottom() <= lGen.footerRect.y,
               "Las 8 filas de General deben caber sin pisar el pie del menu lateral");
        const StreamMenuCommand endSecond = StreamMenuActivate(st);
        Expect(endSecond.kind == StreamMenuCommandKind::EndSession && !st.confirmEndSession,
               "Segunda pulsacion en Finalizar sesion debe emitir EndSession");
        StreamMenuSwitchTab(st, 1);
        const StreamMenuLayout lCtl = DrawStreamMenu(c, font, st, tel, nullptr, 5500);
        Expect(lCtl.itemRects.size() == 4, "DrawStreamMenu Controles debe dibujar 4 opciones");
        StreamMenuSwitchTab(st, 1);
        Expect(st.activeTab == StreamMenuTab::Shortcuts, "Tercera pestana del menu lateral debe ser Atajos");
        const StreamMenuLayout lSh = DrawStreamMenu(c, font, st, tel, nullptr, 6000);
        Expect(lSh.itemRects.size() == 5, "DrawStreamMenu Atajos debe dibujar 5 atajos (Steam y Ubisoft)");
        const StreamMenuCommand cmdSteamKb = StreamMenuActivate(st);
        Expect(cmdSteamKb.kind == StreamMenuCommandKind::TriggerSteamKeyboard,
               "Primer atajo de la pestana Atajos debe disparar Teclado Steam (Guia + X)");
        StreamMenuMoveVertical(st, 1);
        StreamMenuMoveVertical(st, 1);
        StreamMenuMoveVertical(st, 1);
        const StreamMenuCommand cmdUbiAltF2 = StreamMenuActivate(st);
        Expect(cmdUbiAltF2.kind == StreamMenuCommandKind::TriggerUbisoftAltF2,
               "Cuarto atajo debe disparar Ubisoft Connect (Alt + F2)");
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
        (void)DrawLibraryView(c, font, lst, lgames, &cache, nullptr, 4000);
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

int main() {
    TestCanvasPrimitivesAndClip();
    TestCoverPreScaleFixedPoint();
    TestStoreAndSearchViewsV120();
    TestSettingsAndProfileViewsV121();
    TestStreamMenuV122();
    TestImageCoverFastPathAndCanaries();
    TestImageCacheLruAndClear();
    TestLibraryNavigationAndLaunchOverlay();
    TestV124ViewsAndControls();
    if (g_failures > 0) {
        std::fprintf(stderr, "ui_canvas_test: %d fallo(s)\n", g_failures);
        return 1;
    }
    return 0;
}
