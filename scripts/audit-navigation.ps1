# Auditoria de coherencia entre DIBUJADO y NAVEGACION (Play 4 Now v1.27.1 — UI Modular limpia)
#
# Comprueba que Biblioteca (0), Configuracion (1), Tienda con busqueda integrada (3), Perfil (4),
# Overlay de cola (6), Info (8), Detalle (10) y overlays en partida usen src/ps4/ui/ y main.cpp.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$mainPath    = Join-Path $root 'src\ps4\main.cpp'
$libPath     = Join-Path $root 'src\ps4\ui\ui_library_view.cpp'
$libHdr      = Join-Path $root 'src\ps4\ui\ui_library_view.hpp'
$storePath   = Join-Path $root 'src\ps4\ui\ui_store_view.cpp'
$storeHdr    = Join-Path $root 'src\ps4\ui\ui_store_view.hpp'
$vkPath      = Join-Path $root 'src\ps4\ui\ui_virtual_keyboard.cpp'
$vkHdr       = Join-Path $root 'src\ps4\ui\ui_virtual_keyboard.hpp'
$settingsPath = Join-Path $root 'src\ps4\ui\ui_settings_view.cpp'
$settingsHdr  = Join-Path $root 'src\ps4\ui\ui_settings_view.hpp'
$profilePath  = Join-Path $root 'src\ps4\ui\ui_profile_menu.cpp'
$profileHdr   = Join-Path $root 'src\ps4\ui\ui_profile_menu.hpp'
$streamMPath  = Join-Path $root 'src\ps4\ui\ui_stream_menu.cpp'
$streamMHdr   = Join-Path $root 'src\ps4\ui\ui_stream_menu.hpp'
$aboutPath    = Join-Path $root 'src\ps4\ui\ui_about_view.cpp'
$aboutHdr     = Join-Path $root 'src\ps4\ui\ui_about_view.hpp'
$accountPath  = Join-Path $root 'src\ps4\ui\ui_account_view.cpp'
$accountHdr   = Join-Path $root 'src\ps4\ui\ui_account_view.hpp'
$topPath      = Join-Path $root 'src\ps4\ui\ui_topbar.cpp'
$detailPath   = Join-Path $root 'src\ps4\ui\ui_game_detail_view.cpp'
$detailHdr    = Join-Path $root 'src\ps4\ui\ui_game_detail_view.hpp'
$hudPath      = Join-Path $root 'src\ps4\ui\ui_stats_hud.cpp'
$hudHdr       = Join-Path $root 'src\ps4\ui\ui_stats_hud.hpp'

foreach ($req in @($mainPath, $libPath, $libHdr, $storePath, $storeHdr, $vkPath, $vkHdr, $settingsPath, $settingsHdr, $profilePath, $profileHdr, $streamMPath, $streamMHdr, $aboutPath, $aboutHdr, $accountPath, $accountHdr, $topPath, $detailPath, $detailHdr, $hudPath, $hudHdr)) {
    if (-not (Test-Path -LiteralPath $req)) {
        Write-Host "No existe $req" -ForegroundColor Red
        exit 2
    }
}

