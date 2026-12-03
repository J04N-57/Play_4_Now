param([switch]$Clean)
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'ps4-env.ps1') | Out-Null
$root = Split-Path -Parent $PSScriptRoot
$tc = $env:OO_PS4_TOOLCHAIN
$llvm = Split-Path -Parent (Get-Command clang.exe).Source
$winBin = Join-Path $tc 'bin\windows'
$sample = Join-Path $tc 'samples\SDL2'
$src = Join-Path $root 'src\ps4\main.cpp'
$build = Join-Path $root 'build\ps4'
$stage = Join-Path $build 'package'
$objDir = Join-Path $build 'obj'
$nativeDist = Join-Path $root 'build\libpeer-ps4\dist'
$gfnArchive = Join-Path $root 'build\gfn-client-ps4\libgfn_client_ps4.a'
$peerArchive = Join-Path $root 'build\libpeer-ps4\src\libpeer.a'
$appVersion = '1.27'  # v1.27: lanzamiento publico unificado (microfono nativo PS4, teclado virtual ES/EN, giroscopio DS4 estilo PSBox, rediseño Biblioteca 7 cols + Tienda con banner GFN + F2P + Cola limpia)
$sfoVersion = '01.27'   # Formato estricto XX.XX exigido por PS4 param.sfo (APP_VER / VERSION) para evitar crasheo en Opciones -> Informacion
if ($sfoVersion -notmatch '^\d{2}\.\d{2}$') { throw "Invalid PS4 SFO version: $sfoVersion (esperado formato XX.XX, p. ej. 01.26)" }
$titleId = 'JOAN00001'
$contentId = 'IV0000-JOAN00001_00-PLAY4NOWPS400001'
# Sony permite letras Y digitos en el Title ID (A-Z0-9), 9 caracteres. La validacion
# anterior exigia 4 letras + 5 DIGITOS, que era demasiado estricta: rechazaba nombres validos
# como GFNAJPS4. Se comprueba el formato real y que no empiece por digito.
# Title ID de PS4: 9 caracteres, 2 letras de region + 7 alfanumericos. El formato anterior
# exigia 4 letras + 5 DIGITOS y rechazaba nombres validos. GFNAJ0001 es el formato probado.
if ($titleId -notmatch '^[A-Z]{2}[A-Z0-9]{7}$') { throw "Invalid PS4 Title ID: $titleId (esperado: 2 letras de region + 7 alfanumericos)" }
# El Content ID debe tener EXACTAMENTE 36 caracteres (lo exige PkgTool). Con Title ID de 9, el
# sufijo final es de 16, que es el formato que ya funcionaba en builds anteriores.
if ($contentId.Length -ne 36) { throw "Invalid PS4 Content ID length: $contentId ($($contentId.Length) caracteres, se necesitan 36)" }
if ($contentId -notmatch "^IV0000-$titleId`_00-[A-Z0-9]{16}$") { throw "Invalid PS4 Content ID: $contentId" }

