/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Motor de dibujo en RAM RGBA8888 (estilo PSBox, GPL-3.0)
 *
 * Dibuja todas las primitivas en memoria normal [R][G][B][A] (coincidente con
 * GFN_CANVAS_PIXELFORMAT = SDL_PIXELFORMAT_BGR888 en PS4) evitando mezclas
 * software lentas de SDL y lecturas sobre memoria de video.
 */
#pragma once

#include "ui_theme.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> pixels;  // RGBA8888 tight (width * height * 4)

    bool valid() const {
        return width > 0 && height > 0 &&
               pixels.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    }
    void clear() {
        width = 0;
        height = 0;
        pixels.clear();
    }
};

// Carga un archivo .rgba preconvertido (cabecera 8 bytes: uint32 width, uint32 height LE + RGBA).
bool LoadRawRgbaFile(const char* path, RgbaImage& out);

class Canvas {
  public:
    Canvas() = default;
    Canvas(int width, int height);

    void Resize(int width, int height);
    int Width() const { return width_; }
    int Height() const { return height_; }
    int PitchBytes() const { return width_ * 4; }
    bool Empty() const { return width_ <= 0 || height_ <= 0 || pixels_.empty(); }

    uint8_t* Data() { return pixels_.data(); }
    const uint8_t* Data() const { return pixels_.data(); }
    size_t ByteSize() const { return pixels_.size(); }

    // Recorte seguro (clip stack)
    void PushClip(Rect r);
    void PopClip();
    void ResetClip();
    Rect CurrentClip() const;

    // Primitivas basicas
    void Clear(Rgba c);
    void BlendPixel(int x, int y, Rgba c);
    void BlendPixelCoverage(int x, int y, Rgba c, uint8_t coverage);
    void BlitAlphaMask(int dstX, int dstY, int w, int h,
                       const uint8_t* alphaMask, int maskStride, Rgba c);
    void FillRect(Rect r, Rgba c);
    void DrawRectOutline(Rect r, int thickness, Rgba c);

    // Primitivas modernas (esquinas suavizadas, degradados, halo verde lima)
    void FillRoundedRect(Rect r, int radius, Rgba c);
    void DrawRoundedRectOutline(Rect r, int radius, int thickness, Rgba c);
    void DrawRoundedGlow(Rect r, int radius, int spread, Rgba glowColor);

    void FillGradientV(Rect r, Rgba top, Rgba bottom);
    void FillGradientH(Rect r, Rgba left, Rgba right);
    void FillRoundedGradientH(Rect r, int radius, Rgba left, Rgba right);
    void FillRoundedGradientV(Rect r, int radius, Rgba top, Rgba bottom);

    // Circulos y lineas con antialiasing (para iconos DualShock y avatares)
    void FillCircle(float cx, float cy, float radius, Rgba c);
    void DrawCircleOutline(float cx, float cy, float radius, float thickness, Rgba c);
    void DrawLine(float x0, float y0, float x1, float y1, float thickness, Rgba c);
    void FillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba c);

    // Imagenes (portadas verticales, banners panoramicos y logo)
    void BlitImageCover(const RgbaImage& img, Rect dst, int radius = 0, uint8_t alpha = 255);
    void BlitImageContain(const RgbaImage& img, Rect dst, uint8_t alpha = 255);

    // Copia rapida 1:1 de otro lienzo (fondo mate cacheado o base de overlay)
    void BlitRawCanvas(const Canvas& src);
    // Rellena el fondo oscuro mate desde un cache precomputado por resolucion
    void FillCachedMatteBackground(Rgba top = theme::kBgBase, Rgba bottom = Rgba{8, 11, 14, 255});

    // Exportacion directa a superficies externas:
    //  - CopyToRgbaPitch -> copia directa [R][G][B][A] hacia g_ownCanvas (SDL_PIXELFORMAT_BGR888).
    //  - CopyToBgraPitch -> convierte a [B][G][R][A] para PS4VideoOutRenderer::SetMenuOverlayBuffer.
    void CopyToRgbaPitch(uint8_t* dstPixels, int dstWidth, int dstHeight, int dstPitch) const;
    void CopyToBgraPitch(uint8_t* dstPixels, int dstWidth, int dstHeight, int dstPitch) const;

  private:
    static inline uint8_t Div255Round(uint32_t t) {
        const uint32_t u = t + 128u;
        return static_cast<uint8_t>((u + (u >> 8)) >> 8);
    }

    static inline uint8_t BlendChan(uint8_t src, uint8_t dst, uint8_t alpha) {
        return Div255Round(static_cast<uint32_t>(src) * alpha +
                           static_cast<uint32_t>(dst) * (255u - alpha));
    }

    void FillSpanOpaque(int y, int x0, int x1, Rgba c);
    void FillSpanAlpha(int y, int x0, int x1, Rgba c);
    static float RoundedBoxSdf(float px, float py, float halfW, float halfH, float radius);

    int width_ = 0;
    int height_ = 0;
    std::vector<uint8_t> pixels_;
    std::vector<Rect> clipStack_;
};

}  // namespace p4n::ui
