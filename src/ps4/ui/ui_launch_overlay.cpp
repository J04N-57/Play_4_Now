/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_launch_overlay.hpp"

#include <algorithm>
#include <cstdio>
#include <math.h>

namespace p4n::ui {

namespace {

std::string UpperAsciiCopy(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - ('a' - 'A'));
        }
    }
    return s;
}

std::string ReplaceBulletWithMidDot(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        if (i + 2 < in.size() &&
            static_cast<unsigned char>(in[i]) == 0xE2u &&
            static_cast<unsigned char>(in[i + 1]) == 0x80u &&
            static_cast<unsigned char>(in[i + 2]) == 0xA2u) {
            out += "\xC2\xB7";
            i += 3;
        } else {
            out.push_back(in[i]);
            ++i;
        }
    }
    return out;
}

// Emula trazo grueso/negrita nitido sobre la fuente Regular (1080p y 720p)
void DrawBoldCenteredText(Canvas& canvas,
                          const FontRenderer& font,
                          int centerX,
                          int y,
                          int maxWidth,
                          const char* text,
                          int pixelHeight,
                          Rgba color,
                          bool highRes) {
    if (highRes) {
        static constexpr int kOffsets[11][2] = {
            {-1, -1}, {0, -1}, {1, -1},
            {-2,  0}, {-1, 0}, {0,  0}, {1,  0}, {2, 0},
            {-1,  1}, {0,  1}, {1,  1},
        };
        for (const auto& off : kOffsets) {
            font.DrawTextEllipsis(canvas, centerX + off[0], y + off[1], maxWidth,
                                  text, pixelHeight, color, TextAlign::Center);
        }
    } else {
        static constexpr int kOffsets[6][2] = {
            {0, -1}, {-1, 0}, {0, 0}, {1, 0}, {0, 1}, {1, 1},
        };
        for (const auto& off : kOffsets) {
            font.DrawTextEllipsis(canvas, centerX + off[0], y + off[1], maxWidth,
                                  text, pixelHeight, color, TextAlign::Center);
        }
    }
}

}  // namespace

void QueuePositionSmoother::Reset() {
    displayedQueue = 0;
    rawQueue = 0;
    upwardStreak = 0;
    serverSwitchCount = 0;
    lastServerHost.clear();
}

bool QueuePositionSmoother::Update(int newRawQueue, const std::string& serverHost) {
    rawQueue = newRawQueue;
    const bool serverChanged = !serverHost.empty() && !lastServerHost.empty() && serverHost != lastServerHost;
    if (!serverHost.empty()) {
        lastServerHost = serverHost;
    }
    if (serverChanged) {
        ++serverSwitchCount;
        upwardStreak = 0;
        if (newRawQueue > 0) {
            displayedQueue = newRawQueue;
        }
        return true;
    }
    if (newRawQueue <= 0) {
        return false;
    }
    if (displayedQueue <= 0 || newRawQueue <= displayedQueue) {
        displayedQueue = newRawQueue;
        upwardStreak = 0;
        return false;
    }
    ++upwardStreak;
    if (upwardStreak >= 3) {
        const int delta = newRawQueue - displayedQueue;
        displayedQueue += std::max(1, (delta + 2) / 3);
        upwardStreak = 0;
    }
    return false;
}

