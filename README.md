# Play 4 Now (v1.27.1)

Cliente homebrew nativo de **GeForce NOW** para **PlayStation 4** (Fat, Slim y Pro con GoldHEN), escrito en C/C++20 sobre **OpenOrbis**.

No es un navegador ni un envoltorio web: implementa de forma nativa el inicio de sesión por código QR, catálogo GraphQL localizado, gestión de colas CloudMatch, señalización WebRTC, decodificación de vídeo H.264 por hardware (`libSceVideodec2`), salida directa a pantalla (`libSceVideoOut` 1080p60 con 4 búferes VSYNC y conversión SSE2 en 3 franjas), micrófono nativo (`libSceAudioIn`), apuntado por giroscopio del DualShock 4 y entrada de baja latencia por PR-SCTP.

---

## Características principales (v1.27.1)

* **Streaming 1080p60 por hardware:** decodificación H.264 mediante `libSceVideodec2` con parser SPS dinámico (`stream_sps.c`) y respaldo automático a FFmpeg; presentación directa `libSceVideoOut` con 4 búferes lineales sincronizados a VSYNC (`equeue_vsync`) y conversión NV12 → BGRA SIMD SSE2 en 3 franjas.
* **Micrófono nativo en PS4:** captura real con `libSceAudioIn` (headset en DualShock 4 o USB), remuestreo a 48 kHz, tramas Opus de 10 ms sobre SRTP, detección automática de silencio del sistema y vúmetro en vivo en el menú lateral.
* **Apuntado por giroscopio DualShock 4 (estilo PSBox):** modo *Mantener* con botón asignable en escucha (`L2` por defecto), proyección *Player Space* con gravedad real, seguimiento de postura en lazo cerrado **SO(3)** con *rebase* automático al mover el pulgar derecho, 4 curvas de respuesta de stick (**Lineal**, **Suave**, **Exponencial**, **Shooter ADS**), salida como Joystick derecho o Ratón 1:1 y calibración guiada en reposo por varianza.
* **Interfaz modular en RAM (1080p y 720p):**
  * **Biblioteca:** cuadrícula de **7 portadas horizontales** ordenada automáticamente por último juego jugado, logos vectoriales de tiendas (Steam, Epic, Xbox, Ubisoft, GOG, EA, Battle.net), caché persistente RGB565 (`.t565`) y fondo panorámico dinámico.
  * **Tienda:** banner rotativo de nuevos lanzamientos y destacados estilo GeForce NOW, categorías, **búsqueda inmediata en vivo** (local + GraphQL paralelo sin esperar portadas), selector multi-tienda con QR, bloqueo de cola en juegos de pago no poseídos y **reclamo directo de juegos Free-to-Play** desde la app.
  * **Ficha de Detalle y Cola:** descripciones en el idioma de la interfaz (ES/EN), iconos de **Mando** y **Teclado y ratón**, y pantalla de cola limpia alineada a la izquierda con barra de progreso continua sin rebote.
* **Menú lateral, HUD flotante y Teclado virtual propio en partida:** panel lateral de 3 pestañas, HUD de telemetría real (FPS, pérdida RTP, RTT, bitrate y nodo) y teclado virtual ligero ES/EN que emula un teclado físico (`VK` + `scancode` Set-1 + modificadores) sin pausar el juego.
* **Reanudación de sesiones activas:** permite volver al catálogo manteniendo viva tu partida en la nube y reconectar sin volver a hacer cola.

---

## Instalación y actualización en PS4

1. Descarga **`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`** desde la sección [Releases](../../releases).
2. Cópialo a un USB en formato exFAT y ejecútalo desde **GoldHEN → Debug Settings → Package Installer** (o vía FTP/RPI).
3. Si actualizas desde una versión anterior con Title ID **`JOAN00001`** (`v1.24+`), instala el `.pkg` directamente encima: tu sesión iniciada, ajustes, favoritos y juegos Free-to-Play reclamados en `/data/p4ncloud/` se conservan intactos.

---

## Miniguía: cómo usar el menú lateral en partida

Durante cualquier partida en streaming puedes abrir el menú lateral sin perder el vídeo ni cerrar tu sesión.

### Cómo abrir y cerrar

| Acción | Atajo con DualShock 4 |
| :--- | :--- |
| **Abrir / cerrar el menú lateral** | **`L3` + `△`** · **`OPTIONS` + clic en Panel táctil** · o **deslizar abajo / izquierda** en el panel táctil (en modo *Gestos*) |
| **Abrir teclado virtual propio (en partida)** | **Deslizar hacia arriba** en el panel táctil (modo *Gestos*) · **`OPTIONS` + deslizar hacia arriba** (cualquier modo) · o desde el menú lateral → *General → Teclado virtual* |
| **Salida forzada de emergencia** | Mantener **`L3` + `△` + `OPTIONS`** durante 2 segundos (cierra la sesión en la nube y vuelve al menú) |

