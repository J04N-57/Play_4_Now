# Compila y ejecuta las pruebas de host del proyecto.
#
# QUE SON LAS PRUEBAS DE HOST
# ---------------------------
# Son programas que se compilan y ejecutan EN EL PC, no en la PS4. Sirven para verificar la LOGICA que
# no depende del hardware: la rejilla del menu, el parseo de JSON, el QR, el teclado virtual y el menu
# lateral. Corren en segundos y no necesitan consola, asi que se pueden ejecutar en cada build.
#
# POR QUE -static
# ----------------
# Los ejecutables de mingw necesitan sus DLLs en el PATH, que no lo estan. Con enlazado estatico el
# binario es autonomo y se ejecuta siempre. Sin esto, la prueba muere con 0xC0000135
# (STATUS_DLL_NOT_FOUND) y parece que "falla" cuando en realidad no llega a arrancar.
#
# USO
# ---
# pwsh -File scripts/run-host-tests.ps1
# Devuelve 0 si todas pasan, 1 si alguna falla.

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

# El compilador de host: el de x86_64 (NO el i686, que es para el toolchain de 32 bits).
$clang = Get-ChildItem (Join-Path $root 'tools') -Recurse -File -Filter 'clang++.exe' -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch 'i686' } |
    Select-Object -First 1
if (-not $clang) {
    throw 'No se encontro clang++ de host en tools/'
}

$outDir = Join-Path $root 'build\host-tests'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# TMP dentro del proyecto: el temporal del sistema puede no ser escribible desde el sandbox.
$env:TMP = Join-Path $root 'build\tmp'
$env:TEMP = $env:TMP
New-Item -ItemType Directory -Force -Path $env:TMP | Out-Null

$tests = @(
    [pscustomobject]@{ Name = 'Rejilla y navegacion del centro de juego'; File = 'ps4_menu_grid_test.cpp' }
    [pscustomobject]@{
        Name  = 'Conversor de color de la ruta de video (NV12/YUV420P -> BGRA)'
        File  = 'video_color_path_test.cpp'
        Extra = 'src\opennow\stream\color_simd.cpp'
    }
    [pscustomobject]@{ Name = 'Blit del video: 1:1 con escalado en la conversion'; File = 'video_destination_test.cpp' }
    [pscustomobject]@{ Name = 'Blit del menu en partida: sin escrituras fuera del framebuffer'; File = 'menu_overlay_clip_test.cpp' }
    [pscustomobject]@{ Name = 'Copia por filas: rotacion R<->B exacta (SSE2 vs referencia)'; File = 'video_row_swap_test.cpp' }
    [pscustomobject]@{
        Name  = 'Interfaz modular Play 4 Now (Biblioteca PSBox, Tienda, Configuracion, Giroscopio DS4, Menu lateral y Teclado virtual v1.27)'
        File  = 'ui_canvas_test.cpp'
        Extra = @(
            'src\ps4\ui\ui_canvas.cpp',
            'src\ps4\ui\ui_font.cpp',
            'src\ps4\ui\ui_pad_icons.cpp',
            'src\ps4\ui\ui_topbar.cpp',
            'src\ps4\ui\ui_image_decode.cpp',
            'src\ps4\ui\ui_image_cache.cpp',
            'src\ps4\ui\ui_profile_menu.cpp',
            'src\ps4\ui\ui_library_view.cpp',
            'src\ps4\ui\ui_store_view.cpp',
            'src\ps4\ui\ui_search_view.cpp',
            'src\ps4\ui\ui_settings_view.cpp',
            'src\ps4\ui\ui_stream_menu.cpp',
            'src\ps4\ui\ui_launch_overlay.cpp',
            'src\ps4\ui\ui_about_view.cpp',
            'src\ps4\ui\ui_account_view.cpp',
            'src\ps4\ui\ui_game_detail_view.cpp',
            'src\ps4\ui\ui_stats_hud.cpp',
            'src\ps4\ui\ui_virtual_keyboard.cpp',
            'src\ps4\gyro_aim.cpp'
        )
    }
)

$fail = 0
Write-Host ''
Write-Host '  PRUEBAS DE HOST' -ForegroundColor Cyan

foreach ($t in $tests) {
    $name = $t.Name
    $src  = Join-Path $root ('tests\' + $t.File)
    if (-not (Test-Path -LiteralPath $src)) {
        Write-Host ("    [FALTA] {0} ({1} no existe)" -f $name, $t.File) -ForegroundColor Red
        $fail++
        continue
    }
    $exe = Join-Path $outDir ([System.IO.Path]::GetFileNameWithoutExtension($t.File) + '.exe')
    $extraSources = @()
    if ($t.PSObject.Properties.Name -contains 'Extra' -and $t.Extra) {
        foreach ($ex in @($t.Extra)) {
            $extraSources += (Join-Path $root $ex)
        }
    }
    & $clang.FullName '-std=c++20' '-O1' '-static' '-I' $root $src $extraSources '-o' $exe 2>&1 |
        ForEach-Object { Write-Host ("      {0}" -f $_) }
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $exe)) {
        Write-Host ("    [FALLO] {0}: no compila" -f $name) -ForegroundColor Red
        $fail++
        continue
    }
    & $exe
    if ($LASTEXITCODE -ne 0) {
        Write-Host ("    [FALLO] {0}" -f $name) -ForegroundColor Red
        $fail++
    } else {
        Write-Host ("    [OK]    {0}" -f $name) -ForegroundColor Green
    }
}

Write-Host ''
if ($fail -eq 0) {
    Write-Host '  Todas las pruebas de host pasaron' -ForegroundColor Green
    exit 0
}
Write-Host ("  {0} prueba(s) FALLARON" -f $fail) -ForegroundColor Red
exit 1
