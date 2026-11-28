# Licencia, Créditos y Atribuciones de Terceros — Play 4 Now

**Play 4 Now** es un proyecto homebrew independiente, sin afiliación, respaldo ni patrocinio de NVIDIA Corporation ni de Sony Interactive Entertainment. Se distribuye bajo la **GNU General Public License v3.0 (`GPL-3.0-only`)** — consulta el texto completo en `LICENSE` en la raíz del repositorio.

## Proyectos base y referencias directas

- **OpenCloudGaming / OpenNOW (`src/opennow/`) y AJ-GeforceNow-PS4 (`AJfiles`)** — Licencia **MIT**, Copyright (c) 2026 OpenCloudGaming / contribuidores de AJ-GeforceNow-PS4. Base original del cliente de GeForce NOW para PlayStation 4 (autenticación, catálogo GraphQL, negociación CloudMatch, sesiones WebRTC y estructura inicial del proyecto). Se conserva el aviso original intacto en `src/opennow/LICENSE`.
- **PSBox Cloud Gaming** (<https://github.com/RafaelNGP/psbox-cloud-gaming>) — Copyright (C) 2026 RafaelNGP (`GPL-3.0-or-later`). Referencia visual y modular de la interfaz en RAM (estética oscura mate, lienzo RGBA y glifos de DualShock 4), decodificación por hardware con `libSceVideodec2`, escalador/conversor SSE2 NV12 (`src/display/display_ps4.cpp`), correcciones de reloj y sistema en PS4 (`clock_gettime`/`sysconf` en `src/platform/ps4/platform_ps4.cpp`), `sceGnmSubmitDone()` y capa de compatibilidad ABI de `pthread` (`src/platform/ps4/pthread_abi_ps4.c`).
- **XCloud4** (<https://github.com/asp11edgr/XCloud4>) — Copyright (C) asp11edgr (`GPL-3.0-only`). Origen de la corrección ABI de `pthread_once` / `pthread_mutexattr` (`src/streaming/rtc_pthread.c`), parser H.264 SPS (`src/opennow/stream/stream_sps.c` y `stream_sps.h`, originalmente `src/video/stream_sps.c`), conversión SSE2 paralela en franjas, presentación `FLIP_HSYNC` sobre `libSceVideoOut`, control de `NACK` con límite/cubo de tokens, estimador `REMB` estable, cola amplia de *Access Units* y ajuste de búferes UDP.

## Herramientas y bibliotecas de terceros

Las dependencias incluidas en `src/third_party/` y `src/opennow/` conservan sus respectivas licencias y avisos originales dentro de sus directorios:

- **OpenOrbis PS4 Toolchain** — Compilación, bibliotecas del sistema y empaquetado `.pkg` para PlayStation 4.
- **libpeer** (MIT), **usrsctp**, **libsrtp** y **mbedTLS** — Pila WebRTC completa (ICE, DTLS, SRTP y canales de datos SCTP/PR-SCTP).
- **FFmpeg** (`libavcodec`, `libavutil` — LGPL/GPL según compilación) — Decodificación H.264 por software de respaldo.
- **Opus** (BSD) — Decodificación de audio en tiempo real hacia `SceAudioOut`.
- **SDL2** (zlib) — Gestión de superficie de menús y soporte de entrada auxiliar.
- **stb** (`stb_image` y `stb_truetype` — MIT / Dominio público) — Decodificación de portadas/banners y rasterizado tipográfico en RAM.
- **qrcodegen** (MIT, Project Nayuki) — Generación de códigos QR para inicio de sesión y enlaces de Tienda.
- **cJSON** y **jansson** (MIT) — Lectura y serialización JSON del protocolo y configuración.
- **OpenGNM** (MIT) — Implementación de referencia en `src/third_party/opengnm/` (ver `src/third_party/opengnm/LICENSE`).