### Navegación dentro del menú lateral

* **`↑` / `↓` (cruceta o stick izquierdo):** moverte entre las filas.
* **`L1` / `R1`:** cambiar entre las 3 pestañas (**General** · **Controles** · **Atajos**).
* **`✕`:** activar una opción o abrir el **menú de selección flotante** en ajustes con varios valores (como nitidez, modo táctil, zona muerta o sensibilidad del giroscopio).
* **`←` / `→`:** ajuste rápido directo en filas configurables sin abrir el selector.
* **`○`:** cerrar el selector flotante o cerrar el menú lateral y volver al juego.

### Qué incluye cada pestaña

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
  * **Teclado Steam (Big Picture)** · **Botón Guía / Big Picture** · **Overlay de Steam (`Shift + Tab`)** · **Modo Ubisoft Connect (`Alt + F2`)** · **Overlay Ubisoft Connect (`Shift + F2`)**.

---

## Registros y almacenamiento en consola

Play 4 Now guarda su configuración, caché y diagnósticos en `/data/p4ncloud/`:

| Archivo / Carpeta | Contenido |
| :--- | :--- |
| `settings.cfg` / `stream_settings.json` | Preferencias persistentes de vídeo, audio, red, región, micrófono y giroscopio |
| `favorites.cfg` / `claimed_f2p.cfg` | Favoritos y juegos Free-to-Play reclamados en Tu Biblioteca |
| `covers/` | Caché persistente en disco con miniaturas pre-escaladas RGB565 (`.t565`, poda LRU a 200 MiB) |
| `diagnostic.log` | Registro principal de arranque, CloudMatch, WebRTC, audio, micrófono, giroscopio y vídeo |
| `trace_boot.txt` / `last_stage.txt` | Tiempos por etapa de arranque y último latido del bucle principal |

---

## Compilación desde código fuente (Windows / PowerShell 7)

Requisitos: **PowerShell 7 (`pwsh`)** y el toolchain **OpenOrbis PS4** configurado en `tools/`.

```powershell
Set-Location C:\Dev\Play_4_Now
. .\scripts\ps4-env.ps1
.\scripts\build-ps4.ps1 -Clean
```

El paquete final se genera en `build\ps4\IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg` tras aprobar las 4 auditorías automáticas (`audit-build.ps1`, `audit-navigation.ps1`, `audit-settings-layout.ps1`, `audit-translations.ps1`), las pruebas unitarias C++20 en PC (`run-host-tests.ps1`) y la validación de `PkgTool.Core.exe`.

---

## Estructura del proyecto

```text
src/
  ps4/
    main.cpp                Bucle principal, entrada, sesión, búsqueda en vivo y coordinación
    gyro_aim.{hpp,cpp}      Motor de apuntado por giroscopio DS4 (Player-Space + SO(3))
    ps4_runtime_abi.c       Capa de compatibilidad ABI de reloj y pthread en PS4
    ui/                     Interfaz modular en RAM (Biblioteca, Tienda, Detalle, Configuración,
                            Perfil, Acerca de, Cola, HUD, Menú lateral y Teclado virtual)
  opennow/
    gfn/                    Autenticación, catálogo GraphQL localizado, regiones y CloudMatch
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

## Licencia, créditos y referencias

**Play 4 Now** es un proyecto homebrew independiente sin afiliación, respaldo ni patrocinio de NVIDIA Corporation ni de Sony Interactive Entertainment. Se distribuye bajo la licencia **GNU General Public License v3.0 (`GPL-3.0-only`)**. Consulta `LICENSE` y `THIRD_PARTY_NOTICES.md` para los avisos completos.

* **[OpenCloudGaming / OpenNOW](src/opennow/LICENSE) y AJ-GeforceNow-PS4 (AJfiles)** *(MIT)* — Base original del cliente GeForce NOW para PS4: autenticación, catálogo GraphQL, negociación CloudMatch y sesiones WebRTC.
* **[PSBox Cloud Gaming](https://github.com/RafaelNGP/psbox-cloud-gaming)** de **RafaelNGP** *(GPL-3.0-or-later)* — Referencia visual y modular de interfaz en RAM, decodificación hardware `libSceVideodec2`, escalador/conversor SSE2 NV12, correcciones ABI de reloj/pthread, `sceGnmSubmitDone()` y algoritmo de apuntado por giroscopio *Player Space* + SO(3) (`src/input/gyro.{h,cpp}`).
* **[XCloud4](https://github.com/asp11edgr/XCloud4)** de **asp11edgr** *(GPL-3.0-only)* — Corrección ABI `pthread_once`/`pthread_mutexattr`, parser H.264 SPS (`stream_sps.c`), conversión SSE2 en franjas, control NACK, estimador REMB y ajuste de búferes UDP.
