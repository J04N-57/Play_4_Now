/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_stats_hud.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

void ComputeStatsHudDimensions(int fbWidth, int fbHeight,
                               int& outW, int& outH,
                               int& outOffsetX, int& outOffsetY) {
    const int safeW = (fbWidth > 0) ? fbWidth : 1920;
    const int safeH = (fbHeight > 0) ? fbHeight : 1080;
    int w = theme::ScaleX(432, safeW);
    int h = theme::ScaleY(226, safeH);
    w = std::clamp(w, 280, std::max(280, safeW - 40));
    h = std::clamp(h, 152, std::max(152, safeH - 40));
    w = (w + 3) & ~3;
    const int margin = std::max(12, theme::ScaleX(20, safeW));
    outW = w;
    outH = h;
    outOffsetX = std::max(0, safeW - w - margin);
    outOffsetY = margin;
}

void DrawStatsHud(Canvas& canvas,
                  const FontRenderer& font,
                  const StatsHudData& data) {
    const int W = canvas.Width();
    const int H = canvas.Height();
    if (W <= 0 || H <= 0) return;

    const auto sx = [W](int v) { return (v * W + 216) / 432; };
    const auto sy = [H](int v) { return (v * H + 113) / 226; };
    const bool en = (data.language == 1);

    const int rad = std::max(8, sy(14));
    canvas.Clear(Rgba{10, 14, 19, 255});
    canvas.FillRoundedGradientV(Rect{0, 0, W, H}, rad, Rgba{17, 23, 30, 255}, Rgba{11, 15, 20, 255});
    canvas.DrawRoundedRectOutline(Rect{0, 0, W, H}, rad, 2, theme::kBorderStrong);
    canvas.FillRoundedRect(Rect{sx(4), sy(14), std::max(3, sx(4)), H - sy(28)}, 2, theme::kLime);

    const int padX = sx(18);
    const int rightX = W - sx(16);

    char hdr[96];
    const int rw = data.resW > 0 ? data.resW : 1920;
    const int rh = data.resH > 0 ? data.resH : 1080;
    if (data.bitrateKbps >= 1000) {
        std::snprintf(hdr, sizeof(hdr), "%dx%d · %.1f Mbps · %s",
                      rw, rh, static_cast<double>(data.bitrateKbps) / 1000.0,
                      data.rttMs > 0 ? (std::to_string(data.rttMs) + " ms").c_str() : "-- ms");
    } else {
        std::snprintf(hdr, sizeof(hdr), "%dx%d · %d kbps · %s",
                      rw, rh, std::max(0, data.bitrateKbps),
                      data.rttMs > 0 ? (std::to_string(data.rttMs) + " ms").c_str() : "-- ms");
    }

    const int headPx = std::max(11, sy(14));
    font.DrawText(canvas, padX, sy(12), "PLAY 4 NOW", headPx, theme::kLime);
    font.DrawTextEllipsis(canvas, rightX, sy(12), W - padX - sx(118), hdr,
                          std::max(10, sy(13)), theme::kTextSecondary, TextAlign::Right);
    canvas.FillRect(Rect{padX, sy(35), W - padX - sx(14), 1}, theme::kDivider);

    const int rowTop = sy(44);
    const int rowStep = sy(34);
    const int lblPx = std::max(11, sy(15));
    const int valPx = std::max(12, sy(16));

    auto drawRow = [&](int idx, const char* label, const char* value, Rgba valCol) {
        const int ry = rowTop + idx * rowStep;
        if (idx % 2 == 1) {
            canvas.FillRoundedRect(Rect{padX - sx(6), ry - sy(4), W - padX - sx(4), rowStep - sy(4)},
                                   sy(6), Rgba{22, 29, 38, 175});
        }
        font.DrawText(canvas, padX, ry + sy(3), label, lblPx, theme::kTextSecondary);
        font.DrawTextEllipsis(canvas, rightX, ry + sy(2), W / 2 + sx(16), value, valPx, valCol, TextAlign::Right);
    };

    char bufStream[40], bufNvidia[40], bufPktLoss[48], bufFpsLoss[48];
    std::snprintf(bufStream, sizeof(bufStream), "%d FPS", std::max(0, data.streamFps));
    std::snprintf(bufNvidia, sizeof(bufNvidia), "%d FPS", std::max(0, data.nvidiaFps));
    if (data.packetLossCount > 0) {
        std::snprintf(bufPktLoss, sizeof(bufPktLoss), "%.1f%% (%u)",
                      static_cast<double>(std::max(0, data.packetLossPct10)) / 10.0,
                      data.packetLossCount);
    } else {
        std::snprintf(bufPktLoss, sizeof(bufPktLoss), "%.1f%%",
                      static_cast<double>(std::max(0, data.packetLossPct10)) / 10.0);
    }
    std::snprintf(bufFpsLoss, sizeof(bufFpsLoss), "%d /s (%llu)",
                  std::max(0, data.droppedFps),
                  static_cast<unsigned long long>(data.totalDroppedFrames));

    const Rgba colStream = (data.streamFps >= 50) ? theme::kLime
                                                  : ((data.streamFps >= 28) ? theme::kWarning : theme::kDanger);
    const Rgba colNvidia = (data.nvidiaFps >= 50) ? theme::kLime
                                                  : ((data.nvidiaFps >= 28) ? theme::kWarning : theme::kDanger);
    const Rgba colPkt = (data.packetLossPct10 <= 5) ? theme::kLime
                                                    : ((data.packetLossPct10 <= 20) ? theme::kWarning : theme::kDanger);
    const Rgba colDrop = (data.droppedFps == 0) ? theme::kLime
                                                : ((data.droppedFps <= 3) ? theme::kWarning : theme::kDanger);

    const std::string regStr = !data.serverRegion.empty()
                                   ? data.serverRegion
                                   : (en ? "Auto (NVIDIA)" : "Automática");

    drawRow(0, en ? "Stream FPS" : "FPS transmisión", bufStream, colStream);
    drawRow(1, en ? "NVIDIA Rig FPS" : "FPS equipo NVIDIA", bufNvidia, colNvidia);
    drawRow(2, en ? "Packet Loss" : "Pérdida paquetes", bufPktLoss, colPkt);
    drawRow(3, en ? "FPS Loss" : "Pérdida de FPS", bufFpsLoss, colDrop);
    drawRow(4, en ? "Server Region" : "Región servidor", regStr.c_str(), theme::kTextPrimary);
}

}  // namespace p4n::ui
