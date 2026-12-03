# Play 4 Now v1.27 — Cliente Nativo de GeForce NOW para PS4

Esta actualización supone el mayor salto desde `v1.24.1`, incorporando **micrófono nativo en PS4**, **apuntado por giroscopio estilo PSBox**, **teclado virtual propio en partida**, un **rediseño completo de Biblioteca, Tienda, Ficha de Detalle y Cola**, y mejoras profundas en estabilidad 1080p60 y baja latencia.

> **Paquete PS4:** `IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`  
> **Title ID:** `JOAN00001` · **Versión SFO:** `01.27` · **Datos:** `/data/p4ncloud/`

---

## Novedades principales respecto a v1.24.1

### 1. Rediseño de Biblioteca, Tienda, Detalle y Cola
* **Biblioteca en 7 columnas:** portadas más compactas en una sola cuadrícula **Tu Biblioteca** (sin la fila *"Seguir jugando"*), reorganizada automáticamente según tu último juego jugado, con **logos de tienda** en cada carátula y **fondo panorámico dinámico** al navegar.
* **Descripciones en tu idioma:** los metadatos y descripciones de juegos se solicitan ahora en el idioma de la interfaz (Español / Inglés).
* **Tienda con banner destacado estilo GeForce NOW:** carrusel panorámico superior con juegos nuevos/destacados, botón verde **VER DETALLES**, flecha lateral y puntos indicadores.
* **Búsqueda inmediata sin esperar portadas:** encuentra cualquier título al instante combinando filtrado local y búsqueda directa en GraphQL aunque las imágenes aún no se hayan descargado.
* **Multi-tienda, protección de cola y Free-to-Play:** la Ficha de Detalle muestra **todas las tiendas disponibles** con selector QR (`L1`/`R1`), iconos de **Mando** y **Teclado y ratón**, bloquea la cola en juegos de pago que no posees (mostrando aviso para adquirirlo en tienda) y permite **reclamar juegos Free-to-Play** directamente desde la app para añadirlos a Tu Biblioteca.
* **Pantalla de cola más limpia:** detalles alineados a la izquierda, sin `Consultas:` ni nombre de servidor junto a la cola, y **barra de carga continua sin rebote**.

### 2. Micrófono nativo PS4 en GeForce NOW
* Captura real con `libSceAudioIn` (headset conectado al DualShock 4 o micrófono USB), transmisión Opus 10 ms sobre SRTP validada de extremo a extremo dentro de GeForce NOW, control rápido en el menú lateral con **vúmetro en vivo** y detección de silencio del sistema PS4.

### 3. Apuntado por giroscopio DualShock 4 (motor estilo PSBox)
* Nuevo bloque **Giroscopio (DS4)** en Configuración y accesos rápidos en el menú lateral:
  * Activación en modo **Mantener** con botón asignable en escucha (`L2` por defecto).
  * Proyección **Player Space** usando la gravedad real del acelerómetro + lazo cerrado **SO(3)** con *rebase* automático al mover el stick derecho.
  * 4 curvas de respuesta de stick (**Lineal**, **Suave**, **Exponencial**, **Shooter ADS**), salida como **Joystick derecho** o **Ratón 1:1** y calibración guiada en mesa.

### 4. Teclado virtual propio en partida y mejoras del menú lateral
* Nuevo **teclado virtual ligero ES/EN** en la franja inferior que emula un teclado físico real (`VK` + `scancode` + `Shift`/`Ctrl`/`Alt`/`Win`, con `Ñ` en español y capa Símbolos/`F1–F12`) sin pausar el juego ni depender de `sceImeDialog`.
* Menú lateral rediseñado con texto centrado en píldoras, **selectores flotantes modales** para opciones múltiples y **HUD flotante moderno** (FPS PS4/NVIDIA, pérdida RTP, RTT, bitrate y servidor).

### 5. Rendimiento y estabilidad 1080p60
* Presentación directa `libSceVideoOut` con **4 búferes VSYNC** y conversión SSE2 en 3 franjas a 56–60 FPS estables.
* Caché de portadas en disco **RGB565 (`.t565`)** con carga en <1 ms y poda automática LRU.
* Motor SCTP interno corregido, suavizado inteligente de colas (`QueuePositionSmoother`) y cancelación instantánea sin bloqueos de SceShellUI.

---

## Miniguía rápida del menú lateral en partida

* **Abrir / cerrar el menú lateral:** pulsa **`L3` + `△`**, **`OPTIONS` + clic en Panel táctil** o **desliza abajo / izquierda** en el panel táctil (en modo *Gestos*).
* **Abrir el teclado virtual en partida:** **desliza hacia arriba** en el panel táctil (modo *Gestos*), mantén **`OPTIONS` + deslizar hacia arriba** (en cualquier modo) o elige *General → Teclado virtual*.
* **Moverte por el menú:** `↑`/`↓` elige fila · `L1`/`R1` cambia de pestaña (**General · Controles · Atajos**) · `✕` confirma o abre selector flotante · `←`/`→` ajusta valores rápido · `○` cierra y vuelve al juego.
* **Pestaña General:** *Reanudar juego*, *Teclado virtual*, *Micrófono* (con vúmetro), *HUD flotante*, *Realce de nitidez en vivo*, *Volver al catálogo (mantener sesión)* y *Finalizar sesión GFN* (doble pulsación de `✕`).
* **Pestaña Controles:** *Modo del panel táctil* (Gestos / Ratón táctil), *Gesto de apertura*, *Vibración DualShock 4*, *Zona muerta sticks* y accesos rápidos de *Giroscopio* (activar, sensibilidad y salida).
* **Pestaña Atajos:** *Teclado Steam (Big Picture)*, *Botón Guía*, *Overlay Steam (`Shift+Tab`)*, *Ubisoft Connect (`Alt+F2` / `Shift+F2`)*.
* **Salida forzada de emergencia:** mantén **`L3` + `△` + `OPTIONS`** durante 2 segundos.

---

## Cómo instalar o actualizar

1. Descarga **`IV0000-JOAN00001_00-PLAY4NOWPS400001.pkg`** de los adjuntos de este Release.
2. Instálalo en tu PS4 mediante **GoldHEN Package Installer**.
3. Si ya tenías `v1.24+` instalada, puedes instalar encima sin desinstalar: se conservan tu cuenta, configuración, favoritos y juegos Free-to-Play reclamados en `/data/p4ncloud/`.
