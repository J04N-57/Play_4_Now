/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Ventana superpuesta de inicio de sesion GeForce NOW (Fase 2, v1.19)
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"

#include <cstdint>
#include <string>

namespace p4n::ui {

struct LaunchOverlayState {
    int language = 0;
    int launchState = 0;      // 1 = preparando, 2 = listo, 3 = error
    int cloudStatus = 0;      // 0 = validando, 1 = cola/preparando, 2/3 = listo
    int queuePosition = 0;
    int pollCount = 0;
    int elapsedSec = 0;
    int countdownSec = 0;
    uint32_t animMs = 0;

    std::string gameTitle;
    std::string storeName;
    std::string serverHost;
    std::string profileLine;
    std::string errorMessage;
};

Rect ComputeLaunchModalRect(int canvasWidth, int canvasHeight);

Rect DrawLaunchOverlay(Canvas& canvas,
                       const FontRenderer& font,
                       const LaunchOverlayState& st,
                       const RgbaImage* coverImage = nullptr,
                       bool drawScrim = true,
                       const RgbaImage* heroImage = nullptr);

}  // namespace p4n::ui
