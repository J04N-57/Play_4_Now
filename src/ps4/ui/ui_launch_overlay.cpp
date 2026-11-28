/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_launch_overlay.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

Rect ComputeLaunchModalRect(int canvasWidth, int canvasHeight) {
    const int w = std::max(320, canvasWidth);
    const int h = std::max(240, canvasHeight);
    const int mw = theme::ScaleX(880, w);
    const int mh = theme::ScaleY(450, h);
    return Rect{(w - mw) / 2, (h - mh) / 2, mw, mh};
}

Rect DrawLaunchOverlay(Canvas& canvas,
                       const FontRenderer& font,
                       const LaunchOverlayState& st,
                       const RgbaImage* coverImage,
                       bool drawScrim,
                       const RgbaImage* heroImage) {
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    if (heroImage && heroImage->valid()) {
        canvas.BlitImageCover(*heroImage, Rect{0, 0, W, H}, 0, 255);
        canvas.FillGradientV(Rect{0, 0, W, H}, Rgba{8, 11, 15, 168}, Rgba{8, 11, 15, 232});
    } else if (drawScrim) {
        canvas.FillRect(Rect{0, 0, W, H}, theme::kOverlayScrim);
    }

    const Rect modal = ComputeLaunchModalRect(W, H);
    const int rad = std::max(12, sy(20));

    canvas.FillRoundedRect(Rect{modal.x + 6, modal.y + 8, modal.w, modal.h}, rad, Rgba{0, 0, 0, 150});
    canvas.FillRoundedRect(modal, rad, theme::kSurfaceElevated);
    const Rgba borderCol = (st.launchState == 3) ? theme::kDanger : theme::kBorderStrong;
    canvas.DrawRoundedRectOutline(modal, rad, 2, borderCol);

    canvas.FillRoundedRect(Rect{modal.x + sx(28), modal.y + sy(4), modal.w - sx(56), std::max(3, sy(4))},
                           2, (st.launchState == 3) ? theme::kDanger : theme::kLime);

    const int padX = sx(36);
    const int padY = sy(30);

    const int thumbW = sx(104);
    const int thumbH = sy(144);
    const Rect thumbRect{modal.x + padX, modal.y + padY, thumbW, thumbH};
    if (coverImage && coverImage->valid()) {
        canvas.BlitImageCover(*coverImage, thumbRect, sy(10), 255);
    } else {
        canvas.FillRoundedRect(thumbRect, sy(10), theme::kSurface);
        DrawNavIcon(canvas, Rect{thumbRect.x + thumbW / 4, thumbRect.y + thumbH / 3, thumbW / 2, thumbW / 2},
                    NavIcon::Play, theme::kLime);
    }
    canvas.DrawRoundedRectOutline(thumbRect, sy(10), 1, theme::kBorderSubtle);

    const int textX = thumbRect.right() + sx(24);
    const int textMaxW = modal.right() - padX - textX;

    const int badgePx = std::max(11, sy(15));
    font.DrawText(canvas, textX, thumbRect.y + sy(6),
                  en ? "GEFORCE NOW CLOUD SESSION" : "SESIÓN EN LA NUBE • GEFORCE NOW",
                  badgePx, (st.launchState == 3) ? theme::kDanger : theme::kLime);

    if (!st.serverHost.empty()) {
        const std::string srvText = (en ? "SERVER: " : "SERVIDOR: ") + st.serverHost;
        const int srvPx = std::max(11, sy(14));
        const int srvW = std::min(sx(260), font.MeasureText(srvText.c_str(), srvPx).width + sx(22));
        const int srvH = sy(28);
        const Rect srvRect{modal.right() - padX - srvW, thumbRect.y + sy(1), srvW, srvH};
        canvas.FillRoundedRect(srvRect, srvH / 2, theme::kLimeSoftFill);
        canvas.DrawRoundedRectOutline(srvRect, srvH / 2, 1, theme::kLime);
        font.DrawTextEllipsis(canvas, srvRect.x + srvRect.w / 2, srvRect.y + (srvH - srvPx) / 2,
                              srvW - sx(16), srvText.c_str(), srvPx, theme::kLime, TextAlign::Center);
    }

    const int titlePx = std::max(20, sy(32));
    font.DrawTextEllipsis(canvas, textX, thumbRect.y + sy(34), textMaxW,
                          st.gameTitle.empty() ? "Play 4 Now" : st.gameTitle.c_str(),
                          titlePx, theme::kTextPrimary, TextAlign::Left);

    const int subPx = std::max(13, sy(18));
    std::string subLine = st.profileLine;
    if (!st.storeName.empty()) {
        subLine = st.storeName + (subLine.empty() ? "" : ("  •  " + subLine));
    }
    font.DrawTextEllipsis(canvas, textX, thumbRect.y + sy(78), textMaxW,
                          subLine.c_str(), subPx, theme::kTextSecondary, TextAlign::Left);

    const char* stageTitle = nullptr;
    if (st.launchState == 3) {
        stageTitle = en ? "Connection Failed" : "No se pudo iniciar la sesión";
    } else if (st.launchState == 2) {
        stageTitle = en ? "Starting Game..." : "Iniciando juego...";
    } else if (st.cloudStatus == 0) {
        stageTitle = en ? "Connecting to GeForce NOW..." : "Conectando con GeForce NOW...";
    } else {
        stageTitle = en ? "Preparing Cloud Session..." : "Preparando sesión...";
    }
    const int stagePx = std::max(15, sy(21));
    font.DrawText(canvas, textX, thumbRect.bottom() - stagePx - sy(4),
                  stageTitle, stagePx, (st.launchState == 3) ? theme::kDanger : theme::kTextPrimary);

    const int divY = thumbRect.bottom() + sy(24);
    canvas.FillRect(Rect{modal.x + padX, divY, modal.w - padX * 2, 1}, theme::kDivider);

    const int bodyY = divY + sy(22);
    const int bodyW = modal.w - padX * 2;

    if (st.launchState == 3) {
        const Rect errBox{modal.x + padX, bodyY, bodyW, sy(118)};
        canvas.FillRoundedRect(errBox, sy(12), Rgba{42, 18, 20, 255});
        canvas.DrawRoundedRectOutline(errBox, sy(12), 1, theme::kDanger);
        const std::string err = st.errorMessage.empty()
                                    ? (en ? "Unexpected error while requesting a GeForce NOW rig."
                                          : "Error inesperado al solicitar un equipo en GeForce NOW.")
                                    : st.errorMessage;
        font.DrawTextWrapped(canvas, Rect{errBox.x + sx(18), errBox.y + sy(16), errBox.w - sx(36), errBox.h - sy(24)},
                             err.c_str(), std::max(13, sy(18)), theme::kTextPrimary, 3, sy(5));
    } else {
        const int stepDone = (st.launchState == 2) ? 2 : ((st.cloudStatus >= 1) ? 1 : 0);
        const char* stepsEs[3] = {"1. Conectando GFN", "2. Preparando sesión", "3. Iniciando juego"};
        const char* stepsEn[3] = {"1. Connecting GFN", "2. Preparing session", "3. Starting game"};
        const int stepW = (bodyW - sx(24)) / 3;
        const int stepH = sy(42);
        const int stepPx = std::max(12, sy(16));

        for (int i = 0; i < 3; ++i) {
            const Rect sr{modal.x + padX + i * (stepW + sx(12)), bodyY, stepW, stepH};
            const bool done = (i < stepDone) || (st.launchState == 2 && i <= 2);
            const bool active = (i == stepDone && st.launchState != 2);
            canvas.FillRoundedRect(sr, sy(10),
                                   active ? theme::kLimeSoftFill : theme::kSurface);
            canvas.DrawRoundedRectOutline(sr, sy(10), 1,
                                          (done || active) ? theme::kLime : theme::kBorderSubtle);

            const float dotCx = static_cast<float>(sr.x + sx(18));
            const float dotCy = static_cast<float>(sr.y + sr.h / 2);
            const float dotR = std::max(4.0f, static_cast<float>(sy(6)));
            canvas.FillCircle(dotCx, dotCy, dotR,
                              done ? theme::kOnline : (active ? theme::kLime : theme::kTextMuted));
            font.DrawTextEllipsis(canvas, sr.x + sx(32), sr.y + (sr.h - stepPx) / 2,
                                  sr.w - sx(40), en ? stepsEn[i] : stepsEs[i],
                                  stepPx, (done || active) ? theme::kTextPrimary : theme::kTextMuted);
        }

        char detail[192]{};
        const int mins = st.elapsedSec / 60;
        const int secs = st.elapsedSec % 60;
        if (st.launchState == 2) {
            std::snprintf(detail, sizeof(detail),
                          en ? "Rig ready! Connecting to WebRTC stream now..."
                             : "¡Equipo listo! Conectando directamente al stream...");
        } else if (st.queuePosition > 0) {
            std::snprintf(detail, sizeof(detail),
                          en ? "Queue position: #%d   •   Polls: %d   •   Elapsed: %02d:%02d"
                             : "Posición en cola: #%d   •   Consultas: %d   •   Tiempo: %02d:%02d",
                          st.queuePosition, st.pollCount, mins, secs);
        } else if (st.cloudStatus == 0) {
            std::snprintf(detail, sizeof(detail),
                          en ? "Validating account and locating nearest NVIDIA region... (%02d:%02d)"
                             : "Validando cuenta y buscando servidor de NVIDIA disponible... (%02d:%02d)",
                          mins, secs);
        } else {
            std::snprintf(detail, sizeof(detail),
                          en ? "Assigning cloud rig and setting up WebRTC stream...   •   Elapsed: %02d:%02d"
                             : "Asignando equipo en la nube y preparando transmisión...   •   Tiempo: %02d:%02d",
                          mins, secs);
        }
        const int detPx = std::max(13, sy(18));
        font.DrawTextEllipsis(canvas, modal.x + padX, bodyY + stepH + sy(20), bodyW,
                              detail, detPx, theme::kTextSecondary);

        const int barY = bodyY + stepH + sy(62);
        const int barH = std::max(6, sy(10));
        const Rect track{modal.x + padX, barY, bodyW, barH};
        canvas.FillRoundedRect(track, barH / 2, theme::kSurface);
        if (st.launchState == 2) {
            canvas.FillRoundedRect(track, barH / 2, theme::kLime);
        } else {
            const int segW = std::max(sx(120), bodyW / 4);
            const int travel = std::max(1, bodyW - segW);
            const int phase = static_cast<int>((st.animMs / 4u) % static_cast<uint32_t>(2 * travel));
            const int segX = track.x + (phase <= travel ? phase : 2 * travel - phase);
            canvas.FillRoundedRect(Rect{segX, barY, segW, barH}, barH / 2, theme::kLime);
        }
    }

    const int footY = modal.bottom() - sy(50);
    const int iconS = std::max(18, sy(22));
    const int footPx = std::max(13, sy(17));
    int curX = modal.x + padX;
    if (st.launchState == 2 || st.launchState == 3) {
        const int gw = DrawPadGlyph(canvas, font, curX, footY, iconS, PadGlyph::Cross);
        curX += gw + sx(10);
        const char* actLbl = (st.launchState == 2) ? (en ? "Connect Now" : "Conectar ahora")
                                                   : (en ? "Retry" : "Reintentar");
        curX += font.DrawText(canvas, curX, footY - footPx / 2, actLbl, footPx, theme::kLime) + sx(34);
    }
    const int gw2 = DrawPadGlyph(canvas, font, curX, footY, iconS, PadGlyph::Circle);
    curX += gw2 + sx(10);
    font.DrawText(canvas, curX, footY - footPx / 2,
                  en ? "Cancel & Return" : "Cancelar y volver", footPx, theme::kTextSecondary);

    return modal;
}

}  // namespace p4n::ui
