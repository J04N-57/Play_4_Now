# Play 4 Now

Cliente homebrew nativo de **GeForce NOW** para **PlayStation 4** escrito en C/C++ sobre **OpenOrbis**. No es un navegador ni un envoltorio web: implementa de forma nativa el inicio de sesión por QR, catálogo GraphQL, gestión de colas CloudMatch, señalización WebRTC, decodificación de vídeo por hardware (`libSceVideodec2`), salida directa a pantalla (`libSceVideoOut` 1080p60) y entrada de baja latencia con DualShock 4.

> **Aviso:** Proyecto homebrew independiente, sin afiliación, respaldo ni patrocinio de NVIDIA Corporation ni de Sony Interactive Entertainment.

## Características principales (v1.24)

- **Decodificación H.264 por hardware (`libSceVideodec2`):** con parser H.264 SPS para cambios dinámicos de resolución y respaldo automático a FFmpeg por software.
- **Presentación directa 1080p60 / 720p60 (`libSceVideoOut`):** 3 búferes, sincronización `FLIP_HSYNC` y conversión/escalado NV12 en SSE2 paralelo en 3 franjas.
- **Audio Opus nativo (`sceAudioOut`):** baja latencia con objetivo de búfer configurable y persistente.
- **Entrada DualShock 4 y USB de baja latencia:** canal rápido PR-SCTP (`sid=2`) con respaldo fiable (`sid=0`), gestos del panel táctil, ratón táctil, teclado nativo de PS4 (`sceImeDialog`) asíncrono y atajos para lanzadores de PC.
- **Interfaz modular en RAM (1080p / 720p):** estética oscura mate con acento verde lima (`#84E100`) y glifos nativos de DualShock 4:
  - **Biblioteca:** arranque directo, banner panorámico dinámico, favoritos, historial reciente y reanudación directa de sesiones activas sin volver a hacer cola.
  - **Tienda:** 6 categorías (**Todos · GFN Jueves · Más vendidos · Más populares · Nuevos lanzamientos · Juegos gratuitos**), búsqueda integrada con `△`, modal con QR hacia la tienda e iconos reales de compatibilidad de **mando** y **teclado/ratón** sincronizados con la API GraphQL de GeForce NOW.
  - **Configuración:** organizada en 4 bloques temáticos (*Vídeo y rendimiento*, *Audio e idioma*, *Red y región*, *Controles y cuenta*) con autoguardado permanente y selector de región con medición de ping.
  - **Perfil de GeForce NOW e Información de Play 4 Now:** vistas modulares unificadas (login por QR o resumen de cuenta conectada).
  - **Menú lateral en partida:** 3 pestañas (*General · Controles · Atajos*), HUD de telemetría en vivo, realce de nitidez, atajos de Steam/Ubisoft Connect y cierre de sesión con doble confirmación.

## Requisitos

| Componente | Requisito |
| --- | --- |
| Consola | PlayStation 4 (Fat, Slim o Pro) |
| Homebrew | **GoldHEN** (probado en firmware 9.00; compatible con firmwares soportados por GoldHEN) |
| Cuenta | GeForce NOW (Free, Performance/Priority o Ultimate) |
| Red | Conexión por cable Ethernet recomendada |
| Control | DualShock 4 (teclado y ratón USB opcionales) |

No requiere conexión a PlayStation Network (PSN).

## Instalación

1. Descarga el archivo `.pkg` desde la página de [Releases](../../releases).
2. En tu PS4 con **GoldHEN** activo, instala el paquete desde **Package Installer**.
3. Abre **Play 4 Now** desde el menú principal de la consola.

- **Title ID:** `JOAN00001`
- **Content ID:** `IV0000-JOAN00001_00-PLAY4NOWPS400001`
- **Carpeta de datos y registros en PS4:** `/data/p4ncloud/`

## Controles principales

### En los menús

| Control | Acción |
| --- | --- |
| Cruceta / Stick izquierdo | Navegar por pestañas, tarjetas y opciones |
| `✕` | Confirmar / abrir juego / activar opción |
| `○` | Volver / cancelar / limpiar búsqueda en Tienda |
| `L1` / `R1` | Cambiar entre **Biblioteca**, **Tienda** y **Configuración** |
| `OPTIONS` | Abrir o cerrar el menú desplegable de **Perfil** |
| `△` | Reanudar sesión activa (Biblioteca) o abrir búsqueda (Tienda) |
| `□` | Cambiar filtro/categoría (Biblioteca/Tienda) o guardar ajustes |

### En partida (stream activo)

| Control / Gesto | Acción |
| --- | --- |
| Deslizar **abajo** o **izquierda** en el panel táctil (o `OPTIONS` + clic táctil / `L3 + △`) | Abrir o cerrar el menú lateral en partida |
| Deslizar **arriba** en el panel táctil (en modo *Gestos*, o `OPTIONS` + deslizar arriba en *Ratón táctil*) | Abrir el teclado nativo de PS4 |
| `L1` / `R1` (dentro del menú lateral) | Cambiar entre *General*, *Controles* y *Atajos* |
| Mantener `L3 + △ + OPTIONS` (2 s) | Salida de emergencia al catálogo |

