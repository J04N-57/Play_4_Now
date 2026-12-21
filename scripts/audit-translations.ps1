# SPDX-License-Identifier: GPL-3.0-only
# Analiza la cobertura bilingue (ES/EN) de la interfaz modular en src/ps4/ui/ y el respaldo SDL de main.cpp.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$uiDir = Join-Path $root 'src\ps4\ui'
$mainFile = Join-Path $root 'src\ps4\main.cpp'

$views = @(
    'ui_library_view.cpp',
    'ui_store_view.cpp',
    'ui_game_detail_view.cpp',
    'ui_settings_view.cpp',
    'ui_stream_menu.cpp',
    'ui_launch_overlay.cpp',
    'ui_account_view.cpp',
    'ui_about_view.cpp',
    'ui_profile_menu.cpp',
    'ui_topbar.cpp',
    'ui_virtual_keyboard.cpp'
)

Write-Output ""
Write-Output "COBERTURA BILINGUE (ES / EN) — INTERFAZ MODULAR v1.27.1"

$bilingualCount = 0
$mojibakeFiles = @()
foreach ($v in $views) {
    $p = Join-Path $uiDir $v
    if (-not (Test-Path -LiteralPath $p)) { continue }
    $txt = [System.IO.File]::ReadAllText($p)
    $hasLang = ($txt -match 'language\s*==\s*1') -or ($txt -match 'language\s*==\s*0')
    if ($hasLang) { $bilingualCount++ }
    if ($txt -match 'Ãƒ|Ã¢â‚¬') { $mojibakeFiles += $v }
}

Write-Output ("  Vistas modulares auditadas : {0}" -f $views.Count)
Write-Output ("  Con soporte ES/EN activo   : {0}" -f $bilingualCount)
Write-Output ("  Archivos con mojibake      : {0}" -f $mojibakeFiles.Count)
if ($mojibakeFiles.Count -gt 0) {
    $mojibakeFiles | ForEach-Object { Write-Output ("    [AVISO] posible mojibake en {0}" -f $_) }
}

# Comprobacion secundaria sobre cualquier llamada label() restante en main.cpp (respaldo SDL de page==5)
if (Test-Path -LiteralPath $mainFile) {
    $src = Get-Content -LiteralPath $mainFile -Raw
    $tabla = @{}
    foreach ($m in [regex]::Matches($src, '\{"([^"]{3,})","([^"]*)"\}')) {
        $tabla[$m.Groups[1].Value] = $m.Groups[2].Value
    }
    $pattern = '(?:label|text)\([^;]*?"([A-Z][A-Z0-9 /|:._(),\-\[\]!?]{3,})"'
    $usados = @{}
    foreach ($m in [regex]::Matches($src, $pattern)) { $usados[$m.Groups[1].Value] = $true }
    $faltan = @($usados.Keys | Where-Object { -not $tabla.ContainsKey($_) } | Sort-Object)
    Write-Output ("  Textos SDL respaldo main   : {0} (sin traducir: {1})" -f $usados.Count, $faltan.Count)
    if ($faltan.Count -gt 0) {
        Write-Output "  SIN TRADUCIR EN RESPALDO:"
        $faltan | ForEach-Object { Write-Output ("    {0}" -f $_) }
    }
}
Write-Output ""
exit 0
