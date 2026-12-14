# SPDX-License-Identifier: GPL-3.0-only
# Verifica la coherencia y layout modular de la pantalla de Configuracion (Play 4 Now v1.27.1).
#
# Desacoplado en v1.27.1 del bloque legacy de 15 filas en main.cpp para validar directamente
# la vista modular activa en src/ps4/ui/ui_settings_view.{hpp,cpp} y ui_profile_menu.hpp.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$settingsHdr = Join-Path $root 'src\ps4\ui\ui_settings_view.hpp'
$settingsCpp = Join-Path $root 'src\ps4\ui\ui_settings_view.cpp'
$profileHdr  = Join-Path $root 'src\ps4\ui\ui_profile_menu.hpp'

$fail = 0
function Check($name, $ok, $detail) {
    if ($ok) {
        Write-Host ("  [OK]    {0}" -f $name) -ForegroundColor Green
    } else {
        Write-Host ("  [FALLO] {0}" -f $name) -ForegroundColor Red
        if ($detail) { Write-Host ("          {0}" -f $detail) -ForegroundColor DarkGray }
        $script:fail++
    }
}

Write-Host ""
Write-Host "VERIFICACION MODULAR DE CONFIGURACION POR BLOQUES (v1.27.1)" -ForegroundColor Cyan

if (-not (Test-Path -LiteralPath $settingsHdr) -or -not (Test-Path -LiteralPath $settingsCpp) -or -not (Test-Path -LiteralPath $profileHdr)) {
    Write-Host "  Faltan archivos de ui_settings_view o ui_profile_menu" -ForegroundColor Red
    exit 2
}

$sh = [System.IO.File]::ReadAllText($settingsHdr)
$sc = [System.IO.File]::ReadAllText($settingsCpp)

$blocksOk = ($sh -match 'Video\s*=\s*0') -and
            ($sh -match 'AudioLang\s*=\s*1') -and
            ($sh -match 'Network\s*=\s*2') -and
            ($sh -match 'ControlsAccount\s*=\s*3') -and
            ($sh -match 'Gyro\s*=\s*4')
Check "5 bloques tematicos declarados (Video, AudioLang, Network, ControlsAccount, Gyro)" $blocksOk `
      "revisa enum class SettingsBlock en ui_settings_view.hpp"

$regionRowsOk = ($sh -match 'kSettingsVisibleRegionRows\s*=\s*7')
Check "Modal de regiones con kSettingsVisibleRegionRows = 7" $regionRowsOk `
      "falta kSettingsVisibleRegionRows = 7 en ui_settings_view.hpp"

$pingOk = ($sc -match 'FormatRegionPingText') -and ($sc -match 'pingMs > 0 && pingMs <= 9999')
Check "Saneamiento de ping Orbis (FormatRegionPingText 1..9999 ms)" $pingOk `
      "falta saneamiento de ping en ui_settings_view.cpp"

# Comprobar que cada SettingItemId declarado tenga su titulo en SettingItemTitle()
$enumMatch = [regex]::Match($sh, 'enum class SettingItemId\s*:\s*int\s*\{(?<body>.*?)\};', 'Singleline')
$missingTitles = @()
$itemCount = 0
if ($enumMatch.Success) {
    $cleanBody = [regex]::Replace($enumMatch.Groups['body'].Value, '//[^\r\n]*', '')
    foreach ($tok in ($cleanBody -split ',')) {
        $name = ($tok -replace '=.*$', '').Trim()
        if ($name -and $name -ne 'Count') {
            $itemCount++
            if ($sc -notmatch ("case\s+SettingItemId::{0}\s*:" -f [regex]::Escape($name))) {
                $missingTitles += $name
            }
        }
    }
}
Check ("Todos los SettingItemId ({0}) tienen titulo/manejo en ui_settings_view.cpp" -f $itemCount) `
      ($itemCount -ge 15 -and $missingTitles.Count -eq 0) `
      ("sin caso: {0}" -f ($missingTitles -join ', '))

$apiOk = ($sc -match 'DrawSettingsView\(') -and ($sc -match 'SettingsMoveVertical\(') -and
         ($sc -match 'SettingsMoveHorizontal\(') -and ($sc -match 'SettingsActivate\(') -and
         ($sc -match 'SettingsCancel\(') -and ($sc -match 'SettingsHandleClick\(')
Check "API modular completa (Draw, MoveVertical/Horizontal, Activate, Cancel, HandleClick)" $apiOk `
      "faltan funciones de navegacion o dibujado en ui_settings_view.cpp"

Write-Host ""
if ($fail -gt 0) {
    Write-Host "$fail problema(s) de layout en Configuracion modular" -ForegroundColor Red
    exit 1
}
Write-Host "Layout modular de Configuracion correcto (5 bloques, $itemCount ajustes y modal de regiones saneado)." -ForegroundColor Green
exit 0
