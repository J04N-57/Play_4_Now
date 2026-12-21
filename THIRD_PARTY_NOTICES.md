# Third-Party Notices & Open-Source Attributions — Play 4 Now (v1.27)

Play 4 Now is distributed under the **GNU General Public License v3.0 (`GPL-3.0-only`)**.  
This project is an independent homebrew client for PlayStation 4 and is not affiliated with, endorsed by, or sponsored by NVIDIA Corporation or Sony Interactive Entertainment.

## Upstream Projects & Direct References

1. **OpenCloudGaming / OpenNOW & AJ-GeforceNow-PS4 (AJfiles)**
   * **License:** MIT License (`src/opennow/LICENSE`)
   * **Usage:** Original GeForce NOW client foundation for PS4, authentication flow, GraphQL catalog client, CloudMatch session protocol and WebRTC session scaffolding.

2. **PSBox Cloud Gaming (RafaelNGP)**
   * **Repository:** https://github.com/RafaelNGP/psbox-cloud-gaming
   * **License:** GNU General Public License v3.0 or later (`GPL-3.0-or-later`)
   * **Usage:** Visual and modular RAM UI reference, `libSceVideodec2` hardware decoding patterns, SSE2 NV12 color conversion/scaling reference, PS4 clock/pthread ABI fixes, `sceGnmSubmitDone()`, RTP hold pacing formulas, and DualShock 4 *Player Space* + closed-loop SO(3) gyro aiming algorithm adapted in `src/ps4/gyro_aim.{hpp,cpp}` (from `src/input/gyro.{h,cpp}`).

3. **XCloud4 (asp11edgr)**
   * **Repository:** https://github.com/asp11edgr/XCloud4
   * **License:** GNU General Public License v3.0 (`GPL-3.0-only`)
   * **Usage:** `pthread_once`/`pthread_mutexattr` ABI shims, H.264 SPS parser (`src/opennow/stream/stream_sps.{h,c}`), striped SSE2 NV12 conversion, VideoOut presentation synchronization, NACK token-bucket control, REMB estimation and UDP socket tuning.

## Vendored & Linked Open-Source Libraries

* **OpenOrbis PS4 Toolchain** — GNU GPL / MIT / BSD components
* **libpeer / libpeer-orbis** — MIT License (with custom PS4 SCTP, SRTP, NACK and REMB extensions)
* **usrsctp** — BSD-3-Clause License
* **libsrtp** — BSD-3-Clause License
* **mbedTLS** — Apache-2.0 / GPL-2.0-or-later
* **FFmpeg (`libavcodec`, `libavutil`)** — LGPL-2.1-or-later / GPL-2.0-or-later
* **Opus** — BSD-3-Clause License
* **SDL2** — zlib License
* **stb (`stb_image`, `stb_truetype`)** — MIT / Public Domain
* **Nayuki QR Code Generator (`qrcodegen`)** — MIT License
* **cJSON** — MIT License
* **Jansson** — MIT License
* **OpenGNM** — MIT License
* **Gontserrat Font** — SIL Open Font License 1.1 (`assets/fonts/OFL.txt`)
* **Mozilla CA Certificate Bundle** — MPL-2.0 (`assets/misc/mozilla-ca-bundle.pem`)