if ($Clean -and (Test-Path $build)) { Remove-Item -LiteralPath $build -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage,$objDir,(Join-Path $stage 'sce_sys\about'),(Join-Path $stage 'sce_module') | Out-Null

function Invoke-Checked([string]$File, [string[]]$Arguments, [string]$WorkingDirectory=$root) {
    Push-Location $WorkingDirectory
    try {
        & $File @Arguments
        if ($LASTEXITCODE -ne 0) { throw "Command failed ($LASTEXITCODE): $File $($Arguments -join ' ')" }
    } finally { Pop-Location }
}

$clang = Join-Path $llvm 'clang++.exe'
$clangC = Join-Path $llvm 'clang.exe'
$lld = Join-Path $llvm 'ld.lld.exe'
$fself = Join-Path $winBin 'create-fself.exe'
$gp4Tool = Join-Path $winBin 'create-gp4.exe'
$pkgTool = Join-Path $winBin 'PkgTool.Core.exe'

# Reconstruir libpeer si falta el .a o si el fuente es mas nuevo que el artefacto. Antes solo se
# miraba que existiera, asi que un cambio en rtcp.c/peer_connection.c no se reflejaba nunca.
$peerSources = @(
    (Join-Path $root 'src\third_party\libpeer-orbis\src\rtcp.c'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\rtcp.h'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\rtp.c'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\rtp.h'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\socket.c'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\socket.h'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\peer_connection.c'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\peer_connection.h'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\sctp.c'),
    (Join-Path $root 'src\third_party\libpeer-orbis\src\sctp.h')
)
$peerStale = $false
if (Test-Path -LiteralPath $peerArchive) {
    $peerArchiveTime = (Get-Item -LiteralPath $peerArchive).LastWriteTime
    foreach ($ps in $peerSources) {
        if ((Test-Path -LiteralPath $ps) -and (Get-Item -LiteralPath $ps).LastWriteTime -gt $peerArchiveTime) {
            $peerStale = $true
            break
        }
    }
}
if (-not (Test-Path -LiteralPath $peerArchive) -or $peerStale -or
    -not (Test-Path -LiteralPath (Join-Path $nativeDist 'lib\libopus.a'))) {
    & (Join-Path $PSScriptRoot 'build-libpeer-ps4.ps1')
    if ($LASTEXITCODE -ne 0) { throw 'Building native WebRTC dependencies failed' }
}
if (-not (Test-Path -LiteralPath (Join-Path $nativeDist 'lib\libavcodec.a')) -or
    -not (Test-Path -LiteralPath (Join-Path $nativeDist 'lib\libavutil.a'))) {
    & (Join-Path $PSScriptRoot 'build-media-ps4.ps1')
    if ($LASTEXITCODE -ne 0) { throw 'Building the PS4 H.264 decoder failed' }
}
& (Join-Path $PSScriptRoot 'build-gfn-client-ps4.ps1')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $gfnArchive)) { throw 'Building the native GFN client failed' }

