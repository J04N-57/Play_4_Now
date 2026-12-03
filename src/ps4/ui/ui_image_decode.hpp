/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Decodificador de portadas y banners JPEG/PNG a RGBA8888 (v1.20)
 *
 * Usa stb_image del toolchain de OpenOrbis con reescalado bilineal en punto fijo
 * 16.16 y recorte proporcional (Cover) al tamano exacto de destino para que el
 * hilo de interfaz copie 1:1 con memcpy a 60 FPS.
 */
#pragma once

#ifdef __ORBIS__
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <time.h>
#endif

#include <cstddef>
#include <cstdint>
#include <vector>

namespace p4n::ui {

bool DecodeImageToRgba(const void* data, size_t size,
                       int maxWidth, int maxHeight,
                       std::vector<uint8_t>& outRgba,
                       int& outWidth, int& outHeight);

// Decodifica y recorta/escala (modo Cover centrado) exactamente a targetWidth x targetHeight.
bool DecodeImageToRgbaCover(const void* data, size_t size,
                            int targetWidth, int targetHeight,
                            std::vector<uint8_t>& outRgba,
                            int& outWidth, int& outHeight);

bool ResizeRgbaBilinear(const uint8_t* src, int srcW, int srcH,
                        int dstW, int dstH,
                        std::vector<uint8_t>& outRgba);

bool ResizeRgbaCoverBilinear(const uint8_t* src, int srcW, int srcH,
                             int dstW, int dstH,
                             std::vector<uint8_t>& outRgba);

}  // namespace p4n::ui