Rect ComputeLaunchModalRect(int canvasWidth, int canvasHeight) {
    const int w = std::max(320, canvasWidth);
    const int h = std::max(240, canvasHeight);
    // Zona segura del dock inferior (conserva right() < w y bottom() < h para ui_canvas_test)
    const int dockH = theme::ScaleY(276, h);
    const int dockY = h - dockH;
    const int insetX = std::max(1, theme::ScaleX(24, w));
    const int insetBottom = std::max(1, theme::ScaleY(8, h));
    return Rect{insetX, dockY, std::max(1, w - insetX * 2), std::max(1, dockH - insetBottom)};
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
    const bool highRes = (H >= 900);

    // 1. Fondo panoramico despejado en la parte superior con fundido oscuro hacia el dock inferior
    if (heroImage && heroImage->valid()) {
        canvas.BlitImageCover(*heroImage, Rect{0, 0, W, H}, 0, 255);
        canvas.FillGradientV(Rect{0, 0, W, H}, Rgba{8, 11, 15, 38}, Rgba{8, 11, 15, 136});
        const int lowGradH = sy(380);
        canvas.FillGradientV(Rect{0, H - lowGradH, W, lowGradH}, Rgba{8, 11, 15, 0}, Rgba{8, 11, 15, 196});
    } else if (drawScrim) {
        canvas.FillRect(Rect{0, 0, W, H}, Rgba{8, 10, 13, 176});
    }

    const Rect safeDock = ComputeLaunchModalRect(W, H);
    const int dockY = safeDock.y;
    const int dockH = H - dockY;
    const int barH = std::max(5, sy(8));
    const int barY = H - barH;
    const int contentH = std::max(1, barY - dockY);
    const Rect fullDock{0, dockY, W, dockH};

    // Paleta de acentos de fases y cola
    const Rgba kStepBlueDot{56, 174, 255, 255};
    const Rgba kStepPurpleDot{224, 86, 228, 255};
    const Rgba kQueueGreen{42, 238, 124, 255};

    // Sombra sutil encima del borde del dock inferior
    const int topShadowH = std::max(8, sy(22));
    canvas.FillGradientV(Rect{0, std::max(0, dockY - topShadowH), W, topShadowH},
                         Rgba{0, 0, 0, 0}, Rgba{0, 0, 0, 128});

    // Panel cristal oscuro a ancho completo con borde superior fino
    canvas.FillGradientV(fullDock, Rgba{22, 25, 31, 224}, Rgba{10, 12, 16, 246});
    canvas.FillRect(Rect{0, dockY, W, 1},
                    (st.launchState == 3) ? theme::kDanger.withAlpha(210)
                                          : Rgba{126, 138, 154, 126});

    // 2. Caratula izquierda sobresaliendo ligeramente sobre el borde superior del dock
    const int marginX = sx(68);
    const int thumbW = sx(198);
    const int thumbH = sy(198);
    const int thumbRad = std::max(10, sy(14));
    const Rect thumbRect{marginX, dockY - sy(16), thumbW, thumbH};

    canvas.FillRoundedRect(Rect{thumbRect.x + sx(4), thumbRect.y + sy(6), thumbRect.w, thumbRect.h},
                           thumbRad, Rgba{0, 0, 0, 155});
    canvas.DrawRoundedGlow(thumbRect, thumbRad, std::max(3, sx(6)),
                           (st.launchState == 3) ? theme::kDanger.withAlpha(76)
                                                 : Rgba{126, 178, 236, 48});
    if (coverImage && coverImage->valid()) {
        canvas.BlitImageCover(*coverImage, thumbRect, thumbRad, 255);
    } else {
        canvas.FillRoundedGradientV(thumbRect, thumbRad, theme::kSurfaceElevated, theme::kSurface);
        const int playS = std::max(28, thumbW / 3);
        DrawNavIcon(canvas,
                    Rect{thumbRect.x + (thumbW - playS) / 2, thumbRect.y + (thumbH - playS) / 2, playS, playS},
                    NavIcon::Play, theme::kLime);
    }
    canvas.DrawRoundedRectOutline(thumbRect, thumbRad, std::max(2, sx(2)),
                                  (st.launchState == 3) ? theme::kDanger
                                                        : Rgba{176, 194, 214, 215});

    // 3. Pie de accion debajo de la caratula (con margen limpio sobre la barra inferior)
    const int footCenterY = thumbRect.bottom() + (barY - thumbRect.bottom()) / 2;
    const int iconS = std::max(18, sy(24));
    const int footPx = std::max(13, sy(18));
    int footX = thumbRect.x;
    const int gwCancel = DrawPadGlyph(canvas, font, footX, footCenterY, iconS, PadGlyph::Circle);
    footX += gwCancel + sx(10);
    footX += font.DrawText(canvas, footX, footCenterY - footPx / 2,
                           en ? "Cancel & return" : "Cancelar y volver",
                           footPx, theme::kTextSecondary);

    if (st.launchState == 2 || st.launchState == 3) {
        footX += sx(32);
        const int gwAct = DrawPadGlyph(canvas, font, footX, footCenterY, iconS, PadGlyph::Cross);
        footX += gwAct + sx(10);
        const char* actLbl = (st.launchState == 2) ? (en ? "Connect now" : "Conectar ahora")
                                                   : (en ? "Retry" : "Reintentar");
        font.DrawText(canvas, footX, footCenterY - footPx / 2, actLbl, footPx,
                      (st.launchState == 3) ? theme::kWarning : kQueueGreen);
    }

    // 4. Geometria de la zona derecha: 3 fases apiladas | separador | Posicion de cola centrada
    const int rightPad = sx(32);
    const int queueColW = sx(316);
    const int divX = W - rightPad - queueColW;
    const int pillW = sx(340);
    const int pillX = divX - sx(34) - pillW;
    const int pillH = sy(52);
    const int pillGap = sy(14);
    const int stackTotalH = pillH * 3 + pillGap * 2;
    const int stackY = dockY + (contentH - stackTotalH) / 2;

    // 5. Columna central: Titulo (reducido), Metadatos (Tienda + Perfil) y Nombre del Servidor
    const int infoX = thumbRect.right() + sx(38);
    const int infoMaxW = std::max(sx(220), pillX - infoX - sx(36));

    const std::string titleText = st.gameTitle.empty() ? std::string("Play 4 Now") : st.gameTitle;
    int titlePx = std::max(20, sy(32));
    if (font.MeasureText(titleText.c_str(), titlePx).width > infoMaxW) {
        titlePx = std::max(18, sy(28));
    }
    const int titleY = dockY + sy(52);
    font.DrawTextEllipsis(canvas, infoX, titleY, infoMaxW,
                          titleText.c_str(), titlePx, theme::kTextPrimary, TextAlign::Left);

    std::string metaLine = ReplaceBulletWithMidDot(st.profileLine);
    if (!st.storeName.empty()) {
        const std::string storeUp = UpperAsciiCopy(st.storeName);
        metaLine = metaLine.empty() ? storeUp : (storeUp + "  \xC2\xB7  " + metaLine);
    }
    const int metaPx = std::max(13, sy(18));
    const int metaY = titleY + titlePx + sy(16);
    if (!metaLine.empty()) {
        font.DrawTextEllipsis(canvas, infoX, metaY, infoMaxW,
                              metaLine.c_str(), metaPx, theme::kTextSecondary, TextAlign::Left);
    }

    const int thirdRowY = metaY + metaPx + sy(22);
    if (st.launchState == 3) {
        const int errH = std::max(sy(52), barY - thirdRowY - sy(18));
        const Rect errRect{infoX, thirdRowY - sy(4), infoMaxW, errH};
        canvas.FillRoundedRect(errRect, sy(10), Rgba{46, 18, 22, 232});
        canvas.DrawRoundedRectOutline(errRect, sy(10), 1, theme::kDanger);
        const std::string err = st.errorMessage.empty()
                                    ? (en ? "Unexpected error while requesting a GeForce NOW rig."
                                          : "Error inesperado al solicitar un equipo en GeForce NOW.")
                                    : st.errorMessage;
        font.DrawTextWrapped(canvas,
                             Rect{errRect.x + sx(14), errRect.y + sy(8), errRect.w - sx(28), errRect.h - sy(14)},
                             err.c_str(), std::max(12, sy(16)), theme::kTextPrimary, 2, sy(4));
    } else {
        // Nombre del servidor asignado + tiempo transcurrido
        const std::string srvRaw = st.serverHost.empty()
                                       ? (en ? std::string("Auto (NVIDIA)") : std::string("Autom\xC3\xA1tico"))
                                       : st.serverHost;
        const std::string srvLabel = (en ? std::string("SERVER: ") : std::string("SERVIDOR: ")) + srvRaw;
        const int srvPx = std::max(12, sy(16));
        const int srvH = sy(34);
        const int srvDotR = std::max(4, sy(5));
        const int srvTextW = font.MeasureText(srvLabel.c_str(), srvPx).width;
        const int timerReserve = sx(104);
        const int maxPillW = std::max(sx(140), infoMaxW - timerReserve);
        const int srvPillW = std::min(maxPillW, srvTextW + sx(46));
        const Rect srvRect{infoX, thirdRowY, srvPillW, srvH};
        const int srvRad = srvH / 2;

        canvas.FillRoundedRect(srvRect, srvRad, Rgba{26, 32, 40, 220});
        canvas.DrawRoundedRectOutline(srvRect, srvRad, 1,
                                      (st.launchState == 2) ? kQueueGreen.withAlpha(190)
                                                            : Rgba{84, 98, 116, 175});
        const float sDotCx = static_cast<float>(srvRect.x + sx(16));
        const float sDotCy = static_cast<float>(srvRect.y + srvRect.h / 2);
        canvas.FillCircle(sDotCx, sDotCy, static_cast<float>(srvDotR),
                          (st.cloudStatus == 0) ? kStepBlueDot : kQueueGreen);
        font.DrawTextEllipsis(canvas, srvRect.x + sx(30), srvRect.y + (srvRect.h - srvPx) / 2,
                              srvRect.w - sx(42), srvLabel.c_str(), srvPx, theme::kTextPrimary, TextAlign::Left);

        char timeBuf[48]{};
        if (st.launchState == 2) {
            std::snprintf(timeBuf, sizeof(timeBuf), "%s", en ? "Connecting..." : "Conectando...");
        } else {
            const int mins = std::max(0, st.elapsedSec) / 60;
            const int secs = std::max(0, st.elapsedSec) % 60;
            std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", mins, secs);
        }
        const int timeX = srvRect.right() + sx(16);
        if (timeX + sx(48) < infoX + infoMaxW) {
            font.DrawTextEllipsis(canvas, timeX, srvRect.y + (srvRect.h - srvPx) / 2,
                                  (infoX + infoMaxW) - timeX, timeBuf, srvPx,
                                  (st.launchState == 2) ? kQueueGreen : theme::kTextMuted, TextAlign::Left);
        }
    }

    // 6. Pila vertical de 3 fases (azul -> magenta -> verde / gris inactivo)
    const int stepDone = (st.launchState == 2) ? 2 : ((st.cloudStatus >= 1) ? 1 : 0);
    const char* stepsEs[3] = {"1. Conectando GFN", "2. Preparando sesi\xC3\xB3n", "3. Iniciando juego"};
    const char* stepsEn[3] = {"1. Connecting GFN", "2. Preparing session", "3. Starting game"};
    const int stepPx = std::max(13, sy(18));
    const int pillRad = std::max(8, sy(12));
    const float phaseRad = static_cast<float>(st.animMs % 6283u) * 0.0045f;
    const float pulse = 0.5f + 0.5f * sinf(phaseRad);

    for (int i = 0; i < 3; ++i) {
        const Rect sr{pillX, stackY + i * (pillH + pillGap), pillW, pillH};
        const bool isErrorStep = (st.launchState == 3 && i == stepDone);
        const bool isActive = (st.launchState != 3) &&
                              ((st.launchState == 2 && i == 2) || (st.launchState != 2 && i == stepDone));
        const bool isDone = (st.launchState != 3) && (i < stepDone);
        const bool lit = isDone || isActive;

        Rgba fillL{32, 35, 42, 185};
        Rgba fillR{24, 27, 32, 175};
        Rgba borderCol{92, 100, 112, 165};
        Rgba dotCol{112, 120, 132, 220};
        Rgba textCol{182, 190, 200, 235};

        if (isErrorStep) {
            fillL = Rgba{92, 26, 30, 220};
            fillR = Rgba{58, 18, 22, 205};
            borderCol = theme::kDanger;
            dotCol = theme::kDanger;
            textCol = theme::kTextPrimary;
        } else if (lit) {
            textCol = theme::kTextPrimary;
            if (i == 0) {
                fillL = Rgba{32, 68, 98, 212};
                fillR = Rgba{22, 42, 62, 196};
                borderCol = Rgba{66, 158, 232, 235};
                dotCol = kStepBlueDot;
            } else if (i == 1) {
                fillL = Rgba{88, 36, 94, 215};
                fillR = Rgba{54, 24, 62, 200};
                borderCol = Rgba{194, 84, 206, 235};
                dotCol = kStepPurpleDot;
            } else {
                fillL = Rgba{24, 78, 48, 215};
                fillR = Rgba{16, 48, 30, 200};
                borderCol = Rgba{56, 218, 124, 235};
                dotCol = kQueueGreen;
            }
        }

        if (isActive || isErrorStep) {
            const uint8_t glowA = static_cast<uint8_t>(42.0f + 26.0f * pulse);
            canvas.DrawRoundedGlow(sr, pillRad, std::max(3, sx(5)), borderCol.withAlpha(glowA));
        }
        canvas.FillRoundedGradientH(sr, pillRad, fillL, fillR);
        canvas.DrawRoundedRectOutline(sr, pillRad, (lit || isErrorStep) ? 2 : 1, borderCol);

        const float dotCx = static_cast<float>(sr.x + sx(24));
        const float dotCy = static_cast<float>(sr.y + sr.h / 2);
        const float dotR = std::max<float>(5.0f, static_cast<float>(sy(7)));
        if (isActive) {
            const uint8_t haloA = static_cast<uint8_t>(48.0f + 46.0f * pulse);
            canvas.FillCircle(dotCx, dotCy, dotR + 3.0f + 2.0f * pulse, dotCol.withAlpha(haloA));
        }
        canvas.FillCircle(dotCx, dotCy, dotR, dotCol);

        font.DrawTextEllipsis(canvas, sr.x + sx(44), sr.y + (sr.h - stepPx) / 2,
                              sr.w - sx(58), en ? stepsEn[i] : stepsEs[i],
                              stepPx, textCol, TextAlign::Left);
    }

    // 7. Separador vertical limpio entre las 3 fases y la Posicion de Cola
    const int divMargin = sy(32);
    canvas.FillRect(Rect{divX, dockY + divMargin, 1, std::max(1, contentH - divMargin * 2)},
                    Rgba{120, 132, 148, 102});

    // 8. Columna derecha: POSICION DE COLA centrada + numero grande en NEGRITA/GRUESA centrado
    const int qColLeft = divX + sx(16);
    const int qColRight = W - rightPad;
    const int qMaxW = std::max(sx(120), qColRight - qColLeft);
    const int qCenterX = qColLeft + qMaxW / 2;
    const int qLabelY = dockY + sy(56);
    const int qLabelPx = std::max(12, sy(18));

    const char* qCaption = (st.launchState == 2 || st.launchState == 3)
                               ? (en ? "STATUS:" : "ESTADO:")
                               : (en ? "QUEUE POSITION:" : "POSICI\xC3\x93N DE COLA:");
    font.DrawTextEllipsis(canvas, qCenterX, qLabelY, qMaxW,
                          qCaption, qLabelPx, theme::kTextSecondary, TextAlign::Center);

    const int qValY = qLabelY + qLabelPx + sy(16);
    if (st.launchState == 3) {
        const int errValPx = std::max(24, sy(46));
        DrawBoldCenteredText(canvas, font, qCenterX, qValY + sy(8), qMaxW,
                             "ERROR", errValPx, theme::kDanger, highRes);
    } else if (st.launchState == 2) {
        const int readyPx = std::max(26, sy(50));
        const char* readyStr = en ? "READY" : "LISTO";
        DrawBoldCenteredText(canvas, font, qCenterX, qValY + sy(6), qMaxW,
                             readyStr, readyPx, kQueueGreen, highRes);
    } else if (st.queuePosition > 0) {
        char qBuf[24]{};
        std::snprintf(qBuf, sizeof(qBuf), "%d", st.queuePosition);
        const int numPx = (st.queuePosition >= 1000) ? std::max(34, sy(64)) : std::max(42, sy(82));
        DrawBoldCenteredText(canvas, font, qCenterX, qValY, qMaxW,
                             qBuf, numPx, kQueueGreen, highRes);
    } else if (st.cloudStatus == 0) {
        const int waitPx = std::max(30, sy(58));
        DrawBoldCenteredText(canvas, font, qCenterX, qValY, qMaxW,
                             "...", waitPx, kStepBlueDot, highRes);
        font.DrawTextEllipsis(canvas, qCenterX, qValY + waitPx + sy(6), qMaxW,
                              en ? "Connecting" : "Conectando",
                              std::max(12, sy(15)), theme::kTextMuted, TextAlign::Center);
    } else {
        const int numPx = std::max(42, sy(80));
        DrawBoldCenteredText(canvas, font, qCenterX, qValY, qMaxW,
                             "0", numPx, kQueueGreen, highRes);
        font.DrawTextEllipsis(canvas, qCenterX, qValY + numPx + sy(4), qMaxW,
                              en ? "Setting up rig" : "Asignando equipo",
                              std::max(12, sy(15)), theme::kTextMuted, TextAlign::Center);
    }

    // 9. Barra de carga continua UNIDIRECCIONAL abajo de todo (sin rebote, estilo P4N + brillo suave)
    const Rect track{0, barY, W, barH};
    canvas.FillRect(track, Rgba{22, 27, 34, 238});
    const int glowH = std::max(6, sy(12));
    if (st.launchState == 3) {
        canvas.FillGradientV(Rect{0, barY - glowH, W, glowH},
                             theme::kDanger.withAlpha(0), theme::kDanger.withAlpha(46));
        canvas.FillRect(track, theme::kDanger);
    } else if (st.launchState == 2) {
        canvas.FillGradientV(Rect{0, barY - glowH, W, glowH},
                             kQueueGreen.withAlpha(0), kQueueGreen.withAlpha(64));
        canvas.FillRect(track, kQueueGreen);
    } else {
        const int sweepW = std::max(sx(320), W / 3);
        const int span = W + sweepW;
        // Normalizamos el residuo del módulo para que siempre sea positivo (C++ % conserva el signo).
        const uint32_t animIdx = (st.animMs / 3u) % span;
        const int sweepX = static_cast<int>((animIdx + span) % span - sweepW);

        // Resplandor ambiental sutil encima del barrido
        const Rect glowClip{0, barY - glowH, W, glowH};
        canvas.PushClip(glowClip);
        canvas.FillGradientV(Rect{sweepX, barY - glowH, sweepW, glowH},
                             theme::kLimeBright.withAlpha(0), Rgba{110, 255, 168, 72});
        canvas.PopClip();

        // Pista principal: solo barrido luminoso unidireccional en movimiento
        canvas.PushClip(track);
        canvas.FillGradientH(Rect{sweepX, barY, sweepW, barH},
                             Rgba{64, 236, 134, 210}, Rgba{176, 255, 206, 255});
        canvas.PopClip();
    }

    return safeDock;
}

}  // namespace p4n::ui