$compileArgs = @(
    '--target=x86_64-pc-freebsd12-elf','-std=c++20','-D__ORBIS__=1','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    # La version se INYECTA desde aqui. Antes estaba escrita a mano en tres sitios de main.cpp
    # ("version=3.30", "app_version=3.30" y la barra de estado) ADEMAS de en $appVersion, y era
    # cuestion de tiempo que se desincronizaran: de hecho la auditoria de build fallo por eso al subir
    # a 3.31. Con esta definicion hay UNA sola fuente de verdad.
    ('-DGFN_APP_VERSION="' + $appVersion + '"'),
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    '-isystem',(Join-Path $tc 'include\c++\v1'),'-I',(Join-Path $root 'src\third_party\cJSON'),
    '-I',(Join-Path $root 'src\opennow'),'-I',(Join-Path $nativeDist 'include'),
    '-I',(Join-Path $root 'src\third_party\libpeer-orbis\src'),
    '-I',(Join-Path $root 'src\third_party\libpeer-orbis\third_party\coreHTTP\source\interface'),
    $src,'-o',(Join-Path $objDir 'main.o')
)
Invoke-Checked $clang $compileArgs
# Modulos de la nueva interfaz modular (Fase 1, v1.18: motor grafico PSBox en RAM + barra superior + stb_image).
$uiSources = @('ui_canvas.cpp','ui_font.cpp','ui_pad_icons.cpp','ui_topbar.cpp','ui_image_decode.cpp','ui_image_cache.cpp','ui_profile_menu.cpp','ui_library_view.cpp','ui_store_view.cpp','ui_search_view.cpp','ui_settings_view.cpp','ui_stream_menu.cpp','ui_launch_overlay.cpp','ui_about_view.cpp','ui_account_view.cpp','ui_game_detail_view.cpp','ui_stats_hud.cpp','ui_virtual_keyboard.cpp')
foreach ($uiFile in $uiSources) {
    $uiSrc = Join-Path $root ('src\ps4\ui\' + $uiFile)
    $uiObj = Join-Path $objDir ([System.IO.Path]::GetFileNameWithoutExtension($uiFile) + '.o')
    Invoke-Checked $clang @(
        '--target=x86_64-pc-freebsd12-elf','-std=c++20','-D__ORBIS__=1','-D_POSIX_C_SOURCE=200809L','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
        ('-DGFN_APP_VERSION="' + $appVersion + '"'),
        '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
        '-isystem',(Join-Path $tc 'include\c++\v1'),
        '-I',(Join-Path $root 'src\ps4'),
        '-I',(Join-Path $root 'src\opennow'),
        $uiSrc,'-o',$uiObj
    )
}
Invoke-Checked $clang @(
    '--target=x86_64-pc-freebsd12-elf','-std=c++20','-D__ORBIS__=1','-D_POSIX_C_SOURCE=200809L','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    '-isystem',(Join-Path $tc 'include\c++\v1'),
    '-I',(Join-Path $root 'src\ps4'),
    (Join-Path $root 'src\ps4\gyro_aim.cpp'),'-o',(Join-Path $objDir 'gyro_aim.o')
)
Invoke-Checked $clangC @(
    '--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    (Join-Path $root 'src\opennow\qrcodegen.c'),'-o',(Join-Path $objDir 'qrcodegen.o')
)
Invoke-Checked $clangC @(
    '--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    (Join-Path $root 'src\third_party\cJSON\cJSON.c'),'-o',(Join-Path $objDir 'cJSON.o')
)
# Capa ABI PS4/OpenOrbis (pthread_once, pthread_mutexattr, clock_gettime, sysconf).
# Se enlaza como .o directo en el ejecutable para reemplazar los stubs de libkernel.
Invoke-Checked $clangC @(
    '--target=x86_64-pc-freebsd12-elf','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    (Join-Path $root 'src\ps4\ps4_runtime_abi.c'),'-o',(Join-Path $objDir 'ps4_runtime_abi.o')
)
# libSceVideodec (v1) ABI: the static_asserts in its header are the test, and the
# runtime probe it exports is called from the boot inventory.
Invoke-Checked $clang @(
    '--target=x86_64-pc-freebsd12-elf','-x','c++','-std=c++20','-D__ORBIS__=1','-fPIC','-funwind-tables','-O3','-march=btver2','-c',
    '-isysroot',$tc,'-isystem',(Join-Path $tc 'include'),
    '-isystem',(Join-Path $tc 'include\c++\v1'),
    '-I',(Join-Path $root 'src'),
    (Join-Path $root 'src\opennow\stream\videodec_abi_check.cpp'),'-o',(Join-Path $objDir 'videodec_abi_check.o')
)

$elf = Join-Path $objDir 'gfnps4.elf'
$ldArgs = @(
    '-m','elf_x86_64','-pie','--script',(Join-Path $tc 'link.x'),'--eh-frame-hdr',
    '-L',(Join-Path $tc 'lib'),'-L',(Join-Path $nativeDist 'lib'),'-o',$elf,(Join-Path $tc 'lib\crt1.o'),
    (Join-Path $objDir 'main.o'),
    (Join-Path $objDir 'ui_canvas.o'),(Join-Path $objDir 'ui_font.o'),(Join-Path $objDir 'ui_pad_icons.o'),
    (Join-Path $objDir 'ui_topbar.o'),(Join-Path $objDir 'ui_image_decode.o'),
    (Join-Path $objDir 'ui_image_cache.o'),(Join-Path $objDir 'ui_profile_menu.o'),(Join-Path $objDir 'ui_library_view.o'),(Join-Path $objDir 'ui_store_view.o'),(Join-Path $objDir 'ui_search_view.o'),(Join-Path $objDir 'ui_settings_view.o'),(Join-Path $objDir 'ui_stream_menu.o'),(Join-Path $objDir 'ui_launch_overlay.o'),(Join-Path $objDir 'ui_about_view.o'),(Join-Path $objDir 'ui_account_view.o'),(Join-Path $objDir 'ui_game_detail_view.o'),(Join-Path $objDir 'ui_stats_hud.o'),(Join-Path $objDir 'ui_virtual_keyboard.o'),(Join-Path $objDir 'gyro_aim.o'),
    (Join-Path $objDir 'qrcodegen.o'),(Join-Path $objDir 'cJSON.o'),
    (Join-Path $objDir 'videodec_abi_check.o'),(Join-Path $objDir 'ps4_runtime_abi.o'),
    '--start-group',$gfnArchive,$peerArchive,
    (Join-Path $nativeDist 'lib\libusrsctp.a'),(Join-Path $nativeDist 'lib\libsrtp2.a'),
    (Join-Path $nativeDist 'lib\libmbedtls.a'),(Join-Path $nativeDist 'lib\libmbedx509.a'),
    (Join-Path $nativeDist 'lib\libmbedcrypto.a'),(Join-Path $nativeDist 'lib\libavcodec.a'),
    (Join-Path $nativeDist 'lib\libavutil.a'),(Join-Path $nativeDist 'lib\libopus.a'),
    (Join-Path $nativeDist 'lib\libjansson.a'),(Join-Path $nativeDist 'lib\libcjson.a'),'--end-group',
    '-lc','-lkernel','-lc++','-lm','-lSceUserService',
    '-lSceVideoOut','-lSceGnmDriver','-lSceAudioOut','-lSceAudioIn','-lScePad','-lSceSysmodule',
    '-lScePigletv2VSH','-lScePrecompiledShaders',
    '-lSceNet','-lSceHttp','-lSceSsl','-lSceRandom','-lSceKeyboard','-lSceMouse','-lSceImeDialog','-lSceCommonDialog','-lSDL2',
    # Decodificador v2 (H.264 por hardware) + ARBITRACION del decodificador.
    #
    # YouTube para PS4 carga libSceVideodec2 JUNTO a libSceVideoDecoderArbitration: en PS4 el
    # decodificador es un recurso COMPARTIDO con el sistema (grabacion, transmision), asi que hay
    # que solicitarlo por el modulo de arbitracion antes de usarlo. Ese es el paso que faltaba:
    # intentabamos cargar VIDEODEC2 directamente y fallaba con 0x805A1000.
    #
    # La v1 (libSceVideodec) se mantiene porque su sysmodule SI carga en este firmware y su ABI ya
    # esta declarada; la v2 es la que da acceso al decoder por hardware real.
    '-lSceVideodec',
    '-lSceVideodec2',
    '-lSceVideoDecoderArbitration'
)
Invoke-Checked $lld $ldArgs
Invoke-Checked $fself @('-in',$elf,'-out',(Join-Path $build 'gfnps4.oelf'),'-eboot',(Join-Path $stage 'eboot.bin'),'-paid','0x3800000000000011') $build

# SDL2 on PS4 expects these system modules alongside the executable.
Copy-Item -LiteralPath (Join-Path $sample 'sce_module\libc.prx') -Destination (Join-Path $stage 'sce_module\libc.prx') -Force
Copy-Item -LiteralPath (Join-Path $sample 'sce_module\libSceFios2.prx') -Destination (Join-Path $stage 'sce_module\libSceFios2.prx') -Force
Copy-Item -LiteralPath (Join-Path $sample 'sce_sys\about\right.sprx') -Destination (Join-Path $stage 'sce_sys\about\right.sprx') -Force
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'assets\misc') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $stage 'assets\fonts') | Out-Null
Copy-Item -LiteralPath (Join-Path $root 'assets\certs\mozilla-ca-bundle.pem') -Destination (Join-Path $stage 'assets\misc\mozilla-ca-bundle.pem') -Force
Copy-Item -LiteralPath (Join-Path $tc 'samples\system\assets\fonts\Gontserrat-Regular.ttf') -Destination (Join-Path $stage 'assets\fonts\Gontserrat-Regular.ttf') -Force
Copy-Item -LiteralPath (Join-Path $tc 'samples\system\assets\fonts\OFL.txt') -Destination (Join-Path $stage 'assets\fonts\OFL.txt') -Force

