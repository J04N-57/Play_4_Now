# Historial de cambios (Changelog) — Play 4 Now

Todos los cambios relevantes de **Play 4 Now** desde la publicación inicial en GitHub (`v1.24.1`) hasta **`v1.29`**.

---

## [v1.29] — 2026-12-21

Actualización centrada en el soporte **RTCP TWCC (`transport-cc`)**, la recuperación automática por keyframe (`PLI`) ante pérdida RTP, el escalado proporcional de bitrate **15–45 Mbps**, las insignias y bloqueo por plan (**`PREMIUM`** / **`ULTIMATE`**), el banner ampliado en Tienda y el menú lateral independiente de la pérdida de paquetes (`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`, `param.sfo` `01.29`).

### Red, vídeo y estabilidad en streaming
* **Soporte RTCP TWCC (`transport-cc`) en `libpeer-orbis`:** añadida medición de llegada en microsegundos (`ports_get_monotonic_time_us`), extracción de cabecera de extensión RTP 1-byte (`0xBEDE`) y 2-byte (`0x1000`) (`rtcp_extract_twcc_seq`), ventana de seguimiento de 128 paquetes (`rtcp_twcc_record`) y generación de feedback RTCP `PT=205 / FMT=15` (`rtcp_get_twcc_feedback`).
* **Envío periódico cifrado DTLS-SRTP:** `peer_connection_set_twcc_ext_id` y `peer_connection_maybe_send_video_twcc` envían feedback cada **50 ms** (o al acumular 64 paquetes / salto de ventana).
* **Negociación WebRTC y NVST SDP:** `negotiation.cpp` detecta `a=extmap:<id> ...transport-wide-cc-extensions` en `m=video` y añade `a=rtcp-fb:<pt> transport-cc` + `a=extmap:<id>` en la respuesta; `nvst_sdp.cpp` reactiva `a=bwe.useOwdCongestionControl:1`.
* **Recuperación automática `PLI` ante pérdida RTP:** `maybe_recover_rtp_damage()` en `media.cpp` ahora llama a `request_keyframe("rtp_damage")` (con *cooldown* de `2 s`) para evitar acumulación de corrupción visual/pantalla verde-amarilla en `Videodec2`.
* **Escalado proporcional de bitrate `15–45 Mbps`:** escalones `15, 20, 25, 30, 35, 40 y 45 Mbps` en `src/ps4/main.cpp` y fórmulas proporcionales sin topes fijos en `nvst_sdp.cpp`.

### Interfaz, Tienda, planes y menú lateral
* **Insignias y bloqueo por plan (`PREMIUM` / `ULTIMATE`):** mapeo de `minimumMembershipTierLabel` (incluyendo `"Premium"`) y `UNPLAYABLE_DUE_TO_UPGRADE` en `catalog.cpp` (con renovación de cachés `v9`/`v7` y consulta en `FetchGameDetail`), insignias en portadas de Biblioteca/Tienda y bloqueo de cola en Ficha de Detalle y `startGameByCatalogIndex()`.
* **Banner de Tienda ampliado:** altura incrementada a `sy(480)` con degradado continuo, 1 sola fila visible debajo (al bajar vuelve a 3 filas) y mejor selección evitando el orden numérico/alfabético inicial.
* **Menú lateral independiente de la pérdida de paquetes:** añadido `PS4VideoOutRenderer::RefreshMenuOverlayIfStalled()` para presentar el menú aunque no lleguen frames nuevos de vídeo.
* **Limpieza de atajos en menú lateral:** retirados los 3 atajos sin efecto (*Teclado Steam*, *Botón Guía* y *Modo Ubisoft Connect `Alt+F2`*); quedan **Overlay de Steam (`Shift+Tab`)** y **Overlay Ubisoft Connect (`Shift+F2`)**.
* **Escáner de actualizaciones de GitHub mejorado:** comparación semántica (`IsNewerReleaseTag`), `updateStateMutex` y refresco inmediato (`markP4nUiDirty`), en modo solo escaneo.

---

## [v1.28] — 2026-12-14

Actualización centrada en la fluidez de la interfaz en PS4, la navegación con DualShock 4 y el rediseño de la Ficha de Detalle al estilo GeForce NOW (`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`, `param.sfo` `01.28`).

### Nueva Ficha de Detalle de juegos
* **Descripción oficial del juego:** consulta GraphQL dedicada (`GfnClient::FetchGameDetail`) para mostrar la sinopsis del título (`longDescription` / `shortDescription`) bajo sus etiquetas de tienda y controles.
* **Franja de capturas de pantalla + Lightbox:** nueva sección inferior **"Capturas del juego"** con descarga/caché dedicada (`ImageSlotKind::Screenshot`) y visor ampliado a pantalla completa.
* **Sombreado y espaciado pulidos:** degradado de fondo continuo en todo el ancho de la pantalla sin cortes verticales visibles, mayor separación entre la descripción y los botones **Jugar / En favoritos**, y franja de capturas elevada respecto a la barra inferior.

