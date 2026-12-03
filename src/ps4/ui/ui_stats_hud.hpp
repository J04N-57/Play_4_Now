/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — HUD flotante de estadisticas en vivo (v1.25)
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"

#include <cstdint>
#include <string>

namespace p4n::ui {

struct StatsHudData {
    int language = 0;             // 0 = Español, 1 = English
    int streamFps = 0;            // FPS presentados en PS4 (transmision)
    int nvidiaFps = 0;            // FPS entregados por el equipo de NVIDIA (stream)
    int packetLossPct10 = 0;      // Decimas de % en la ventana de 1 s (ej. 15 = 1.5%)
    uint32_t packetLossCount = 0; // Paquetes perdidos en la ventana actual
    int droppedFps = 0;           // Cuadros perdidos/descartados en el ultimo segundo
    uint64_t totalDroppedFrames = 0;
    int rttMs = 0;
    int bitrateKbps = 0;
    int resW = 1920;
    int resH = 1080;
    bool hardwareDecode = true;
    std::string serverRegion;     // Ej. "US Florida · NP-MIA-02"
};

void ComputeStatsHudDimensions(int fbWidth, int fbHeight,
                               int& outW, int& outH,
                               int& outOffsetX, int& outOffsetY);

void DrawStatsHud(Canvas& canvas,
                  const FontRenderer& font,
                  const StatsHudData& data);

}  // namespace p4n::ui