$mainCode    = ((Get-Content -LiteralPath $mainPath)    | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"
$libCode     = ((Get-Content -LiteralPath $libPath)     | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"
$libHCode    = ((Get-Content -LiteralPath $libHdr)      | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"
$storeHCode  = ((Get-Content -LiteralPath $storeHdr)    | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"
$settingsHCode = ((Get-Content -LiteralPath $settingsHdr)  | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"
$profileHCode  = ((Get-Content -LiteralPath $profileHdr)   | Where-Object { $_ -notmatch '^\s*//' }) -join "`n"

$fail = 0
function Check($name, $ok, $detail) {
    if ($ok) {
        Write-Host ("    [OK]    {0}" -f $name) -ForegroundColor Green
    } else {
        Write-Host ("    [FALLO] {0}" -f $name) -ForegroundColor Red
        if ($detail) { Write-Host ("            {0}" -f $detail) -ForegroundColor DarkGray }
        $script:fail++
    }
}

Write-Host ""
Write-Host "  AUDITORIA DE NAVEGACION Y DIBUJADO (UI modular v1.27.1: sin ui_search_view legacy)" -ForegroundColor Cyan
Write-Host ""

Check "draw() usa drawModernLibraryAndOverlay() en pages 0, 1, 3, 4, 6, 8 y 10 (v1.25)" `
      ($mainCode -match 'if\(sdlAvailable && \(page == 0 \|\| page == 1 \|\| page == 3 \|\| page == 4 \|\| page == 6 \|\| page == 8 \|\| page == 10\)\)') `
      "falta la ruta modular de Biblioteca/Configuracion/Tienda/Perfil/Overlay/Info/Detalle en draw()"

Check "drawModernLibraryAndOverlay() invoca DrawLibraryView, DrawSettingsView, DrawStoreView, DrawAccountView, DrawAboutView, DrawGameDetailView y DrawLaunchOverlay" `
      (($mainCode -match 'p4n::ui::DrawLibraryView\(') -and ($mainCode -match 'p4n::ui::DrawSettingsView\(') -and ($mainCode -match 'p4n::ui::DrawStoreView\(') -and ($mainCode -match 'p4n::ui::DrawAccountView\(') -and ($mainCode -match 'p4n::ui::DrawAboutView\(') -and ($mainCode -match 'p4n::ui::DrawGameDetailView\(') -and ($mainCode -match 'p4n::ui::DrawLaunchOverlay\(')) `
      "faltan llamadas a vistas modulares en drawModernLibraryAndOverlay()"

Check "HUD flotante moderno Gontserrat (ui_stats_hud) y catalogo de Tienda independiente conectados (v1.25)" `
      (($mainCode -match 'p4n::ui::DrawStatsHud\(') -and ($mainCode -match 'refreshStreamStatsHud\(') -and ($mainCode -match 'startStoreCatalogFetch\(') -and ($mainCode -match 'publishPendingStoreCatalog\(')) `
      "falta integracion de HUD flotante v1.25 o catalogo de Tienda independiente en main.cpp"

Check "transicion al stream conserva fondo del juego sin pantalla Preparando el equipo (v1.24)" `
      (($mainCode -match 'prepareStreamLaunchWallpaper\(') -and ($mainCode -match 'drawStreamWaitingWallpaper\(')) `
      "falta transicion continua con fondo del juego en main.cpp"

Check "Tienda optimizada con StoreCover 1:1 y catalogo maestro preclasificado (v1.24)" `
      (($mainCode -match 'SetStoreCoverTargetSize\(') -and ($mainCode -match 'rebuildStoreMasterCatalog\(')) `
      "falta optimizacion de Tienda en main.cpp"

Check "nav(), moveHorizontal() y activate() delegan page==0 en ui_library_view" `
      (($mainCode -match 'LibraryMoveVertical\(') -and ($mainCode -match 'LibraryMoveHorizontal\(') -and ($mainCode -match 'LibraryActivate\(')) `
      "faltan llamadas a LibraryMoveVertical/Horizontal/Activate en main.cpp"

Check "nav(), moveHorizontal() y activate() delegan page==3 en ui_store_view (con busqueda integrada)" `
      (($mainCode -match 'StoreMoveVertical\(') -and ($mainCode -match 'StoreMoveHorizontal\(') -and ($mainCode -match 'StoreActivate\(') -and ($mainCode -match 'StoreItemMatchesSearch\(') -and ($mainCode -match 'openCatalogSearchKeyboard\(')) `
      "faltan llamadas a StoreMoveVertical/Horizontal/Activate o busqueda integrada en main.cpp"

Check "nav(), moveHorizontal() y activate() delegan page==1 en ui_settings_view" `
      (($mainCode -match 'SettingsMoveVertical\(') -and ($mainCode -match 'SettingsMoveHorizontal\(') -and ($mainCode -match 'SettingsActivate\(')) `
      "faltan llamadas a SettingsMoveVertical/Horizontal/Activate en main.cpp"

Check "clics de raton usan LibraryHandleClick, SettingsHandleClick y StoreHandleClick" `
      (($mainCode -match 'LibraryHandleClick\(') -and ($mainCode -match 'SettingsHandleClick\(') -and ($mainCode -match 'StoreHandleClick\(')) `
      "faltan manejadores de clic en main.cpp"

$profEnum = [regex]::Match($profileHCode, 'enum class ProfileAction\s*:\s*int\s*\{(.*?)\};', 'Singleline')
$profDeclared = @()
if ($profEnum.Success) {
    $profDeclared = [regex]::Matches($profEnum.Groups[1].Value, '([A-Z][A-Za-z]+)\s*=') | ForEach-Object { $_.Groups[1].Value }
}
Check "ProfileAction declara acciones del menu desplegable (v1.23)" ($profDeclared.Count -ge 5) ("encontradas: {0}" -f $profDeclared.Count)

$profSinRama = @()
foreach ($a in $profDeclared) {
    if ($mainCode -notmatch ("ProfileAction::{0}:" -f $a)) { $profSinRama += $a }
}
Check "todas las acciones de ProfileAction tienen rama en main.cpp" ($profSinRama.Count -eq 0) `
      ("sin rama: {0}" -f ($profSinRama -join ', '))

$tabsMissing = @()
foreach ($t in @('Library', 'Store', 'Settings', 'Profile')) {
    if ($mainCode -notmatch ("UiTab::{0}:" -f $t)) { $tabsMissing += $t }
}
Check "todas las pestanas UiTab tienen rama en openUiTab()" ($tabsMissing.Count -eq 0) `
      ("sin rama: {0}" -f ($tabsMissing -join ', '))

Check "startPreparedStream() libera g_p4nImageCache.ClearRamCache()" `
      ($mainCode -match 'g_p4nImageCache\.ClearRamCache\(\)') `
      "falta ClearRamCache() antes del stream"

Check "menu lateral en partida (v1.22) conectado en main.cpp con auto-retry ICE" `
      (($mainCode -match 'p4n::ui::DrawStreamMenu\(') -and ($mainCode -match 'STREAM_STARTUP_AUTO_RETRY') -and ($mainCode -match 'openStreamKeyboardAsync\(')) `
      "falta integracion de ui_stream_menu, teclado OSK o auto-retry ICE"

Check "keepalive_verify=1.19.1 intacto en main.cpp" `
      (($mainCode -match 'keepalive_verify=1\.19\.1') -and ($mainCode -match 'startRecoverableSessionVerify\(')) `
      "se altero la logica de v1.19.1"

$foco = ([regex]::Matches($mainCode, '"MENU_FOCUS"')).Count
Check "existe el log MENU_FOCUS al mover la cruceta" ($foco -ge 2) ("apariciones: {0}" -f $foco)
$navLog = ([regex]::Matches($mainCode, '"MENU_NAV"')).Count
Check "existe el log MENU_NAV al ejecutar acciones" ($navLog -ge 2) ("apariciones: {0}" -f $navLog)

Check "ui_search_view retirada de main.cpp y teclado virtual propio conectado (v1.27.1)" `
      (($mainCode -notmatch 'ui_search_view') -and ($mainCode -match 'DrawVirtualKeyboard\(')) `
      "ui_search_view sigue referenciada o falta DrawVirtualKeyboard() en main.cpp"

Check "kLibraryVisibleCards=7, kLibraryGridCols=7, kStoreGridCols=6, kStoreGridVisibleRows=3 y kSettingsVisibleRegionRows=7 definidas (v1.26.12)" `
      (($libHCode -match 'kLibraryVisibleCards\s*=\s*7') -and ($libHCode -match 'kLibraryGridCols\s*=\s*7') -and ($libCode -match 'kLibraryVisibleCards') -and ($storeHCode -match 'kStoreGridCols\s*=\s*6') -and ($storeHCode -match 'kStoreGridVisibleRows\s*=\s*3') -and ($settingsHCode -match 'kSettingsVisibleRegionRows\s*=\s*7')) `
      "faltan constantes de rejilla/modal v1.26.12"

Write-Host ""
if ($fail -eq 0) {
    Write-Host "  Todas las comprobaciones de navegacion pasaron" -ForegroundColor Green
    exit 0
} else {
    Write-Host ("  {0} comprobacion(es) FALLARON" -f $fail) -ForegroundColor Red
    exit 1
}