### Fluidez de interfaz y navegación en PS4
* **Auto-repetición progresiva en cruceta y stick izquierdo:** soporte tanto en `scePad` como en el respaldo SDL (`230 ms` inicial, `80 ms` continuo) para desplazarse de forma fluida por cuadrículas y listas.
* **Menor latencia de desplazamiento:** reducido el *debounce* vertical y horizontal en `src/ps4/main.cpp` (`lastNavAt` y `lastHorizontalAt` a `45 ms`).
* **Navegación de pestañas con `L1` / `R1` corregida:** `L1` (izquierda) y `R1` (derecha) alternan de forma consistente entre Biblioteca, Tienda, Ajustes, Cuenta y Acerca de.
* **Optimizaciones de renderizado 1:1:** ajustes en `ui_canvas`, `ui_font`, `ui_library_view` y `ui_store_view`, con compilación limpia bajo `-Wdouble-promotion -Werror`.

---

## [v1.27.1] — 2026-12-05

Actualización de mantenimiento e higiene arquitectónica (poda completa Nivel 2 sin cambios funcionales de comportamiento en partida).

### Mejoras de apuntado por giroscopio y limpieza de compilación
* **Pausa momentánea del giroscopio al mover stick derecho o ratón:** `src/ps4/gyro_aim.{hpp,cpp}` y `src/ps4/main.cpp` pausan automáticamente el giroscopio cuando el joystick derecho supera el umbral manual (`> 0,12`) o cuando se mueve un ratón USB / panel táctil en modo ratón, re-anclando la postura continuamente, esperando un *cooldown* de **~120 ms** al soltar y retomando con una rampa suave *smoothstep* de **~60 ms** para eliminar por completo los saltos de cámara.
* **Compilación limpia sin advertencias (`-Wnull-character`):** corregidos los 2 literales `'\0'` en `splitStoresField()` de `src/ps4/main.cpp`.

### Limpieza de repositorio y código muerto
* **Poda de `src/ps4/main.cpp` (~1837 líneas retiradas en Parte 3, más 94 líneas en Parte 2):** eliminado el bloque inalcanzable del motor gráfico SDL antiguo en `draw()`, las primitivas heredadas (`fill`, `fillAlpha`, `outline`, `drawLoadingBeam`, `textAlpha`, `qrCard`, `panel`, `updatePageTransition`), la lógica de pantallas retiradas (`adjust`, `drawAccountBadge`, `activateStreamMenu`, `consumeDisclaimerEvent`, `betaDisclaimerVisible`), los cargadores antiguos de portadas/QR (`loadCatalogCover`, `maintainCatalogCover`, `qrImages`, `freeQrTextures`), el estado obsoleto `catalogVisible[]` / `g_p4nLibraryRecentGames`, y reducida `translateUi()` a los 4 textos reales del respaldo SDL de error de stream.
* **Retirada de `ui_search_view.{hpp,cpp}`:** eliminada de `main.cpp`, `build-ps4.ps1`, `run-host-tests.ps1`, `audit-navigation.ps1` y `tests/ui_canvas_test.cpp` (la búsqueda vive integrada en `ui_store_view`).
* **Higiene de `src/opennow/` y respaldos (162 archivos retirados):** eliminados 67 respaldos temporales (`.pre*` y `src/ps4/main.txt`) y 95 archivos exclusivos de Nintendo Switch / Borealis / Deko3D / OpenGL que PS4 nunca compila, manteniendo intactos los 46 módulos activos de PS4 (`PS4VideoOutRenderer`, `PS4PigletVideoRenderer`, `videodec1/2_probe` y cabeceras compartidas).
* **Auditorías modernizadas:** actualizados `audit-build.ps1`, `audit-settings-layout.ps1` (validación directa de los 5 bloques y 22 ajustes de `ui_settings_view`), `audit-translations.ps1` (cobertura ES/EN de las 11 vistas modulares) y `audit-navigation.ps1`.

---

## [v1.27] — 2026-12-03

Versión mayor consolidada que reúne todas las mejoras de streaming, micrófono nativo, teclado virtual propio, giroscopio DualShock 4 y rediseño integral de interfaz desarrolladas entre `v1.25` y `v1.26.12` (paquete `IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`, `param.sfo` `01.27`).