# v1.24: los 3 QR heredados de la pantalla 'Informacion de Play 4 Now' fueron eliminados.
foreach ($staleQr in @('tiktok_qr.rgba','youtube_qr.rgba','miweb_qr.rgba')) {
    $sqp = Join-Path $stage ('assets\misc\' + $staleQr)
    if (Test-Path -LiteralPath $sqp) { Remove-Item -LiteralPath $sqp -Force }
}

# Scale the supplied AJ / GeForce NOW artwork to the PS4 application icon size.
Add-Type -AssemblyName System.Drawing
$bitmap = New-Object System.Drawing.Bitmap 512,512
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
$sourceLogo = [System.Drawing.Image]::FromFile((Join-Path $root 'assets\branding\p4n_icon.png'))
$graphics.DrawImage($sourceLogo,0,0,512,512)
$sourceLogo.Dispose(); $graphics.Dispose()
$icon = Join-Path $stage 'sce_sys\icon0.png'
$bitmap.Save($icon,[System.Drawing.Imaging.ImageFormat]::Png); $bitmap.Dispose()

# Preconvert official Play 4 Now logo to raw RGBA8888 (96x96) for zero-decode topbar rendering.
$uiLogoSize = 96
$uiLogoSrcPath = Join-Path $root 'assets\branding\p4n_icon.png'
$uiLogoImg = [System.Drawing.Image]::FromFile($uiLogoSrcPath)
try {
    $uiLogoBmp = New-Object System.Drawing.Bitmap $uiLogoSize, $uiLogoSize
    try {
        $uiLogoG = [System.Drawing.Graphics]::FromImage($uiLogoBmp)
        try {
            $uiLogoG.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $uiLogoG.SmoothingMode     = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
            $uiLogoG.PixelOffsetMode   = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
            $uiLogoG.Clear([System.Drawing.Color]::Transparent)
            $uiLogoG.DrawImage($uiLogoImg, 0, 0, $uiLogoSize, $uiLogoSize)
        } finally { $uiLogoG.Dispose() }
        $uiLogoRect = New-Object System.Drawing.Rectangle 0, 0, $uiLogoSize, $uiLogoSize
        $uiLogoData = $uiLogoBmp.LockBits($uiLogoRect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly,
                                          [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        try {
            $uiLogoStride = $uiLogoData.Stride
            $uiLogoBuf = New-Object byte[] ($uiLogoStride * $uiLogoSize)
            [System.Runtime.InteropServices.Marshal]::Copy($uiLogoData.Scan0, $uiLogoBuf, 0, $uiLogoBuf.Length)
        } finally { $uiLogoBmp.UnlockBits($uiLogoData) }
    } finally { $uiLogoBmp.Dispose() }
    $uiLogoOut = New-Object byte[] (8 + $uiLogoSize * $uiLogoSize * 4)
    [BitConverter]::GetBytes([uint32]$uiLogoSize).CopyTo($uiLogoOut, 0)
    [BitConverter]::GetBytes([uint32]$uiLogoSize).CopyTo($uiLogoOut, 4)
    $uiDst = 8
    for ($y = 0; $y -lt $uiLogoSize; $y++) {
        $uiRow = $y * $uiLogoStride
        for ($x = 0; $x -lt $uiLogoSize; $x++) {
            $s = $uiRow + $x * 4
            $uiLogoOut[$uiDst]     = $uiLogoBuf[$s + 2]
            $uiLogoOut[$uiDst + 1] = $uiLogoBuf[$s + 1]
            $uiLogoOut[$uiDst + 2] = $uiLogoBuf[$s]
            $uiLogoOut[$uiDst + 3] = $uiLogoBuf[$s + 3]
            $uiDst += 4
        }
    }
    $uiLogoDest = Join-Path $stage 'assets\misc\p4n_logo.rgba'
    [System.IO.File]::WriteAllBytes($uiLogoDest, $uiLogoOut)
    Write-Output ("UI logo asset: p4n_icon.png -> p4n_logo.rgba ({0}x{0} RGBA, {1} KB)" -f $uiLogoSize, [math]::Round($uiLogoOut.Length / 1KB, 1))
} finally { $uiLogoImg.Dispose() }

$sfo = Join-Path $stage 'sce_sys\param.sfo'
Invoke-Checked $pkgTool @('sfo_new',$sfo)
$entries = @(
    @('APP_TYPE','Integer','4','1'), @('APP_VER','Utf8','8',$sfoVersion),
    @('ATTRIBUTE','Integer','4','0'), @('CATEGORY','Utf8','4','gd'),
    @('CONTENT_ID','Utf8','48',$contentId), @('DOWNLOAD_DATA_SIZE','Integer','4','0'),
    @('SYSTEM_VER','Integer','4','0'), @('TITLE','Utf8','128','Play 4 Now'),
    @('TITLE_ID','Utf8','12',$titleId), @('VERSION','Utf8','8',$sfoVersion)
)
foreach ($entry in $entries) {
    Invoke-Checked $pkgTool @('sfo_setentry',$sfo,$entry[0],'--type',$entry[1],'--maxsize',$entry[2],'--value',$entry[3])
}

$gp4 = Join-Path $stage 'gfnps4.gp4'
$fileList = 'eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_module/libc.prx sce_module/libSceFios2.prx assets/misc/mozilla-ca-bundle.pem assets/fonts/Gontserrat-Regular.ttf assets/fonts/OFL.txt assets/misc/p4n_logo.rgba'
Invoke-Checked $gp4Tool @('-out',$gp4,'-content-id',$contentId,'-files',$fileList) $stage
Invoke-Checked $pkgTool @('pkg_build',$gp4,$build) $stage

$pkg = Join-Path $build ($contentId+'.pkg')
if (-not (Test-Path -LiteralPath $pkg)) { throw "PKG output was not created: $pkg" }
Write-Output "Built PS4 test PKG: $pkg"
Write-Output "ELF: $elf"
Write-Output 'Install via GoldHEN Package Installer, then test UI, DualShock, keyboard and mouse.'

# Auditoria automatica: comprueba que cada cambio declarado esta REALMENTE en el eboot.bin
# construido, no solo en el fuente. Existe porque en varias iteraciones se dio por aplicado
# un cambio que el binario no llevaba (el caso mas costoso: el escalador SIMD estaba presente
# pero un self-check lo rechazaba, y nadie lo supo hasta que se midio).
# Verificacion del layout de la pantalla de configuracion: comprueba que cada etiqueta caiga
# dentro de su panel. Los fallos de posicionamiento ya se escaparon dos veces a revision manual.
$layoutAudit = Join-Path $PSScriptRoot 'audit-settings-layout.ps1'
if (Test-Path $layoutAudit) {
    & pwsh -NoProfile -ExecutionPolicy Bypass -File $layoutAudit
    if ($LASTEXITCODE -ne 0) { throw "El layout de configuracion tiene problemas ($LASTEXITCODE)." }
}

$audit = Join-Path $PSScriptRoot 'audit-build.ps1'
if (Test-Path $audit) {
    Write-Output ''
    & pwsh -NoProfile -ExecutionPolicy Bypass -File $audit
    if ($LASTEXITCODE -ne 0) {
        throw "La auditoria del binario fallo ($LASTEXITCODE). El PKG existe pero le faltan caracteristicas declaradas; revisa la tabla de arriba."
    }
}

# Auditoria de NAVEGACION: comprueba que la navegacion y el dibujado coincidan.
#
# Existe porque en la v3.31 se encontraron tres fallos del centro de juego (tablas paralelas con
# nullptr, el numero de tarjetas escrito a mano en tres sitios, y filas mal contadas) que NINGUNA de
# las otras auditorias detecto: cubrian el binario, las traducciones y el layout de CONFIGURACION,
# pero no la relacion entre lo que se DIBUJA y lo que la navegacion SELECCIONA.
$navAudit = Join-Path $PSScriptRoot 'audit-navigation.ps1'
if (Test-Path $navAudit) {
    Write-Output ''
    & pwsh -NoProfile -ExecutionPolicy Bypass -File $navAudit
    if ($LASTEXITCODE -ne 0) {
        throw "La auditoria de navegacion fallo ($LASTEXITCODE). El dibujado y la navegacion no coinciden."
    }
}

# PRUEBAS DE HOST: comprueban la LOGICA de la rejilla del menu EJECUTANDOLA de verdad en el PC.
#
# POR QUE ADEMAS DE LAS AUDITORIAS: las auditorias analizan el TEXTO del fuente; estas pruebas
# EJECUTAN las formulas. La diferencia importa: una auditoria puede comprobar que la formula esta
# escrita, pero solo ejecutarla demuestra que produce el indice correcto en las cuatro direcciones y
# para las seis tarjetas.
#
# Se validaron con MUTACIONES: se introdujeron a proposito cuatro fallos (desfase +1, quitar el modulo
# de filas, rejilla de 4 columnas, y mover la fila con la horizontal) y los cuatro fueron detectados.
# Una prueba que nunca falla no demuestra nada.
$hostTests = Join-Path $PSScriptRoot 'run-host-tests.ps1'
if (Test-Path $hostTests) {
    Write-Output ''
    & pwsh -NoProfile -ExecutionPolicy Bypass -File $hostTests
    if ($LASTEXITCODE -ne 0) {
        throw "Las pruebas de host fallaron ($LASTEXITCODE). La logica de la interfaz no es correcta."
    }
}

