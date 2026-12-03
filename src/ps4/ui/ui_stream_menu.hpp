/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Menú lateral en partida + Gestos del panel táctil (Fase 5, v1.22)
 *
 * Panel lateral anclado a la izquierda (~580x1040 en 1080p, escalado proporcional
 * en 720p) sobre p4n::ui::Canvas para PS4VideoOutRenderer y respaldo SDL.
 * Incluye:
 *   - Tarjeta de tiempo jugado y tiempo restante estimado de GeForce NOW.
 *   - Tarjeta de telemetría en vivo (resolución, FPS, bitrate, RTT, pérdida,
 *     decodificador y minigráfica de frametimes).
 *   - Pestañas General (sin cierre de sesión) y Controles (touchpad y entrada).
 *   - Reconocedor de gestos del touchpad DualShock 4 (incl. OPTIONS + deslizar
 *     hacia arriba para desplegar el teclado nativo de PS4 en partida).
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"
#include "../gyro_aim.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class StreamMenuTab : int {
    General   = 0,
    Controls  = 1,
    Shortcuts = 2,
    Count     = 3,
};

enum class TouchpadMode : int {
    Gestures = 0,  // Deslizar abajo/izquierda abre menú lateral
    Mouse    = 1,  // Panel táctil actúa como ratón para launchers de PC
    Count    = 2,
};

enum class TouchpadGestureMode : int {
    DownAndLeft = 0,
    DownOnly    = 1,
    LeftOnly    = 2,
    Disabled    = 3,
    Count       = 4,
};

enum class StreamMenuItemId : int {
    // Pestaña General
    ResumeGame = 0,
    OpenKeyboard,
    ToggleMic,
    ToggleHud,
    Sharpness,
    BackToCatalog,
    EndSession,

    // Pestaña Controles (v1.26.9: + 3 controles rápidos de giroscopio)
    TouchpadMode,
    TouchpadGesture,
    RumbleEnabled,
    StickDeadzone,
    GyroEnabled,
    GyroSensitivity,
    GyroOutputMode,

    // Pestaña Atajos (v1.23.1: combinaciones especiales para Steam y Ubisoft Connect)
    ShortcutSteamKeyboard,
    ShortcutSteamGuide,
    ShortcutSteamOverlay,
    ShortcutUbisoftAltF2,
    ShortcutUbisoftShiftF2,

    Count,
};

enum class StreamMenuCommandKind : int {
    None = 0,
    ResumeGame,
    OpenKeyboard,
    ToggleMic,
    ToggleHud,
    AdjustSharpness,
    BackToCatalog,
    EndSession,
    AdjustTouchpadMode,
    AdjustTouchpadGesture,
    ToggleRumble,
    AdjustStickDeadzone,
    SetSharpness,
    SetTouchpadMode,
    SetTouchpadGesture,
    SetStickDeadzone,
    ToggleGyro,
    AdjustGyroSensitivity,
    SetGyroSensitivity,
    AdjustGyroOutputMode,
    SetGyroOutputMode,
    TriggerSteamKeyboard,
    TriggerSteamGuide,
    TriggerSteamOverlay,
    TriggerUbisoftAltF2,
    TriggerUbisoftShiftF2,
};

struct StreamMenuCommand {
    StreamMenuCommandKind kind = StreamMenuCommandKind::None;
    int direction = 0;  // -1 o +1 para ajustes rapidos
    int value = 0;      // Valor exacto elegido en menu de seleccion (v1.26.8)
};

struct StreamTelemetrySnapshot {
    std::string gameTitle;
    std::string regionName;
    std::string membershipTier;
    bool adsRequired = false;

    int elapsedSec = 0;
    int limitMinutes = 60;  // calculado con InferSessionLimitMinutes()

    int fps = 0;
    int decodeFps = 0;
    int kbps = 0;
    int rttMs = 0;
    int lossPercent10 = 0;  // décimas de % (ej. 12 = 1.2%)
    int resW = 1920;
    int resH = 1080;
    bool hardwareDecode = true;
    bool directVideoOut = true;

    std::array<float, 60> frametimeMs{};
    int frametimeCount = 0;
};

struct StreamMenuState {
    int language = 0;  // 0 = Español, 1 = English
    StreamMenuTab activeTab = StreamMenuTab::General;
    int selectedItem = 0;