## Registros y diagnóstico

Play 4 Now guarda su configuración, caché y trazas en `/data/p4ncloud/`:

| Archivo | Contenido |
| --- | --- |
| `settings.cfg` / `stream_settings.json` | Preferencias persistentes de vídeo, audio, red y región |
| `diagnostic.log` | Registro principal de arranque, sesión CloudMatch, WebRTC, audio y vídeo |
| `trace_boot.txt` | Tiempos por etapa de inicio hasta `APP_READY` |
| `trace_stream.txt` / `trace_stream.csv` | Hitos del stream y métricas por fotograma presentado |
| `last_stage.txt` | Último latido del bucle principal para diagnóstico de estabilidad |

## Compilar desde código fuente

Las herramientas externas no se incluyen en el repositorio (superan los 3 GB y tienen licencias propias). Colócalas en `tools/` (ignorado por `.gitignore`):

| Herramienta | Uso |
| --- | --- |
| **OpenOrbis PS4 Toolchain** | Compilador, cabeceras y enlazador para PS4 (`clang`, `ld`, `link.x`) |
| **LLVM-MinGW** | Utilidades POSIX, `make`, `ar` y compilación de pruebas en host |
| **CMake** | Configuración de bibliotecas nativas |
| **PortableGit** | Entorno POSIX para el script `configure` de FFmpeg |
| **.NET** | `PkgTool.Core.exe` para empaquetado y validación del `.pkg` |

Compilación en **PowerShell 7 (`pwsh`)**:

```powershell
. .\scripts\ps4-env.ps1
.\scriptsuild-ps4.ps1
```

El paquete final se genera en `build\ps4\IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg` tras pasar las auditorías (`audit-build.ps1`, `audit-navigation.ps1`, `audit-settings-layout.ps1`, `audit-translations.ps1`), las pruebas de host (`run-host-tests.ps1`) y la validación de `PkgTool.Core.exe`.

## Estructura del proyecto

```text
src/
  ps4/
    main.cpp                Bucle principal, entrada, sesión y coordinación
    ps4_runtime_abi.c       Capa de compatibilidad ABI de reloj y pthread en PS4
    ui/                     Interfaz modular en RAM (Biblioteca, Tienda, Configuración, Perfil, Acerca de, Menú en partida)
  opennow/
    gfn/                    Autenticación, catálogo GraphQL, regiones y sesiones CloudMatch
    webrtc/                 Negociación SDP/ICE, transporte RTP/NACK/REMB y canales de entrada
    stream/                 Videodec2 HW, parser H.264 SPS, escalador SSE2, AudioPipeline y VideoOut
  third_party/              Dependencias vendored (FFmpeg, libpeer, usrsctp, libsrtp, mbedTLS, Opus, cJSON, jansson, OpenGNM)
assets/                     Logo, icono (`p4n_icon.png`) y recursos gráficos
scripts/                    Compilación, auditorías y pruebas de host
tests/                      Pruebas unitarias ejecutables en PC
```

## Licencia, créditos y referencias

**Play 4 Now** se distribuye bajo la licencia **GNU General Public License v3.0 (`GPL-3.0-only`)**. Consulta `LICENSE` y `THIRD_PARTY_NOTICES.md` para los avisos completos.

### Proyectos en los que se basa y referencias directas

- **[OpenCloudGaming / OpenNOW](src/opennow/LICENSE) y AJ-GeforceNow-PS4 (`AJfiles`)** *(Licencia MIT)* — Base original del cliente GeForce NOW para PS4: autenticación, catálogo GraphQL, negociación CloudMatch, sesiones WebRTC y estructura inicial.
- **[PSBox Cloud Gaming](https://github.com/RafaelNGP/psbox-cloud-gaming)** de **RafaelNGP** *(GPL-3.0-or-later)* — Referencia visual y modular de la interfaz en RAM, decodificación hardware `libSceVideodec2`, escalador/conversor SSE2 NV12, correcciones de reloj/sistema PS4, `sceGnmSubmitDone()` y capa ABI de `pthread`.
- **[XCloud4](https://github.com/asp11edgr/XCloud4)** de **asp11edgr** *(GPL-3.0-only)* — Corrección ABI `pthread_once`/`pthread_mutexattr`, parser H.264 SPS (`stream_sps.c`), conversión SSE2 paralela en franjas, presentación `FLIP_HSYNC` en `VideoOut`, control de `NACK`, estimador `REMB` y ajuste de búferes UDP.

### Tecnologías y bibliotecas de terceros

OpenOrbis PS4 Toolchain, WebRTC (`libpeer`, `usrsctp`, `libsrtp`, `mbedTLS`), FFmpeg (`libavcodec`/`libavutil`), Opus, SDL2, `stb` (`stb_image`/`stb_truetype`), `qrcodegen`, `cJSON`, `jansson` y OpenGNM.
