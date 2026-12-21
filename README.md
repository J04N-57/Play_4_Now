# Play 4 Now (v1.29)

[English](#english) · [Español](#español)

---

<a id="english"></a>

## English

Native homebrew **GeForce NOW** client for **PlayStation 4** (Fat, Slim, and Pro with GoldHEN), written in C/C++20 on top of **OpenOrbis**.

It is not a browser or a web wrapper: it natively implements QR code login, localized GraphQL catalog browsing, CloudMatch queue management, WebRTC signaling, hardware H.264 video decoding (`libSceVideodec2`), direct screen output (`libSceVideoOut` 1080p60 with 4 VSYNC buffers and 3-stripe SSE2 conversion), native microphone (`libSceAudioIn`), DualShock 4 gyro aiming, and low-latency input over PR-SCTP.

---

### Key Features (v1.29)

* **Hardware 1080p60 streaming with RTCP TWCC & automatic PLI recovery:** H.264 decoding via `libSceVideodec2` with dynamic SPS parser (`stream_sps.c`) and automatic FFmpeg fallback; direct `libSceVideoOut` presentation with 4 linear VSYNC-synchronized buffers (`equeue_vsync`) and 3-stripe SIMD SSE2 NV12 → BGRA conversion. Includes native **RTCP TWCC (`transport-cc`, `PT=205/FMT=15`)** feedback every 50 ms with `a=bwe.useOwdCongestionControl:1`, **automatic PLI keyframe recovery** on RTP packet drops (`rtp_damage`), and **15–45 Mbps proportional bitrate scaling** (`15/20/25/30/35/40/45 Mbps`).
* **Native PS4 microphone:** real capture via `libSceAudioIn` (DualShock 4 headset or USB), 48 kHz resampling, 10 ms Opus frames over SRTP, automatic system mute detection, and live VU meter in the side menu.
* **DualShock 4 gyro aiming (PSBox-style):** *Hold* mode with rebindable button (`L2` by default), *Player Space* projection with real gravity, closed-loop **SO(3)** orientation tracking with automatic rebase on right-stick movement, smart pause when using the right stick (`> 0.12`) or mouse/touchpad (~120 ms cooldown + ~60 ms *smoothstep* ramp), 4 stick response curves (**Linear**, **Smooth**, **Exponential**, **Shooter ADS**), Right Stick or 1:1 Mouse output, and variance-based flat-surface calibration.
* **Modular RAM UI (1080p & 720p) with responsive 60 FPS navigation:**
  * **Fluid DualShock 4 controls:** 45 ms vertical/horizontal navigation debounce, progressive auto-repeat on both D-pad and left stick (`230 ms` initial delay, `80 ms` repeat), consistent `L1`/`R1` tab switching across all main tabs, and 1:1 rendering/cache optimizations.
  * **Membership tier badges & queue gating:** displays **`PREMIUM`** / **`ULTIMATE`** badges on covers (Library, Store) and Game Detail (mapped from NVIDIA's `minimumMembershipTierLabel` and `UNPLAYABLE_DUE_TO_UPGRADE`), blocking queue launches when the account's plan does not meet the minimum requirement.
  * **Library:** **7-column** cover grid automatically sorted by last played, vector store logos (Steam, Epic, Xbox, Ubisoft, GOG, EA, Battle.net), persistent RGB565 disk cache (`.t565`), and dynamic panoramic backdrop.
  * **Store:** taller GeForce NOW-style rotating featured banner (showing 1 grid row underneath, collapsing to 3 rows on scroll) prioritizing recent/featured games with panoramic art, category filtering, **instant live search**, multi-store QR selector, queue lock for unowned paid titles, and **direct Free-to-Play claiming** inside the app.
  * **GeForce NOW-style Game Detail & Queue:** dedicated GraphQL detail fetch (`FetchGameDetail`) with localized synopsis, **Screenshots** strip with full-screen Lightbox viewer, seamless full-width background shading, controller / keyboard-and-mouse support badges, and a clean left-aligned queue screen.
* **In-game side menu, floating HUD & custom Virtual Keyboard:** 3-tab side overlay that **stays responsive even during heavy packet loss** (`RefreshMenuOverlayIfStalled`), real-time telemetry HUD, and lightweight ES/EN virtual keyboard emulating physical keyboard events without pausing the game.
* **Active session resume & GitHub update scanner:** return to the catalog while keeping your cloud session alive and check for newer GitHub Releases from **Settings** (semantic version comparison).

---

### Installation & Updating on PS4

1. Download **`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`** from the [Releases](../../releases) page.
2. Copy it to an exFAT USB drive and install it from **GoldHEN → Debug Settings → Package Installer** (or via FTP/RPI).
3. If updating from an earlier version with Title ID **`JOAN00001`** (`v1.24+`), install the `.pkg` directly over the existing one: your signed-in session, settings, favorites, and claimed Free-to-Play games in `/data/p4ncloud/` are preserved.

---

### Mini-Guide: Using the In-Game Side Menu

During any streaming session you can open the side menu without losing video or closing your session.

#### Opening & Closing

| Action | DualShock 4 Shortcut |
| :--- | :--- |
| **Open / close side menu** | **`L3` + `△`** · **`OPTIONS` + Touchpad click** · or **swipe down / left** on the touchpad (in *Gestures* mode) |
| **Open custom virtual keyboard (in-game)** | **Swipe up** on the touchpad (*Gestures* mode) · **`OPTIONS` + swipe up** (any mode) · or via Side Menu → *General → Virtual keyboard* |
| **Emergency force exit** | Hold **`L3` + `△` + `OPTIONS`** for 2 seconds (terminates the cloud session and returns to the menu) |

#### Navigating the Side Menu

* **`↑` / `↓` (D-pad or left stick):** move between rows.
* **`L1` / `R1`:** switch between the 3 tabs (**General** · **Controls** · **Shortcuts**).
* **`✕`:** activate an item or open the **floating picker** on multi-value settings (sharpness, touchpad mode, deadzone, or gyro sensitivity).
* **`←` / `→`:** quick-adjust configurable rows directly without opening the picker.
* **`○`:** close the floating picker or close the side menu and return to the game.

#### What Each Tab Includes

* **Header (always visible):** playtime vs. your GeForce NOW tier session limit, plus live telemetry (resolution, FPS, bitrate, RTT, packet loss, and frametime mini-graph).
* **1. General:**
  * **Resume game:** closes the menu and returns control to the game.
  * **Virtual keyboard:** opens the compact ES/EN bottom-strip keyboard (`□` Backspace, `△` Space, `L2` Shift, `R2` Enter, `L1`/`R1` Symbols/`F1–F12` layer, `○` Close, and `Ctrl`/`Alt`/`Win` modifiers).
  * **Microphone (Headset / USB):** toggle or mute your live mic with an active signal VU meter.
  * **On-screen floating HUD:** toggle the compact corner overlay for FPS, network, and latency.
  * **Live sharpening:** adjust sharpening (*Off / Low / Medium / High*) without leaving the game.
  * **Return to catalog (keep session):** exit to the UI while keeping the game running on GeForce NOW so you can resume without queuing.
  * **End GFN session:** completely closes the session on NVIDIA servers (requires **double `✕` press** to prevent accidental exits).
* **2. Controls:**
  * **Touchpad mode:** switch between *Menu gestures* and *Touchpad mouse* (ideal for PC launchers/menus; touchpad click acts as left mouse button).
  * **Touchpad open gesture:** choose which gestures open the menu (*Down + Left*, *Down only*, *Left only*, or *Off*).
  * **DualShock 4 vibration:** enable or disable controller rumble.
  * **Stick deadzone:** adjust analog deadzone (`0%` to `20%`) live.
  * **Gyro (hold), Sensitivity & Output:** toggle gyro, adjust sensitivity (`20%`–`300%`), and switch between *Right Stick* or *Mouse (1:1)* on the fly. *(Flat-surface calibration, response curve, and hold button binding are in **Settings → Gyroscope (DS4)**.)*
* **3. Shortcuts:** send PC key combinations directly to the game or launcher (auto-closes the menu when triggered):
  * **Steam Overlay (`Shift + Tab`)** · **Ubisoft Connect Overlay (`Shift + F2`)**.

---

### Console Logs & Storage

Play 4 Now stores its configuration, cache, and diagnostics in `/data/p4ncloud/`:

| File / Folder | Contents |
| :--- | :--- |
| `settings.cfg` / `stream_settings.json` | Persistent video, audio, network, region, microphone, and gyro preferences |
| `favorites.cfg` / `claimed_f2p.cfg` | Favorites and claimed Free-to-Play games in Your Library |
| `covers/` | Persistent disk cache of pre-scaled RGB565 thumbnails (`.t565`, LRU pruned at 200 MiB) |
| `diagnostic.log` | Main log for startup, CloudMatch, WebRTC, audio, mic, gyro, and video |
| `trace_boot.txt` / `last_stage.txt` | Startup stage timings and latest main-loop heartbeat |

---

### Building from Source (Windows / PowerShell 7)

Requirements: **PowerShell 7 (`pwsh`)** and the **OpenOrbis PS4** toolchain configured under `tools/`.

```powershell
Set-Location C:\Dev\Play_4_Now
. .\scripts\ps4-env.ps1
.\scripts\build-ps4.ps1 -Clean
```

The final package is generated at `build\ps4\IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg` after passing the 4 automated audits (`audit-build.ps1`, `audit-navigation.ps1`, `audit-settings-layout.ps1`, `audit-translations.ps1`), C++20 host unit tests (`run-host-tests.ps1`), and `PkgTool.Core.exe` validation.

---

### Project Structure

```text
src/
  ps4/
    main.cpp                Main loop, input, session, live search, and coordination
    gyro_aim.{hpp,cpp}      DS4 gyro aiming engine (Player-Space + SO(3))
    ps4_runtime_abi.c       PS4 clock & pthread ABI compatibility layer
    ui/                     Modular RAM UI (Library, Store, Game Detail, Settings,
                            Account, About, Queue, HUD, Side Menu & Virtual Keyboard)
  opennow/
    gfn/                    Auth, localized GraphQL catalog/detail, regions & CloudMatch
    webrtc/                 SDP/ICE negotiation, RTP/NACK/REMB transport & input channels
    stream/                 HW Videodec2, H.264 SPS parser, SSE2 scaler, AudioPipeline,
                            AudioInputPipeline (libSceAudioIn) & PS4VideoOutRenderer (4 buffers)
  third_party/              Vendored dependencies (FFmpeg, libpeer-orbis, usrsctp, libsrtp,
                            mbedTLS, Opus, cJSON, jansson, OpenGNM)
assets/                     Logo, icon (`p4n_icon.png`), fonts & TLS CA bundle
scripts/                    Build, audit, and host test scripts
tests/                      C++20 host unit tests runnable on PC
```

---

### License, Credits & References

**Play 4 Now** is an independent homebrew project with no affiliation, endorsement, or sponsorship from NVIDIA Corporation or Sony Interactive Entertainment. It is distributed under the **GNU General Public License v3.0 (`GPL-3.0-only`)**. See `LICENSE` and `THIRD_PARTY_NOTICES.md` for full notices.

* **[OpenCloudGaming / OpenNOW](src/opennow/LICENSE) & AJ-GeforceNow-PS4 (AJfiles)** *(MIT)* — Original GeForce NOW PS4 client foundation: authentication, GraphQL catalog, CloudMatch negotiation, and WebRTC sessions.
* **[PSBox Cloud Gaming](https://github.com/RafaelNGP/psbox-cloud-gaming)** by **RafaelNGP** *(GPL-3.0-or-later)* — Modular RAM UI visual reference, `libSceVideodec2` hardware decoding, SSE2 NV12 scaler/converter, clock/pthread ABI fixes, `sceGnmSubmitDone()`, and *Player Space* + SO(3) gyro aiming algorithm (`src/input/gyro.{h,cpp}`).
* **[XCloud4](https://github.com/asp11edgr/XCloud4)** by **asp11edgr** *(GPL-3.0-only)* — `pthread_once`/`pthread_mutexattr` ABI fixes, H.264 SPS parser (`stream_sps.c`), striped SSE2 conversion, NACK handling, REMB estimator, and UDP buffer tuning.

---

<a id="español"></a>

## Español

Cliente homebrew nativo de **GeForce NOW** para **PlayStation 4** (Fat, Slim y Pro con GoldHEN), escrito en C/C++20 sobre **OpenOrbis**.

No es un navegador ni un envoltorio web: implementa de forma nativa el inicio de sesión por código QR, catálogo GraphQL localizado, gestión de colas CloudMatch, señalización WebRTC, decodificación de vídeo H.264 por hardware (`libSceVideodec2`), salida directa a pantalla (`libSceVideoOut` 1080p60 con 4 búferes VSYNC y conversión SSE2 en 3 franjas), micrófono nativo (`libSceAudioIn`), apuntado por giroscopio del DualShock 4 y entrada de baja latencia por PR-SCTP.

---

### Características principales (v1.29)

* **Streaming 1080p60 por hardware con RTCP TWCC y recuperación PLI automática:** decodificación H.264 mediante `libSceVideodec2` con parser SPS dinámico (`stream_sps.c`) y respaldo automático a FFmpeg; presentación directa `libSceVideoOut` con 4 búferes lineales sincronizados a VSYNC (`equeue_vsync`) y conversión NV12 → BGRA SIMD SSE2 en 3 franjas. Incluye soporte nativo **RTCP TWCC (`transport-cc`, `PT=205/FMT=15`)** cada 50 ms con `a=bwe.useOwdCongestionControl:1`, **recuperación automática por keyframe (`PLI`)** ante pérdida RTP (`rtp_damage`) y **escalado proporcional de bitrate `15–45 Mbps`** (`15/20/25/30/35/40/45 Mbps`).
* **Micrófono nativo en PS4:** captura real con `libSceAudioIn` (headset en DualShock 4 o USB), remuestreo a 48 kHz, tramas Opus de 10 ms sobre SRTP, detección automática de silencio del sistema y vúmetro en vivo en el menú lateral.
* **Apuntado por giroscopio DualShock 4 (estilo PSBox):** modo *Mantener* con botón asignable en escucha (`L2` por defecto), proyección *Player Space* con gravedad real, seguimiento de postura en lazo cerrado **SO(3)** con *rebase* automático al mover el pulgar derecho, pausa inteligente al usar stick derecho (`> 0,12`) o ratón/panel táctil (*cooldown* ~120 ms + rampa *smoothstep* ~60 ms), 4 curvas de respuesta de stick (**Lineal**, **Suave**, **Exponencial**, **Shooter ADS**), salida como Joystick derecho o Ratón 1:1 y calibración guiada en reposo por varianza.
* **Interfaz modular en RAM (1080p y 720p) con navegación fluida a 60 FPS:**
  * **Controles DualShock 4 optimizados:** *debounce* de navegación reducido a **45 ms**, auto-repetición progresiva en cruceta y stick izquierdo (`230 ms` inicial, `80 ms` continuo), cambio de pestañas consistente con `L1`/`R1` en todo el menú principal y optimizaciones de renderizado/caché 1:1.
  * **Insignias de plan requerido y bloqueo de cola:** muestra **`PREMIUM`** / **`ULTIMATE`** en las portadas (Biblioteca, Tienda) y Ficha de Detalle (mapeado desde `minimumMembershipTierLabel` y `UNPLAYABLE_DUE_TO_UPGRADE`), bloqueando la entrada en cola si la cuenta no cumple el plan mínimo.
  * **Biblioteca:** cuadrícula de **7 portadas horizontales** ordenada automáticamente por último juego jugado, logos vectoriales de tiendas (Steam, Epic, Xbox, Ubisoft, GOG, EA, Battle.net), caché persistente RGB565 (`.t565`) y fondo panorámico dinámico.
  * **Tienda:** banner destacado rotativo estilo GeForce NOW más alto (1 sola fila visible debajo; al desplazarse desaparece y vuelve a 3 filas), priorizando títulos recientes/destacados con arte panorámico, categorías, **búsqueda inmediata en vivo**, selector multi-tienda con QR, bloqueo de cola en juegos de pago no poseídos y **reclamo directo de juegos Free-to-Play**.
  * **Ficha de Detalle estilo GeForce NOW y Cola:** consulta GraphQL dedicada (`FetchGameDetail`) con descripción oficial en el idioma de la interfaz (ES/EN), franja inferior de **Capturas del juego** con visor *Lightbox*, sombreado continuo sin cortes visibles, iconos de **Mando** y **Teclado y ratón**, y pantalla de cola limpia alineada a la izquierda.
* **Menú lateral, HUD flotante y Teclado virtual propio en partida:** panel lateral de 3 pestañas que **responde incluso con pérdida de paquetes** (`RefreshMenuOverlayIfStalled`), HUD de telemetría real y teclado virtual ligero ES/EN que emula un teclado físico sin pausar el juego.
* **Reanudación de sesiones activas y escáner de actualizaciones:** permite volver al catálogo manteniendo viva tu partida en la nube y comprobar nuevas versiones en GitHub Releases desde **Configuración** (comparación semántica de versión).

---

### Instalación y actualización en PS4

1. Descarga **`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`** desde la sección [Releases](../../releases).
2. Cópialo a un USB en formato exFAT y ejecútalo desde **GoldHEN → Debug Settings → Package Installer** (o vía FTP/RPI).
3. Si actualizas desde una versión anterior con Title ID **`JOAN00001`** (`v1.24+`), instala el `.pkg` directamente encima: tu sesión iniciada, ajustes, favoritos y juegos Free-to-Play reclamados en `/data/p4ncloud/` se conservan intactos.

---

### Miniguía: cómo usar el menú lateral en partida

Durante cualquier partida en streaming puedes abrir el menú lateral sin perder el vídeo ni cerrar tu sesión.

#### Cómo abrir y cerrar

| Acción | Atajo con DualShock 4 |
| :--- | :--- |
| **Abrir / cerrar el menú lateral** | **`L3` + `△`** · **`OPTIONS` + clic en Panel táctil** · o **deslizar abajo / izquierda** en el panel táctil (en modo *Gestos*) |
| **Abrir teclado virtual propio (en partida)** | **Deslizar hacia arriba** en el panel táctil (modo *Gestos*) · **`OPTIONS` + deslizar hacia arriba** (cualquier modo) · o desde el menú lateral → *General → Teclado virtual* |
| **Salida forzada de emergencia** | Mantener **`L3` + `△` + `OPTIONS`** durante 2 segundos (cierra la sesión en la nube y vuelve al menú) |

#### Navegación dentro del menú lateral

* **`↑` / `↓` (cruceta o stick izquierdo):** moverte entre las filas.
* **`L1` / `R1`:** cambiar entre las 3 pestañas (**General** · **Controles** · **Atajos**).
* **`✕`:** activar una opción o abrir el **menú de selección flotante** en ajustes con varios valores (como nitidez, modo táctil, zona muerta o sensibilidad del giroscopio).
* **`←` / `→`:** ajuste rápido directo en filas configurables sin abrir el selector.
* **`○`:** cerrar el selector flotante o cerrar el menú lateral y volver al juego.

#### Qué incluye cada pestaña

* **Cabecera (siempre visible):** tiempo jugado frente al límite automático de tu suscripción de GeForce NOW y telemetría en vivo (resolución, FPS, bitrate, RTT, pérdida y minigráfica de *frametime*).
* **1. General:**
  * **Reanudar juego:** cierra el menú y devuelve el control al juego.
  * **Teclado virtual:** abre el teclado compacto ES/EN en la franja inferior (soporta `□` Borrar, `△` Espacio, `L2` Mayús, `R2` Intro, `L1`/`R1` capa Símbolos/`F1–F12`, `○` Cerrar y teclas `Ctrl`/`Alt`/`Win`).
  * **Micrófono (Headset / USB):** activa o silencia tu micrófono en vivo con barra vúmetro de señal.
  * **HUD flotante en pantalla:** activa o desactiva el contador compacto de FPS, red y latencia en una esquina.
  * **Realce de nitidez en vivo:** ajusta el filtro de nitidez (*Desactivado / Suave / Medio / Alto*) sin salir de la partida.
  * **Volver al catálogo (mantener sesión):** sale a la interfaz manteniendo el juego abierto en GeForce NOW para poder reanudarlo después sin cola.
  * **Finalizar sesión GFN:** cierra por completo la sesión en los servidores de NVIDIA (requiere **doble pulsación de `✕`** para evitar cierres accidentales).
* **2. Controles:**
  * **Modo del panel táctil:** alterna entre *Gestos de menú* y *Ratón táctil* (ideal para menús o launchers de PC; el clic del panel actúa como clic izquierdo).
  * **Gesto de apertura táctil:** elige qué gestos abren el menú (*Abajo + Izq.*, *Solo abajo*, *Solo izquierda* o *Desactivado*).
  * **Vibración DualShock 4:** activa o desactiva los motores del mando.
  * **Zona muerta sticks:** ajusta la zona muerta de los joysticks (`0%` a `20%`) en vivo.
  * **Giroscopio (mantener), Sensibilidad y Salida:** enciende o apaga el giroscopio, ajusta su sensibilidad (`20%`–`300%`) y cambia entre *Joystick derecho* o *Ratón (1:1)* en caliente. *(La calibración en mesa, la curva de stick y la asignación de botón están en **Configuración → Giroscopio (DS4)**.)*
* **3. Atajos:** envía combinaciones de PC directamente al juego o launcher (cierra el menú automáticamente al disparar el atajo):
  * **Overlay de Steam (`Shift + Tab`)** · **Overlay Ubisoft Connect (`Shift + F2`)**.

---

### Registros y almacenamiento en consola

Play 4 Now guarda su configuración, caché y diagnósticos en `/data/p4ncloud/`:

| Archivo / Carpeta | Contenido |
| :--- | :--- |
| `settings.cfg` / `stream_settings.json` | Preferencias persistentes de vídeo, audio, red, región, micrófono y giroscopio |
| `favorites.cfg` / `claimed_f2p.cfg` | Favoritos y juegos Free-to-Play reclamados en Tu Biblioteca |
| `covers/` | Caché persistente en disco con miniaturas pre-escaladas RGB565 (`.t565`, poda LRU a 200 MiB) |
| `diagnostic.log` | Registro principal de arranque, CloudMatch, WebRTC, audio, micrófono, giroscopio y vídeo |
| `trace_boot.txt` / `last_stage.txt` | Tiempos por etapa de arranque y último latido del bucle principal |

---

### Compilación desde código fuente (Windows / PowerShell 7)

Requisitos: **PowerShell 7 (`pwsh`)** y el toolchain **OpenOrbis PS4** configurado en `tools/`.

```powershell
Set-Location C:\Dev\Play_4_Now
. .\scripts\ps4-env.ps1
.\scripts\build-ps4.ps1 -Clean
```

El paquete final se genera en `build\ps4\IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg` tras aprobar las 4 auditorías automáticas (`audit-build.ps1`, `audit-navigation.ps1`, `audit-settings-layout.ps1`, `audit-translations.ps1`), las pruebas unitarias C++20 en PC (`run-host-tests.ps1`) y la validación de `PkgTool.Core.exe`.

---

### Estructura del proyecto

```text
src/
  ps4/
    main.cpp                Bucle principal, entrada, sesión, búsqueda en vivo y coordinación
    gyro_aim.{hpp,cpp}      Motor de apuntado por giroscopio DS4 (Player-Space + SO(3))
    ps4_runtime_abi.c       Capa de compatibilidad ABI de reloj y pthread en PS4
    ui/                     Interfaz modular en RAM (Biblioteca, Tienda, Detalle, Configuración,
                            Perfil, Acerca de, Cola, HUD, Menú lateral y Teclado virtual)
  opennow/
    gfn/                    Autenticación, catálogo/detalle GraphQL localizado, regiones y CloudMatch
    webrtc/                 Negociación SDP/ICE, transporte RTP/NACK/REMB y canales de entrada
    stream/                 Videodec2 HW, parser H.264 SPS, escalador SSE2, AudioPipeline,
                            AudioInputPipeline (libSceAudioIn) y PS4VideoOutRenderer (4 búferes)
  third_party/              Dependencias vendored (FFmpeg, libpeer-orbis, usrsctp, libsrtp,
                            mbedTLS, Opus, cJSON, jansson, OpenGNM)
assets/                     Logo, icono (`p4n_icon.png`), fuentes y bundle TLS
scripts/                    Compilación, auditorías y pruebas de host
tests/                      Pruebas unitarias C++20 ejecutables en PC
```

---

### Licencia, créditos y referencias

**Play 4 Now** es un proyecto homebrew independiente sin afiliación, respaldo ni patrocinio de NVIDIA Corporation ni de Sony Interactive Entertainment. Se distribuye bajo la licencia **GNU General Public License v3.0 (`GPL-3.0-only`)**. Consulta `LICENSE` y `THIRD_PARTY_NOTICES.md` para los avisos completos.

* **[OpenCloudGaming / OpenNOW](src/opennow/LICENSE) y AJ-GeforceNow-PS4 (AJfiles)** *(MIT)* — Base original del cliente GeForce NOW para PS4: autenticación, catálogo GraphQL, negociación CloudMatch y sesiones WebRTC.
* **[PSBox Cloud Gaming](https://github.com/RafaelNGP/psbox-cloud-gaming)** de **RafaelNGP** *(GPL-3.0-or-later)* — Referencia visual y modular de interfaz en RAM, decodificación hardware `libSceVideodec2`, escalador/conversor SSE2 NV12, correcciones ABI de reloj/pthread, `sceGnmSubmitDone()` y algoritmo de apuntado por giroscopio *Player Space* + SO(3) (`src/input/gyro.{h,cpp}`).
* **[XCloud4](https://github.com/asp11edgr/XCloud4)** de **asp11edgr** *(GPL-3.0-only)* — Corrección ABI `pthread_once`/`pthread_mutexattr`, parser H.264 SPS (`stream_sps.c`), conversión SSE2 en franjas, control NACK, estimador REMB y ajuste de búferes UDP.