    bool micEnabled = false;
    bool micDeviceOpen = false;
    int micLevelPct = 0;        // 0..100 % nivel de voz en vivo para vúmetro
    uint32_t micRateHz = 0;     // 16000 / 48000 Hz si hardware abierto
    bool hudEnabled = false;
    int sharpnessLevel = 0;  // 0..3
    TouchpadMode touchpadMode = TouchpadMode::Gestures;
    TouchpadGestureMode touchpadGestureMode = TouchpadGestureMode::DownAndLeft;
    bool rumbleEnabled = true;
    int stickDeadzonePct = 12;  // 0, 5, 10, 12, 15, 20 (%)
    bool gyroEnabled = false;
    p4n::gyro::GyroButtonId gyroButton = p4n::gyro::GyroButtonId::L2;
    int gyroSensitivityPct = 100;
    p4n::gyro::GyroOutputMode gyroOutputMode = p4n::gyro::GyroOutputMode::RightStick;
    int inputDevice = 2;  // 0 = Mando, 1 = Teclado/ratón, 2 = Ambos

    bool keyboardOpen = false;
    bool confirmEndSession = false;  // Confirmación de doble pulsación para finalizar sesión GFN (v1.23.2)
    bool pickerOpen = false;         // Menú de selección flotante para opciones múltiples (v1.26.8)
    StreamMenuItemId pickerItem = StreamMenuItemId::TouchpadMode;
    int pickerSelection = 0;
    std::string appVersion;
};

struct StreamMenuLayout {
    Rect panelRect{};
    std::array<Rect, static_cast<size_t>(StreamMenuTab::Count)> tabRects{};
    std::vector<Rect> itemRects;
    std::vector<StreamMenuItemId> itemIds;
    std::vector<Rect> pillRects;
    Rect pickerModalRect{};
    std::vector<Rect> pickerOptionRects;
    Rect footerRect{};
};

// Reconocedor de gestos del panel táctil DualShock 4 (1920x942).
enum class TouchpadGestureEvent : int {
    None         = 0,
    ToggleMenu   = 1,
    OpenKeyboard = 2,
};

struct TouchpadGestureTracker {
    bool active = false;
    bool fired = false;
    bool suppressOptionsUntilRelease = false;
    int startX = 0;
    int startY = 0;

    void Reset() {
        active = false;
        fired = false;
    }

    // Evalúa una muestra táctil actual del DualShock 4.
    //  - OPTIONS + deslizar hacia arriba (sin clic físico) -> OpenKeyboard (funciona en cualquier modo).
    //  - Sin OPTIONS y en TouchpadMode::Gestures: deslizar abajo/izquierda -> ToggleMenu.
    TouchpadGestureEvent Update(bool touching,
                                bool touchClick,
                                bool optionsHeld,
                                int x,
                                int y,
                                TouchpadMode mode,
                                TouchpadGestureMode gestureMode);
};

int InferSessionLimitMinutes(const std::string& membershipTier,
                             bool adsRequired);

std::vector<StreamMenuItemId> BuildStreamMenuTabItems(StreamMenuTab tab);
bool StreamMenuItemIsAdjustable(StreamMenuItemId id);
bool StreamMenuItemUsesPicker(StreamMenuItemId id);

void ClampStreamMenuState(StreamMenuState& st);
void StreamMenuMoveVertical(StreamMenuState& st, int dir);
void StreamMenuSwitchTab(StreamMenuState& st, int dir);
StreamMenuCommand StreamMenuMoveHorizontal(StreamMenuState& st, int dir);
StreamMenuCommand StreamMenuActivate(StreamMenuState& st);
bool StreamMenuCancel(StreamMenuState& st);

// Calcula las dimensiones ideales del lienzo del panel lateral para el framebuffer destino.
void ComputeStreamMenuDimensions(int fbWidth, int fbHeight,
                                 int& outPanelW, int& outPanelH,
                                 int& outOffsetX, int& outOffsetY);

StreamMenuLayout DrawStreamMenu(Canvas& canvas,
                                const FontRenderer& font,
                                const StreamMenuState& st,
                                const StreamTelemetrySnapshot& tel,
                                const RgbaImage* brandLogo,
                                uint32_t nowMs);

}  // namespace p4n::ui
