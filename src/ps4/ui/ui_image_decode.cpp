/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_image_decode.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__ORBIS__) || defined(P4N_USE_STB_IMAGE)
#define P4N_UI_HAVE_STBI 1
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
#else
#define P4N_UI_HAVE_STBI 0
#endif

namespace p4n::ui {

namespace {

bool ResizeRegionFixed(const uint8_t* src, int srcW, int srcH,
                       float cropX, float cropY, float cropW, float cropH,
                       int dstW, int dstH,
                       std::vector<uint8_t>& outRgba) {
    if (!src || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return false;
    outRgba.resize(static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4u);

    if (cropX == 0.0f && cropY == 0.0f &&
        static_cast<int>(cropW + 0.5f) == srcW &&
        static_cast<int>(cropH + 0.5f) == srcH &&
        srcW == dstW && srcH == dstH) {
        std::memcpy(outRgba.data(), src, outRgba.size());
        return true;
    }

    // Tabla precalculada de coordenadas X en punto fijo (8 bits de fraccion)
    struct XTap {
        int x0;
        int x1;
        uint32_t fx;
    };
    std::vector<XTap> xTaps(static_cast<size_t>(dstW));
    const float invDstW = 1.0f / static_cast<float>(dstW);
    const float maxSrcX = static_cast<float>(srcW - 1);
    for (int x = 0; x < dstW; ++x) {
        const float u = (static_cast<float>(x) + 0.5f) * invDstW;
        const float sxF = std::clamp(cropX + u * cropW - 0.5f, 0.0f, maxSrcX);
        const int x0 = static_cast<int>(sxF);
        const int x1 = std::min(srcW - 1, x0 + 1);
        const uint32_t fx = static_cast<uint32_t>(std::clamp(static_cast<int>((sxF - static_cast<float>(x0)) * 256.0f + 0.5f), 0, 256));
        xTaps[static_cast<size_t>(x)] = XTap{x0 * 4, x1 * 4, fx};
    }

    const float invDstH = 1.0f / static_cast<float>(dstH);
    const float maxSrcY = static_cast<float>(srcH - 1);
    const size_t srcStride = static_cast<size_t>(srcW) * 4u;
    const size_t dstStride = static_cast<size_t>(dstW) * 4u;

    for (int y = 0; y < dstH; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) * invDstH;
        const float syF = std::clamp(cropY + v * cropH - 0.5f, 0.0f, maxSrcY);
        const int y0 = static_cast<int>(syF);
        const int y1 = std::min(srcH - 1, y0 + 1);
        const uint32_t fy = static_cast<uint32_t>(std::clamp(static_cast<int>((syF - static_cast<float>(y0)) * 256.0f + 0.5f), 0, 256));
        const uint32_t ify = 256u - fy;

        const uint8_t* row0 = src + static_cast<size_t>(y0) * srcStride;
        const uint8_t* row1 = src + static_cast<size_t>(y1) * srcStride;
        uint8_t* dstRow = outRgba.data() + static_cast<size_t>(y) * dstStride;

        for (int x = 0; x < dstW; ++x) {
            const XTap& t = xTaps[static_cast<size_t>(x)];
            const uint32_t fx = t.fx;
            const uint32_t ifx = 256u - fx;
            const uint32_t w00 = ifx * ify;
            const uint32_t w10 = fx * ify;
            const uint32_t w01 = ifx * fy;
            const uint32_t w11 = fx * fy;

            const uint8_t* p00 = row0 + t.x0;
            const uint8_t* p10 = row0 + t.x1;
            const uint8_t* p01 = row1 + t.x0;
            const uint8_t* p11 = row1 + t.x1;

            dstRow[0] = static_cast<uint8_t>((p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 32768u) >> 16);
            dstRow[1] = static_cast<uint8_t>((p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 32768u) >> 16);
            dstRow[2] = static_cast<uint8_t>((p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 32768u) >> 16);
            dstRow[3] = static_cast<uint8_t>((p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 32768u) >> 16);
            dstRow += 4;
        }
    }
    return true;
}

}  // namespace

bool ResizeRgbaBilinear(const uint8_t* src, int srcW, int srcH,
                        int dstW, int dstH,
                        std::vector<uint8_t>& outRgba) {
    return ResizeRegionFixed(src, srcW, srcH,
                             0.0f, 0.0f, static_cast<float>(srcW), static_cast<float>(srcH),
                             dstW, dstH, outRgba);
}

bool ResizeRgbaCoverBilinear(const uint8_t* src, int srcW, int srcH,
                             int dstW, int dstH,
                             std::vector<uint8_t>& outRgba) {
    if (!src || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return false;
    const float srcAspect = static_cast<float>(srcW) / static_cast<float>(srcH);
    const float dstAspect = static_cast<float>(dstW) / static_cast<float>(dstH);
    float cropX = 0.0f, cropY = 0.0f;
    float cropW = static_cast<float>(srcW);
    float cropH = static_cast<float>(srcH);
    if (srcAspect > dstAspect) {
        cropW = static_cast<float>(srcH) * dstAspect;
        cropX = (static_cast<float>(srcW) - cropW) * 0.5f;
    } else {
        cropH = static_cast<float>(srcW) / dstAspect;
        cropY = (static_cast<float>(srcH) - cropH) * 0.5f;
    }
    return ResizeRegionFixed(src, srcW, srcH, cropX, cropY, cropW, cropH, dstW, dstH, outRgba);
}

bool DecodeImageToRgba(const void* data, size_t size,
                       int maxWidth, int maxHeight,
                       std::vector<uint8_t>& outRgba,
                       int& outWidth, int& outHeight) {
    outRgba.clear();
    outWidth = 0;
    outHeight = 0;
    if (!data || size == 0 || size > 6u * 1024u * 1024u) return false;
    if (maxWidth <= 0 || maxHeight <= 0) return false;

#if P4N_UI_HAVE_STBI
    const auto* bytes = static_cast<const stbi_uc*>(data);
    int srcW = 0, srcH = 0, comp = 0;
    if (!stbi_info_from_memory(bytes, static_cast<int>(size), &srcW, &srcH, &comp)) {
        return false;
    }
    if (srcW <= 0 || srcH <= 0 || srcW > 4096 || srcH > 4096 ||
        static_cast<int64_t>(srcW) * static_cast<int64_t>(srcH) > 4096LL * 2304LL) {
        return false;
    }

    stbi_uc* decoded = stbi_load_from_memory(bytes, static_cast<int>(size), &srcW, &srcH, &comp, 4);
    if (!decoded || srcW <= 0 || srcH <= 0) {
        if (decoded) stbi_image_free(decoded);
        return false;
    }

    const float scale = std::min(
        1.0f,
        std::min(static_cast<float>(maxWidth) / static_cast<float>(srcW),
                 static_cast<float>(maxHeight) / static_cast<float>(srcH)));
    const int dstW = std::max(1, static_cast<int>(std::round(static_cast<float>(srcW) * scale)));
    const int dstH = std::max(1, static_cast<int>(std::round(static_cast<float>(srcH) * scale)));

    const bool ok = ResizeRgbaBilinear(decoded, srcW, srcH, dstW, dstH, outRgba);
    stbi_image_free(decoded);
    if (!ok) {
        outRgba.clear();
        return false;
    }
    outWidth = dstW;
    outHeight = dstH;
    return true;
#else
    (void)data;
    (void)size;
    (void)maxWidth;
    (void)maxHeight;
    return false;
#endif
}

bool DecodeImageToRgbaCover(const void* data, size_t size,
                            int targetWidth, int targetHeight,
                            std::vector<uint8_t>& outRgba,
                            int& outWidth, int& outHeight) {
    outRgba.clear();
    outWidth = 0;
    outHeight = 0;
    if (!data || size == 0 || size > 6u * 1024u * 1024u) return false;
    if (targetWidth <= 0 || targetHeight <= 0 || targetWidth > 1920 || targetHeight > 1080) return false;

#if P4N_UI_HAVE_STBI
    const auto* bytes = static_cast<const stbi_uc*>(data);
    int srcW = 0, srcH = 0, comp = 0;
    if (!stbi_info_from_memory(bytes, static_cast<int>(size), &srcW, &srcH, &comp)) {
        return false;
    }
    if (srcW <= 0 || srcH <= 0 || srcW > 4096 || srcH > 4096 ||
        static_cast<int64_t>(srcW) * static_cast<int64_t>(srcH) > 4096LL * 2304LL) {
        return false;
    }

    stbi_uc* decoded = stbi_load_from_memory(bytes, static_cast<int>(size), &srcW, &srcH, &comp, 4);
    if (!decoded || srcW <= 0 || srcH <= 0) {
        if (decoded) stbi_image_free(decoded);
        return false;
    }

    const bool ok = ResizeRgbaCoverBilinear(decoded, srcW, srcH, targetWidth, targetHeight, outRgba);
    stbi_image_free(decoded);
    if (!ok) {
        outRgba.clear();
        return false;
    }
    outWidth = targetWidth;
    outHeight = targetHeight;
    return true;
#else
    (void)data;
    (void)size;
    (void)targetWidth;
    (void)targetHeight;
    return false;
#endif
}

}  // namespace p4n::ui