### Interfaz, Biblioteca, Tienda, Ficha de Detalle y Cola
* **Biblioteca renovada (7 portadas por fila):** cuadrícula ampliada a **7 columnas** eliminando la fila *"Seguir jugando"* para dejar una única sección **Tu Biblioteca** ordenada automáticamente por el último juego jugado (`lastPlayed`).
* **Logos vectoriales de tiendas y fondo dinámico:** iconos limpios de **Steam, Epic Games, Xbox, Ubisoft, GOG, EA y Battle.net** sobre portadas y fichas, más fondo panorámico dinámico cacheado en `Canvas` que cambia al desplazarse entre portadas.
* **Descripciones en el idioma de la interfaz:** el catálogo GraphQL y el catálogo público ahora respetan el idioma configurado en Play 4 Now (`es_ES` / `en_US`) con cachés separados por idioma.
* **Banner destacado en Tienda estilo GeForce NOW:** carrusel superior rotativo con los juegos nuevos y destacados, título, tienda, botón verde **VER DETALLES**, flecha lateral y puntos indicadores.
* **Búsqueda inmediata sin esperar portadas:** filtrado instantáneo en memoria combinado con búsqueda paralela directa a GraphQL (`GetSearchFilterResults`) para encontrar cualquier juego aunque las portadas o el catálogo completo sigan descargando.
* **Multi-tienda, bloqueo de cola y reclamo de Free-to-Play:** la Ficha de Detalle lista **todas las tiendas disponibles** con selector interactivo de QR (`L1`/`R1` o `←`/`→`), muestra iconos de **Mando** y **Teclado y ratón**, bloquea la entrada en cola para juegos de pago que no posees (mostrando aviso para adquirirlo en tienda) y permite **reclamar juegos Free-to-Play** directamente desde la app (`/data/p4ncloud/claimed_f2p.cfg`).
* **Pantalla de cola limpia sin rebote:** detalles alineados a la izquierda con carátula a la derecha, retirados `Consultas:` y el nombre del nodo junto a la cola, y nueva barra de carga unidireccional continua sin rebote.

### Controles, Giroscopio DualShock 4 y Menú lateral en partida
* **Apuntado por giroscopio DualShock 4 (estilo PSBox):** motor `src/ps4/gyro_aim.{hpp,cpp}` con proyección *Player Space* por gravedad real (`pad.vel`, offset `0x1C`), lectura angular real (`pad.acell`, offset `0x28`), lazo cerrado **SO(3)** con *rebase* automático al mover el pulgar derecho, filtro *smoothstep* C1, suavizado exponencial invariante a `dt` (`5,8 ms` con reloj en microsegundos), 4 curvas de respuesta de stick (**Lineal**, **Suave**, **Exponencial**, **Shooter ADS**), salida como Joystick derecho o Ratón 1:1, botón *Mantener* reasignable en modo escucha (`L2` por defecto) y calibración guiada en mesa por varianza (con `350 ms` de asentamiento).
* **Teclado virtual propio en partida (ES / EN):** overlay ligero pre-renderizado en la franja inferior (`src/ps4/ui/ui_virtual_keyboard.{hpp,cpp}`) que sustituye al teclado nativo `sceImeDialog` en partida, emulando eventos físicos `down`/`up` (`VK` + `scancode` Set-1 + `Shift`/`Ctrl`/`Alt`/`Win`) con atajos rápidos DualShock 4 y distribución QWERTY español (con `Ñ`) o inglés.
* **Menú lateral pulido:** texto perfectamente centrado dentro de todas las píldoras, selectores modales flotantes para opciones múltiples, accesos rápidos de giroscopio en *Controles*, vúmetro de micrófono en *General* y retirada del selector redundante de dispositivo de entrada.

### Micrófono nativo, Red, Vídeo y Estabilidad PS4
* **Micrófono nativo extremo a extremo en GeForce NOW:** captura con `libSceAudioIn` a 16 kHz remuestreada a 48 kHz, tramas Opus de 10 ms (`SSRC=5`, `PT=111`) sobre SRTP, bloque SDP NVST `m=mic` completo y detección de silencio del sistema PS4 (`sceAudioInGetSilentState`).
* **Motor SCTP interno (`libpeer-orbis`) corregido:** ampliación a 16 streams, entrega ordenada RFC 4960 en `sid=0`, eco de handshake de 4 bytes (`0e 02 03 00`), `m=application 0 udp` y estabilidad bajo congestión UDP con 4 búferes VideoOut (`equeue_vsync`) a 1080p60 sin cierres ni cuelgues de SceShellUI.
* **Caché de portadas RGB565 (`.t565`) y HUD flotante moderno:** carga instantánea de portadas desde `/data/p4ncloud/covers/` (poda LRU 200 MiB), HUD flotante con fuente Gontserrat y métricas reales (FPS PS4 / NVIDIA, pérdida RTP, RTT, bitrate y servidor) y suavizado inteligente de saltos de cola (`QueuePositionSmoother`).

---

## [v1.24.1] — 2026-11-28

* Primer Release público oficial en GitHub bajo **GNU GPL v3.0 (`GPL-3.0-only`)** con identidad propia **`JOAN00001`** y almacenamiento en `/data/p4ncloud/`.
* Interfaz modular inicial sobre `p4n::ui::Canvas` (Biblioteca, Tienda, Configuración, Perfil, Acerca de y Menú lateral en partida), persistencia del buffer de audio hasta 20 ms y atribuciones completas en `THIRD_PARTY_NOTICES.md`.
