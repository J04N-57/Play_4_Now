/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_stream_menu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string ToUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

std::string FormatDuration(int totalSeconds, bool en) {
    if (totalSeconds < 0) totalSeconds = 0;
    const int hrs = totalSeconds / 3600;
    const int mins = (totalSeconds % 3600) / 60;
    const int secs = totalSeconds % 60;
    char buf[48];
    if (hrs > 0) {
        std::snprintf(buf, sizeof(buf), "%dh %02dm", hrs, mins);
    } else if (mins > 0) {
        std::snprintf(buf, sizeof(buf), "%d min", mins);
    } else {
        std::snprintf(buf, sizeof(buf), en ? "%ds" : "%d s", secs);
    }
    return buf;
}

std::string FormatRemaining(int remainingSeconds, bool en) {
    if (remainingSeconds <= 0) {
        return en ? "< 1 min" : "< 1 min";
    }
    const int hrs = remainingSeconds / 3600;
    const int mins = (remainingSeconds % 3600 + 59) / 60;
    char buf[48];
    if (hrs > 0) {
        if (mins >= 60) {
            std::snprintf(buf, sizeof(buf), "~%dh 00m", hrs + 1);
        } else {
            std::snprintf(buf, sizeof(buf), "~%dh %02dm", hrs, mins);
        }
    } else {
        std::snprintf(buf, sizeof(buf), "~%d min", std::max(1, mins));
    }
    return buf;
}

const char* SharpnessLabel(int level, int language) {
    const bool en = (language == 1);
    switch (std::clamp(level, 0, 3)) {
    case 0: return en ? "Off" : "Desactivado";
    case 1: return en ? "Low" : "Suave";
    case 2: return en ? "Medium" : "Medio";
    case 3: return en ? "High" : "Alto";
    default: return en ? "Off" : "Desactivado";
    }
}

const char* TouchpadModeLabel(TouchpadMode mode, int language) {
    const bool en = (language == 1);
    return (mode == TouchpadMode::Mouse)
               ? (en ? "Touchpad Mouse" : "Ratón táctil")
               : (en ? "Menu Gestures" : "Gestos de menú");
}

const char* TouchpadGestureLabel(TouchpadGestureMode mode, int language) {
    const bool en = (language == 1);
    switch (mode) {
    case TouchpadGestureMode::DownAndLeft: return en ? "Down + Left" : "Abajo + Izq.";
    case TouchpadGestureMode::DownOnly:    return en ? "Swipe Down" : "Solo abajo";
    case TouchpadGestureMode::LeftOnly:    return en ? "Swipe Left" : "Solo izquierda";
    case TouchpadGestureMode::Disabled:    return en ? "Disabled" : "Desactivado";
    default: return en ? "Down + Left" : "Abajo + Izq.";
    }
}

constexpr std::array<int, 6> kDeadzoneValues = {0, 5, 10, 12, 15, 20};
constexpr std::array<int, 8> kGyroSensValues = {40, 60, 80, 100, 120, 150, 200, 250};

struct PickerOption {
    int value = 0;
    std::string label;
};

std::vector<PickerOption> BuildPickerOptions(StreamMenuItemId id, int language) {
    std::vector<PickerOption> opts;
    switch (id) {
    case StreamMenuItemId::Sharpness:
        for (int i = 0; i < 4; ++i) opts.push_back({i, SharpnessLabel(i, language)});
        break;
    case StreamMenuItemId::TouchpadMode:
        opts.push_back({static_cast<int>(TouchpadMode::Gestures), TouchpadModeLabel(TouchpadMode::Gestures, language)});
        opts.push_back({static_cast<int>(TouchpadMode::Mouse), TouchpadModeLabel(TouchpadMode::Mouse, language)});
        break;
    case StreamMenuItemId::TouchpadGesture:
        for (int i = 0; i < static_cast<int>(TouchpadGestureMode::Count); ++i) {
            opts.push_back({i, TouchpadGestureLabel(static_cast<TouchpadGestureMode>(i), language)});
        }
        break;
    case StreamMenuItemId::StickDeadzone:
        for (int pct : kDeadzoneValues) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d%%", pct);
            opts.push_back({pct, buf});
        }
        break;
    case StreamMenuItemId::GyroSensitivity:
        for (int pct : kGyroSensValues) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d%%", pct);
            opts.push_back({pct, buf});
        }
        break;
    case StreamMenuItemId::GyroOutputMode:
        opts.push_back({static_cast<int>(p4n::gyro::GyroOutputMode::RightStick),
                        p4n::gyro::GyroOutputModeLabel(p4n::gyro::GyroOutputMode::RightStick, language)});
        opts.push_back({static_cast<int>(p4n::gyro::GyroOutputMode::Mouse),
                        p4n::gyro::GyroOutputModeLabel(p4n::gyro::GyroOutputMode::Mouse, language)});
        break;
    default:
        break;
    }
    return opts;
}

int CurrentPickerIndex(const StreamMenuState& st, StreamMenuItemId id) {
    switch (id) {
    case StreamMenuItemId::Sharpness:
        return std::clamp(st.sharpnessLevel, 0, 3);
    case StreamMenuItemId::TouchpadMode:
        return (st.touchpadMode == TouchpadMode::Mouse) ? 1 : 0;
    case StreamMenuItemId::TouchpadGesture:
        return std::clamp(static_cast<int>(st.touchpadGestureMode), 0,
                          static_cast<int>(TouchpadGestureMode::Count) - 1);
    case StreamMenuItemId::StickDeadzone: {
        int bestIdx = 3;
        int bestDiff = 999;
        for (int i = 0; i < static_cast<int>(kDeadzoneValues.size()); ++i) {
            const int d = std::abs(kDeadzoneValues[static_cast<size_t>(i)] - st.stickDeadzonePct);
            if (d < bestDiff) { bestDiff = d; bestIdx = i; }
        }
        return bestIdx;
    }
    case StreamMenuItemId::GyroSensitivity: {
        int bestIdx = 3;
        int bestDiff = 999;
        for (int i = 0; i < static_cast<int>(kGyroSensValues.size()); ++i) {
            const int d = std::abs(kGyroSensValues[static_cast<size_t>(i)] - st.gyroSensitivityPct);
            if (d < bestDiff) { bestDiff = d; bestIdx = i; }
        }
        return bestIdx;
    }
    case StreamMenuItemId::GyroOutputMode:
        return (st.gyroOutputMode == p4n::gyro::GyroOutputMode::Mouse) ? 1 : 0;
    default:
        return 0;
    }
}

const char* ItemTitle(StreamMenuItemId id, int language) {
    const bool en = (language == 1);
    switch (id) {
    case StreamMenuItemId::ResumeGame:       return en ? "Resume Game" : "Reanudar juego";
    case StreamMenuItemId::OpenKeyboard:     return en ? "Virtual Keyboard" : "Teclado virtual";
    case StreamMenuItemId::ToggleMic:        return en ? "Microphone (Headset / USB)" : "Micrófono (Headset / USB)";
    case StreamMenuItemId::ToggleHud:        return en ? "Floating Stats HUD" : "HUD flotante en pantalla";
    case StreamMenuItemId::Sharpness:        return en ? "Live Sharpness Boost" : "Realce de nitidez en vivo";
    case StreamMenuItemId::BackToCatalog:    return en ? "Back to Catalog (Keep Session)" : "Volver al catálogo (mantener sesión)";
    case StreamMenuItemId::EndSession:       return en ? "End GeForce NOW Session" : "Finalizar sesión GFN";
    case StreamMenuItemId::TouchpadMode:     return en ? "Touchpad Mode" : "Modo del panel táctil";
    case StreamMenuItemId::TouchpadGesture:  return en ? "Menu Open Gesture" : "Gesto de apertura táctil";
    case StreamMenuItemId::RumbleEnabled:    return en ? "DualShock 4 Vibration" : "Vibración DualShock 4";
    case StreamMenuItemId::StickDeadzone:    return en ? "Stick Deadzone" : "Zona muerta sticks";
    case StreamMenuItemId::GyroEnabled:      return en ? "Gyro Aim (Hold)" : "Giroscopio (mantener)";
    case StreamMenuItemId::GyroSensitivity:  return en ? "Gyro Sensitivity" : "Sensibilidad giroscopio";
    case StreamMenuItemId::GyroOutputMode:   return en ? "Gyro Output Mode" : "Salida giroscopio";
    case StreamMenuItemId::ShortcutSteamKeyboard:  return en ? "Steam Keyboard (Big Picture)" : "Teclado Steam (Big Picture)";
    case StreamMenuItemId::ShortcutSteamGuide:     return en ? "Guide Button / Big Picture" : "Botón Guía / Big Picture";
    case StreamMenuItemId::ShortcutSteamOverlay:   return en ? "Steam Overlay" : "Overlay de Steam";
    case StreamMenuItemId::ShortcutUbisoftAltF2:   return en ? "Ubisoft Connect Mode" : "Modo Ubisoft Connect";
    case StreamMenuItemId::ShortcutUbisoftShiftF2: return en ? "Ubisoft Connect Overlay" : "Overlay Ubisoft Connect";
    default: return "";
    }
}

}  // namespace

TouchpadGestureEvent TouchpadGestureTracker::Update(bool touching,
                                                    bool touchClick,
                                                    bool optionsHeld,
                                                    int x,
                                                    int y,
                                                    TouchpadMode mode,
                                                    TouchpadGestureMode gestureMode) {
    if (!optionsHeld) {
        suppressOptionsUntilRelease = false;
    }

    if (!touching) {
        active = false;
        fired = false;
        return TouchpadGestureEvent::None;
    }

    if (touchClick) {
        // Un clic físico del botón táctil no debe interpretarse como swipe.
        fired = true;
        return TouchpadGestureEvent::None;
    }

    if (!active) {
        active = true;
        fired = false;
        startX = x;
        startY = y;
        return TouchpadGestureEvent::None;
    }

    if (fired) {
        return TouchpadGestureEvent::None;
    }

    const int dx = x - startX;
    const int dy = y - startY;
    const int adx = std::abs(dx);
    const int ady = std::abs(dy);

    // 1. OPTIONS + deslizar hacia arriba: abre el teclado nativo de PS4 en cualquier modo.
    //    Coordenadas DS4: y = 0 arriba, y = 941 abajo -> hacia arriba implica dy <= -260.
    if (optionsHeld) {
        if (dy <= -260 && ady * 10 >= adx * 12) {
            fired = true;
            suppressOptionsUntilRelease = true;
            return TouchpadGestureEvent::OpenKeyboard;
        }
        return TouchpadGestureEvent::None;
    }

    // 2. Sin OPTIONS: gestos táctiles cuando el touchpad está en modo Gestos.
    if (mode != TouchpadMode::Gestures || gestureMode == TouchpadGestureMode::Disabled) {
        return TouchpadGestureEvent::None;
    }

    // Deslizar hacia arriba abre el teclado nativo de PS4 directamente (v1.23).
    if (dy <= -260 && ady * 10 >= adx * 12) {
        fired = true;
        return TouchpadGestureEvent::OpenKeyboard;
    }

    const bool allowDown = (gestureMode == TouchpadGestureMode::DownAndLeft ||
                            gestureMode == TouchpadGestureMode::DownOnly);
    const bool allowLeft = (gestureMode == TouchpadGestureMode::DownAndLeft ||
                            gestureMode == TouchpadGestureMode::LeftOnly);

    if (allowDown && dy >= 280 && ady * 10 >= adx * 13) {
        fired = true;
        return TouchpadGestureEvent::ToggleMenu;
    }
    if (allowLeft && dx <= -580 && adx * 10 >= ady * 13) {
        fired = true;
        return TouchpadGestureEvent::ToggleMenu;
    }

    return TouchpadGestureEvent::None;
}

int InferSessionLimitMinutes(const std::string& membershipTier,
                             bool adsRequired) {

    const std::string up = ToUpperAscii(membershipTier);
    if (up.find("ULTIMATE") != std::string::npos || up.find("4080") != std::string::npos ||
        up.find("5080") != std::string::npos) {
        return 480;  // 8 horas
    }
    if (up.find("PERFORMANCE") != std::string::npos || up.find("PRIORITY") != std::string::npos ||
        up.find("FOUNDER") != std::string::npos || up.find("PRO") != std::string::npos) {
        return 360;  // 6 horas
    }
    if (adsRequired || up.find("FREE") != std::string::npos || up.empty()) {
        return 60;   // 1 hora
    }
    return 60;
}

std::vector<StreamMenuItemId> BuildStreamMenuTabItems(StreamMenuTab tab) {
    if (tab == StreamMenuTab::Controls) {
        return {
            StreamMenuItemId::TouchpadMode,
            StreamMenuItemId::TouchpadGesture,
            StreamMenuItemId::RumbleEnabled,
            StreamMenuItemId::StickDeadzone,
            StreamMenuItemId::GyroEnabled,
            StreamMenuItemId::GyroSensitivity,
            StreamMenuItemId::GyroOutputMode,
        };
    }
    if (tab == StreamMenuTab::Shortcuts) {
        return {
            StreamMenuItemId::ShortcutSteamKeyboard,
            StreamMenuItemId::ShortcutSteamGuide,
            StreamMenuItemId::ShortcutSteamOverlay,
            StreamMenuItemId::ShortcutUbisoftAltF2,
            StreamMenuItemId::ShortcutUbisoftShiftF2,
        };
    }
    // Pestaña General: incluye finalizar sesión GFN con confirmación de doble pulsación (v1.23.2).
    return {
        StreamMenuItemId::ResumeGame,
        StreamMenuItemId::OpenKeyboard,
        StreamMenuItemId::ToggleMic,
        StreamMenuItemId::ToggleHud,
        StreamMenuItemId::Sharpness,
        StreamMenuItemId::BackToCatalog,
        StreamMenuItemId::EndSession,
    };
}

bool StreamMenuItemIsAdjustable(StreamMenuItemId id) {
    switch (id) {
    case StreamMenuItemId::ToggleMic:
    case StreamMenuItemId::ToggleHud:
    case StreamMenuItemId::Sharpness:
    case StreamMenuItemId::TouchpadMode:
    case StreamMenuItemId::TouchpadGesture:
    case StreamMenuItemId::RumbleEnabled:
    case StreamMenuItemId::StickDeadzone:
    case StreamMenuItemId::GyroEnabled:
    case StreamMenuItemId::GyroSensitivity:
    case StreamMenuItemId::GyroOutputMode:
        return true;
    default:
        return false;
    }
}

bool StreamMenuItemUsesPicker(StreamMenuItemId id) {
    switch (id) {
    case StreamMenuItemId::Sharpness:
    case StreamMenuItemId::TouchpadMode:
    case StreamMenuItemId::TouchpadGesture:
    case StreamMenuItemId::StickDeadzone:
    case StreamMenuItemId::GyroSensitivity:
    case StreamMenuItemId::GyroOutputMode:
        return true;
    default:
        return false;
    }
}

void ClampStreamMenuState(StreamMenuState& st) {
    const int tabIdx = std::clamp(static_cast<int>(st.activeTab), 0, static_cast<int>(StreamMenuTab::Count) - 1);
    st.activeTab = static_cast<StreamMenuTab>(tabIdx);
    const auto items = BuildStreamMenuTabItems(st.activeTab);
    if (items.empty()) {
        st.selectedItem = 0;
    } else {
        st.selectedItem = std::clamp(st.selectedItem, 0, static_cast<int>(items.size()) - 1);
    }
    if (st.pickerOpen) {
        const auto opts = BuildPickerOptions(st.pickerItem, st.language);
        if (opts.empty()) {
            st.pickerOpen = false;
            st.pickerSelection = 0;
        } else {
            st.pickerSelection = std::clamp(st.pickerSelection, 0, static_cast<int>(opts.size()) - 1);
        }
    }
}

void StreamMenuMoveVertical(StreamMenuState& st, int dir) {
    if (dir == 0) return;
    if (st.pickerOpen) {
        const auto opts = BuildPickerOptions(st.pickerItem, st.language);
        if (opts.empty()) { st.pickerOpen = false; return; }
        const int n = static_cast<int>(opts.size());
        const int step = (dir > 0) ? 1 : -1;
        st.pickerSelection = (st.pickerSelection + step + n) % n;
        return;
    }
    st.confirmEndSession = false;
    const auto items = BuildStreamMenuTabItems(st.activeTab);
    if (items.empty()) return;
    const int n = static_cast<int>(items.size());
    const int step = (dir > 0) ? 1 : -1;
    st.selectedItem = (st.selectedItem + step + n) % n;
}

void StreamMenuSwitchTab(StreamMenuState& st, int dir) {
    if (st.pickerOpen) return;
    st.confirmEndSession = false;
    constexpr int kTabs = static_cast<int>(StreamMenuTab::Count);
    const int step = (dir >= 0) ? 1 : -1;
    const int next = (static_cast<int>(st.activeTab) + step + kTabs) % kTabs;
    st.activeTab = static_cast<StreamMenuTab>(next);
    st.selectedItem = 0;
    ClampStreamMenuState(st);
}

StreamMenuCommand StreamMenuMoveHorizontal(StreamMenuState& st, int dir) {
    StreamMenuCommand cmd{};
    if (dir == 0 || st.pickerOpen) return cmd;
    st.confirmEndSession = false;
    ClampStreamMenuState(st);
    const auto items = BuildStreamMenuTabItems(st.activeTab);
    if (items.empty()) return cmd;
    const StreamMenuItemId id = items[static_cast<size_t>(st.selectedItem)];
    const int step = (dir > 0) ? 1 : -1;

    switch (id) {
    case StreamMenuItemId::ToggleMic:
        cmd.kind = StreamMenuCommandKind::ToggleMic;
        cmd.direction = step;
        break;
    case StreamMenuItemId::ToggleHud:
        cmd.kind = StreamMenuCommandKind::ToggleHud;
        cmd.direction = step;
        break;
    case StreamMenuItemId::Sharpness:
        cmd.kind = StreamMenuCommandKind::AdjustSharpness;
        cmd.direction = step;
        break;
    case StreamMenuItemId::TouchpadMode:
        cmd.kind = StreamMenuCommandKind::AdjustTouchpadMode;
        cmd.direction = step;
        break;
    case StreamMenuItemId::TouchpadGesture:
        cmd.kind = StreamMenuCommandKind::AdjustTouchpadGesture;
        cmd.direction = step;
        break;
    case StreamMenuItemId::RumbleEnabled:
        cmd.kind = StreamMenuCommandKind::ToggleRumble;
        cmd.direction = step;
        break;
    case StreamMenuItemId::StickDeadzone:
        cmd.kind = StreamMenuCommandKind::AdjustStickDeadzone;
        cmd.direction = step;
        break;
    case StreamMenuItemId::GyroEnabled:
        cmd.kind = StreamMenuCommandKind::ToggleGyro;
        cmd.direction = step;
        break;
    case StreamMenuItemId::GyroSensitivity:
        cmd.kind = StreamMenuCommandKind::AdjustGyroSensitivity;
        cmd.direction = step;
        break;
    case StreamMenuItemId::GyroOutputMode:
        cmd.kind = StreamMenuCommandKind::AdjustGyroOutputMode;
        cmd.direction = step;
        break;
    default:
        // Si el ítem no es ajustable, izquierda/derecha permite cambiar de pestaña cómodamente.
        StreamMenuSwitchTab(st, step);
        break;
    }
    return cmd;
}

StreamMenuCommand StreamMenuActivate(StreamMenuState& st) {
    StreamMenuCommand cmd{};
    ClampStreamMenuState(st);

    // Si el menú de selección está abierto, confirmar la opción elegida.
    if (st.pickerOpen) {
        const auto opts = BuildPickerOptions(st.pickerItem, st.language);
        const StreamMenuItemId item = st.pickerItem;
        const int idx = opts.empty() ? 0 : std::clamp(st.pickerSelection, 0, static_cast<int>(opts.size()) - 1);
        st.pickerOpen = false;
        if (opts.empty()) return cmd;
        const int chosenVal = opts[static_cast<size_t>(idx)].value;
        cmd.value = chosenVal;
        switch (item) {
        case StreamMenuItemId::Sharpness:       cmd.kind = StreamMenuCommandKind::SetSharpness; break;
        case StreamMenuItemId::TouchpadMode:    cmd.kind = StreamMenuCommandKind::SetTouchpadMode; break;
        case StreamMenuItemId::TouchpadGesture: cmd.kind = StreamMenuCommandKind::SetTouchpadGesture; break;
        case StreamMenuItemId::StickDeadzone:   cmd.kind = StreamMenuCommandKind::SetStickDeadzone; break;
        case StreamMenuItemId::GyroSensitivity: cmd.kind = StreamMenuCommandKind::SetGyroSensitivity; break;
        case StreamMenuItemId::GyroOutputMode:  cmd.kind = StreamMenuCommandKind::SetGyroOutputMode; break;
        default: break;
        }
        return cmd;
    }

    const auto items = BuildStreamMenuTabItems(st.activeTab);
    if (items.empty()) return cmd;
    const StreamMenuItemId id = items[static_cast<size_t>(st.selectedItem)];
    if (id != StreamMenuItemId::EndSession) {
        st.confirmEndSession = false;
    }

    // Opciones con múltiples valores abren el menú de selección flotante (v1.26.8).
    if (StreamMenuItemUsesPicker(id)) {
        st.pickerOpen = true;
        st.pickerItem = id;
        st.pickerSelection = CurrentPickerIndex(st, id);
        cmd.kind = StreamMenuCommandKind::None;
        return cmd;
    }

    switch (id) {
    case StreamMenuItemId::ResumeGame:      cmd.kind = StreamMenuCommandKind::ResumeGame; break;
    case StreamMenuItemId::OpenKeyboard:    cmd.kind = StreamMenuCommandKind::OpenKeyboard; break;
    case StreamMenuItemId::ToggleMic:       cmd.kind = StreamMenuCommandKind::ToggleMic; cmd.direction = 1; break;
    case StreamMenuItemId::ToggleHud:       cmd.kind = StreamMenuCommandKind::ToggleHud; cmd.direction = 1; break;
    case StreamMenuItemId::BackToCatalog:   cmd.kind = StreamMenuCommandKind::BackToCatalog; break;
    case StreamMenuItemId::EndSession:
        if (!st.confirmEndSession) {
            st.confirmEndSession = true;
            cmd.kind = StreamMenuCommandKind::None;
        } else {
            st.confirmEndSession = false;
            cmd.kind = StreamMenuCommandKind::EndSession;
        }
        break;
    case StreamMenuItemId::RumbleEnabled:   cmd.kind = StreamMenuCommandKind::ToggleRumble; cmd.direction = 1; break;
    case StreamMenuItemId::GyroEnabled:     cmd.kind = StreamMenuCommandKind::ToggleGyro; cmd.direction = 1; break;
    case StreamMenuItemId::ShortcutSteamKeyboard:  cmd.kind = StreamMenuCommandKind::TriggerSteamKeyboard; break;
    case StreamMenuItemId::ShortcutSteamGuide:     cmd.kind = StreamMenuCommandKind::TriggerSteamGuide; break;
    case StreamMenuItemId::ShortcutSteamOverlay:   cmd.kind = StreamMenuCommandKind::TriggerSteamOverlay; break;
    case StreamMenuItemId::ShortcutUbisoftAltF2:   cmd.kind = StreamMenuCommandKind::TriggerUbisoftAltF2; break;
    case StreamMenuItemId::ShortcutUbisoftShiftF2: cmd.kind = StreamMenuCommandKind::TriggerUbisoftShiftF2; break;
    default:
        break;
    }
    return cmd;
}

bool StreamMenuCancel(StreamMenuState& st) {
    if (st.pickerOpen) {
        st.pickerOpen = false;
        return true;
    }
    if (st.confirmEndSession) {
        st.confirmEndSession = false;
        return true;
    }
    return false;
}

void ComputeStreamMenuDimensions(int fbWidth, int fbHeight,
                                 int& outPanelW, int& outPanelH,
                                 int& outOffsetX, int& outOffsetY) {
    const int safeW = (fbWidth > 0) ? fbWidth : 1920;
    const int safeH = (fbHeight > 0) ? fbHeight : 1080;
    // En 1080p: 580x1040 con margen (20, 20). En 720p: ~392x692 con margen (14, 14).
    const int marginX = std::max(12, theme::ScaleX(20, safeW));
    const int marginY = std::max(12, theme::ScaleY(20, safeH));
    int w = theme::ScaleX(580, safeW);
    w = std::clamp(w, std::min(360, safeW - marginX * 2), std::max(360, safeW - marginX * 2));
    w = (w + 3) & ~3;  // múltiplo de 4 para pitch limpio
    int h = std::max(240, safeH - marginY * 2);
    outPanelW = w;
    outPanelH = h;
    outOffsetX = marginX;
    outOffsetY = marginY;
}

StreamMenuLayout DrawStreamMenu(Canvas& canvas,
                                const FontRenderer& font,
                                const StreamMenuState& st,
                                const StreamTelemetrySnapshot& tel,
                                const RgbaImage* brandLogo,
                                uint32_t nowMs) {
    (void)nowMs;
    StreamMenuLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    if (W <= 0 || H <= 0) return layout;

    // Escala relativa al diseño del panel lateral (580 x 1040)
    const auto sx = [W](int v) { return (v * W + 290) / 580; };
    const auto sy = [H](int v) { return (v * H + 520) / 1040; };
    const bool en = (st.language == 1);

    layout.panelRect = Rect{0, 0, W, H};

    // Fondo oscuro mate con borde exterior limpio y barra lateral verde lima
    canvas.Clear(Rgba{11, 15, 20, 255});
    const int rad = std::max(10, sy(18));
    canvas.FillRoundedGradientV(layout.panelRect, rad, Rgba{15, 20, 26, 255}, Rgba{10, 13, 17, 255});
    canvas.DrawRoundedRectOutline(layout.panelRect, rad, 2, theme::kBorderStrong);
    canvas.FillRoundedRect(Rect{sx(4), sy(22), std::max(4, sx(5)), H - sy(44)}, 2, theme::kLime);

    const int padX = sx(24);
    const int innerW = W - padX * 2;
    int curY = sy(20);

    // -------------------------------------------------------------------------
    // 1. Cabecera: Logo + Play 4 Now + Título del juego + Región
    // -------------------------------------------------------------------------
    const int headerH = sy(62);
    int titleX = padX;
    if (brandLogo && brandLogo->valid()) {
        const int logoS = std::max(28, sy(44));
        canvas.BlitImageContain(*brandLogo, Rect{padX, curY + sy(4), logoS, logoS}, 255);
        titleX = padX + logoS + sx(12);
    }

    const std::string gameName = !tel.gameTitle.empty()
                                     ? tel.gameTitle
                                     : (en ? "Active GeForce NOW Session" : "Sesión activa de GeForce NOW");
    const int gamePx = std::max(15, sy(22));
    font.DrawTextEllipsis(canvas, titleX, curY + sy(4), (padX + innerW) - titleX - sx(76),
                          gameName.c_str(), gamePx, theme::kTextPrimary);

    const std::string subLine = "Play 4 Now v" + (st.appVersion.empty() ? std::string("1.22") : st.appVersion) +
                                (!tel.regionName.empty() ? ("  ·  " + tel.regionName) : "");
    const int subPx = std::max(11, sy(14));
    font.DrawTextEllipsis(canvas, titleX, curY + sy(34), (padX + innerW) - titleX - sx(76),
                          subLine.c_str(), subPx, theme::kTextMuted);

    // Etiqueta EN VIVO verde lima a la derecha
    const int badgeW = sx(74);
    const int badgeH = sy(26);
    const Rect liveBadge{padX + innerW - badgeW, curY + sy(8), badgeW, badgeH};
    canvas.FillRoundedRect(liveBadge, badgeH / 2, theme::kLimeSoftFill);
    canvas.DrawRoundedRectOutline(liveBadge, badgeH / 2, 1, theme::kLime);
    const int livePx = std::max(10, sy(12));
    font.DrawText(canvas, liveBadge.x + liveBadge.w / 2, liveBadge.y + (badgeH - livePx) / 2,
                  en ? "LIVE" : "ACTIVA", livePx, theme::kLime, TextAlign::Center);

    curY += headerH + sy(8);

    // -------------------------------------------------------------------------
    // 2. Tarjeta de Tiempo de Sesión + Tiempo Restante Estimado
    // -------------------------------------------------------------------------
    const int sessCardH = sy(94);
    const Rect sessCard{padX, curY, innerW, sessCardH};
    canvas.FillRoundedRect(sessCard, sy(12), theme::kSurface);
    canvas.DrawRoundedRectOutline(sessCard, sy(12), 1, theme::kBorderSubtle);

    const int limitMin = std::max(1, tel.limitMinutes > 0
                                         ? tel.limitMinutes
                                         : InferSessionLimitMinutes(tel.membershipTier, tel.adsRequired));
    const int limitSec = limitMin * 60;
    const int elapsedSec = std::max(0, tel.elapsedSec);
    const int remainingSec = std::max(0, limitSec - elapsedSec);
    const float ratioLeft = std::clamp(static_cast<float>(remainingSec) / static_cast<float>(limitSec), 0.0f, 1.0f);

    Rgba remColor = theme::kLime;
    if (remainingSec <= 5 * 60) remColor = theme::kDanger;
    else if (remainingSec <= 10 * 60) remColor = theme::kWarning;

    const int sLblPx = std::max(11, sy(13));
    const int sValPx = std::max(15, sy(22));
    font.DrawText(canvas, sessCard.x + sx(16), sessCard.y + sy(10),
                  en ? "TIME REMAINING (EST.)" : "TIEMPO RESTANTE (EST.)", sLblPx, theme::kTextMuted);
    font.DrawText(canvas, sessCard.right() - sx(16), sessCard.y + sy(10),
                  en ? "SESSION ELAPSED" : "TIEMPO JUGADO", sLblPx, theme::kTextMuted, TextAlign::Right);

    const std::string remStr = FormatRemaining(remainingSec, en);
    const std::string elapStr = FormatDuration(elapsedSec, en);
    font.DrawText(canvas, sessCard.x + sx(16), sessCard.y + sy(32), remStr.c_str(), sValPx, remColor);
    font.DrawText(canvas, sessCard.right() - sx(16), sessCard.y + sy(32), elapStr.c_str(),
                  std::max(14, sy(19)), theme::kTextPrimary, TextAlign::Right);

    // Barra de progreso de tiempo restante
    const int barX = sessCard.x + sx(16);
    const int barY = sessCard.bottom() - sy(22);
    const int barW = sessCard.w - sx(32);
    const int barH = std::max(6, sy(8));
    canvas.FillRoundedRect(Rect{barX, barY, barW, barH}, barH / 2, theme::kSurfaceElevated);
    const int fillW = std::max(barH, static_cast<int>(std::round(static_cast<float>(barW) * ratioLeft)));
    canvas.FillRoundedRect(Rect{barX, barY, std::min(barW, fillW), barH}, barH / 2, remColor);

    curY += sessCardH + sy(12);

    // -------------------------------------------------------------------------
    // 3. Tarjeta de Telemetría en vivo (rejilla 2x3 + minigráfica frametime)
    // -------------------------------------------------------------------------
    const int telCardH = sy(156);
    const Rect telCard{padX, curY, innerW, telCardH};
    canvas.FillRoundedRect(telCard, sy(12), theme::kSurface);
    canvas.DrawRoundedRectOutline(telCard, sy(12), 1, theme::kBorderSubtle);

    char resBuf[40], fpsBuf[32], bitBuf[32], rttBuf[32], lossBuf[32], decBuf[40];
    std::snprintf(resBuf, sizeof(resBuf), "%dx%d", tel.resW > 0 ? tel.resW : 1920, tel.resH > 0 ? tel.resH : 1080);
    std::snprintf(fpsBuf, sizeof(fpsBuf), "%d FPS", tel.fps);
    if (tel.kbps >= 1000) {
        std::snprintf(bitBuf, sizeof(bitBuf), "%.1f Mbps", static_cast<double>(tel.kbps) / 1000.0);
    } else {
        std::snprintf(bitBuf, sizeof(bitBuf), "%d kbps", tel.kbps);
    }
    if (tel.rttMs > 0) std::snprintf(rttBuf, sizeof(rttBuf), "%d ms", tel.rttMs);
    else std::snprintf(rttBuf, sizeof(rttBuf), "-- ms");
    std::snprintf(lossBuf, sizeof(lossBuf), "%.1f%%", static_cast<double>(tel.lossPercent10) / 10.0);
    std::snprintf(decBuf, sizeof(decBuf), "%s · %s",
                  tel.hardwareDecode ? "VDEC2 HW" : "FFmpeg SW",
                  tel.directVideoOut ? "Direct" : "SDL");

    const int colW = (telCard.w - sx(32)) / 3;
    const int mLblPx = std::max(10, sy(12));
    const int mValPx = std::max(13, sy(16));
    auto drawMetric = [&](int col, int row, const char* lbl, const char* val, Rgba vc) {
        const int mx = telCard.x + sx(16) + col * colW;
        const int my = telCard.y + sy(12) + row * sy(44);
        font.DrawText(canvas, mx, my, lbl, mLblPx, theme::kTextMuted);
        font.DrawTextEllipsis(canvas, mx, my + sy(16), colW - sx(8), val, mValPx, vc);
    };

    drawMetric(0, 0, en ? "VIDEO" : "VÍDEO", resBuf, theme::kTextPrimary);
    drawMetric(1, 0, "FPS", fpsBuf, (tel.fps >= 50) ? theme::kLime : (tel.fps >= 28 ? theme::kWarning : theme::kDanger));
    drawMetric(2, 0, "BITRATE", bitBuf, theme::kTextPrimary);
    drawMetric(0, 1, en ? "LATENCY" : "LATENCIA", rttBuf, (tel.rttMs > 0 && tel.rttMs <= 65) ? theme::kLime : theme::kTextPrimary);
    drawMetric(1, 1, en ? "RTP LOSS" : "PÉRDIDA RTP", lossBuf, (tel.lossPercent10 <= 10) ? theme::kTextPrimary : theme::kWarning);
    drawMetric(2, 1, en ? "ENGINE" : "MOTOR", decBuf, tel.hardwareDecode ? theme::kLime : theme::kWarning);

    // Minigráfica de frametimes (últimos 60 frames)
    const Rect graphR{telCard.x + sx(16), telCard.bottom() - sy(44), telCard.w - sx(32), sy(32)};
    canvas.FillRoundedRect(graphR, sy(6), Rgba{14, 18, 24, 255});
    // Línea de referencia 16.6 ms (60 FPS)
    const int refY = graphR.bottom() - (graphR.h * 167) / 400;
    canvas.FillRect(Rect{graphR.x + 2, refY, graphR.w - 4, 1}, theme::kDivider);
    const int nSamples = std::clamp(tel.frametimeCount, 0, static_cast<int>(tel.frametimeMs.size()));
    if (nSamples >= 2) {
        const float stepX = static_cast<float>(graphR.w - 8) / static_cast<float>(tel.frametimeMs.size() - 1);
        const int startSlot = static_cast<int>(tel.frametimeMs.size()) - nSamples;
        for (int i = 1; i < nSamples; ++i) {
            const float ms0 = std::clamp(tel.frametimeMs[static_cast<size_t>(i - 1)], 0.0f, 40.0f);
            const float ms1 = std::clamp(tel.frametimeMs[static_cast<size_t>(i)], 0.0f, 40.0f);
            const float x0 = static_cast<float>(graphR.x + 4) + static_cast<float>(startSlot + i - 1) * stepX;
            const float x1 = static_cast<float>(graphR.x + 4) + static_cast<float>(startSlot + i) * stepX;
            const float y0 = static_cast<float>(graphR.bottom() - 3) - (ms0 / 40.0f) * static_cast<float>(graphR.h - 6);
            const float y1 = static_cast<float>(graphR.bottom() - 3) - (ms1 / 40.0f) * static_cast<float>(graphR.h - 6);
            const Rgba lc = (ms1 <= 20.0f) ? theme::kLime : (ms1 <= 34.0f ? theme::kWarning : theme::kDanger);
            canvas.DrawLine(x0, y0, x1, y1, 1.8f, lc);
        }
    } else {
        font.DrawText(canvas, graphR.x + graphR.w / 2, graphR.y + (graphR.h - mLblPx) / 2,
                      en ? "Frametime history (16.6 ms target)" : "Historial frametime (objetivo 16,6 ms)",
                      mLblPx, theme::kTextMuted, TextAlign::Center);
    }

    curY += telCardH + sy(14);

    // -------------------------------------------------------------------------
    // 4. Barra de pestañas (General / Controles / Atajos con L1 / R1)
    // -------------------------------------------------------------------------
    const int tabH = sy(44);
    const int tabGap = sx(8);
    constexpr int kTabCount = static_cast<int>(StreamMenuTab::Count);
    const int tabW = (innerW - tabGap * (kTabCount - 1)) / kTabCount;
    const char* tabLabelsEs[kTabCount] = {"General", "Controles", "Atajos"};
    const char* tabLabelsEn[kTabCount] = {"General", "Controls", "Shortcuts"};
    const int tabPx = std::max(12, sy(16));

    for (int t = 0; t < kTabCount; ++t) {
        const Rect tr{padX + t * (tabW + tabGap), curY, tabW, tabH};
        layout.tabRects[static_cast<size_t>(t)] = tr;
        const bool isAct = (static_cast<int>(st.activeTab) == t);
        if (isAct) {
            canvas.FillRoundedRect(tr, sy(11), theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(tr, sy(11), 2, theme::kLime);
        } else {
            canvas.FillRoundedRect(tr, sy(11), theme::kSurface);
            canvas.DrawRoundedRectOutline(tr, sy(11), 1, theme::kBorderSubtle);
        }
        font.DrawTextEllipsis(canvas, tr.x + tr.w / 2, tr.y + (tabH - tabPx) / 2,
                              tr.w - sx(12), en ? tabLabelsEn[t] : tabLabelsEs[t],
                              tabPx, isAct ? theme::kLime : theme::kTextSecondary, TextAlign::Center);
    }

    curY += tabH + sy(14);

    // -------------------------------------------------------------------------
    // 5. Lista de opciones de la pestaña activa
    // -------------------------------------------------------------------------
    const int footerH = sy(74);
    layout.footerRect = Rect{padX, H - footerH - sy(14), innerW, footerH};

    const auto items = BuildStreamMenuTabItems(st.activeTab);
    layout.itemIds = items;
    layout.itemRects.clear();
    layout.itemRects.reserve(items.size());

    const int availH = std::max(120, layout.footerRect.y - curY - sy(10));
    const int rowGap = sy(10);
    const int rowH = std::min(sy(62), std::max(sy(44), (availH - rowGap * std::max(0, static_cast<int>(items.size()) - 1)) / std::max(1, static_cast<int>(items.size()))));
    const int rowTitlePx = std::max(13, sy(18));
    const int rowValPx = std::max(12, sy(15));

    for (size_t i = 0; i < items.size(); ++i) {
        const StreamMenuItemId id = items[i];
        const Rect rr{padX, curY + static_cast<int>(i) * (rowH + rowGap), innerW, rowH};
        layout.itemRects.push_back(rr);

        const bool focused = (static_cast<int>(i) == st.selectedItem);
        const bool isPrimary = (id == StreamMenuItemId::ResumeGame);
        const bool isLeave = (id == StreamMenuItemId::BackToCatalog);
        const bool isDanger = (id == StreamMenuItemId::EndSession);
        const bool isInfo = false;

        if (focused) {
            const Rgba glowCol = isDanger ? theme::kDanger.withAlpha(96) : theme::kLimeGlow;
            const Rgba fillCol = isDanger
                                     ? (st.confirmEndSession ? Rgba{108, 24, 26, 255} : Rgba{56, 20, 22, 255})
                                     : (isLeave ? Rgba{46, 38, 18, 255} : theme::kLimeSoftFill);
            const Rgba outCol = isDanger ? theme::kDanger : (isLeave ? theme::kWarning : theme::kLime);
            canvas.DrawRoundedGlow(rr, sy(12), std::max(3, sx(6)), glowCol);
            canvas.FillRoundedRect(rr, sy(12), fillCol);
            canvas.DrawRoundedRectOutline(rr, sy(12), 2, outCol);
            canvas.FillRoundedRect(Rect{rr.x + sx(4), rr.y + sy(10), std::max(3, sx(4)), rr.h - sy(20)},
                                   2, outCol);
        } else {
            const Rgba bgCol = isDanger ? Rgba{30, 17, 19, 255}
                                        : (isInfo ? Rgba{17, 22, 28, 255} : theme::kSurface);
            const Rgba brdCol = isDanger ? Rgba{86, 36, 38, 255} : theme::kBorderSubtle;
            canvas.FillRoundedRect(rr, sy(12), bgCol);
            canvas.DrawRoundedRectOutline(rr, sy(12), 1, brdCol);
        }

        // Valor / etiqueta derecha
        std::string valText;
        Rgba valColor = focused ? theme::kLime : theme::kTextSecondary;
        switch (id) {
        case StreamMenuItemId::ResumeGame:
            valText = en ? "[X]" : "[X]";
            valColor = theme::kLime;
            break;
        case StreamMenuItemId::OpenKeyboard:
            valText = st.keyboardOpen ? (en ? "OPEN" : "ABIERTO") : (en ? "Swipe ↑" : "Deslizar ↑");
            valColor = st.keyboardOpen ? theme::kLime : theme::kAccentBlue;
            break;
        case StreamMenuItemId::ToggleMic:
            if (!st.micEnabled) {
                valText = en ? "MUTED" : "SILENCIADO";
                valColor = theme::kTextMuted;
            } else if (!st.micDeviceOpen) {
                valText = en ? "NO MIC" : "SIN MICRO";
                valColor = theme::kWarning;
            } else if (st.micRateHz >= 48000) {
                valText = en ? "ON · 48k" : "ACTIVO · 48k";
                valColor = theme::kLime;
            } else if (st.micRateHz >= 16000) {
                valText = en ? "ON · 16k" : "ACTIVO · 16k";
                valColor = theme::kLime;
            } else {
                valText = en ? "ON" : "ACTIVO";
                valColor = theme::kLime;
            }
            break;
        case StreamMenuItemId::ToggleHud:
            valText = st.hudEnabled ? (en ? "ON" : "ACTIVO") : (en ? "OFF" : "OCULTO");
            valColor = st.hudEnabled ? theme::kLime : theme::kTextMuted;
            break;
        case StreamMenuItemId::Sharpness:
            valText = SharpnessLabel(st.sharpnessLevel, st.language);
            break;
        case StreamMenuItemId::BackToCatalog:
            valText = en ? "Keep alive" : "Mantiene cola";
            valColor = theme::kWarning;
            break;
        case StreamMenuItemId::EndSession:
            valText = (st.confirmEndSession && focused)
                          ? (en ? "Press X" : "Pulsa X")
                          : (en ? "Close game" : "Cierra juego");
            valColor = theme::kDanger;
            break;
        case StreamMenuItemId::TouchpadMode:
            valText = TouchpadModeLabel(st.touchpadMode, st.language);
            break;
        case StreamMenuItemId::TouchpadGesture:
            valText = TouchpadGestureLabel(st.touchpadGestureMode, st.language);
            break;
        case StreamMenuItemId::RumbleEnabled:
            valText = st.rumbleEnabled ? (en ? "ON" : "ACTIVADA") : (en ? "OFF" : "DESACTIVADA");
            valColor = st.rumbleEnabled ? theme::kLime : theme::kTextMuted;
            break;
        case StreamMenuItemId::StickDeadzone: {
            char dzBuf[24];
            std::snprintf(dzBuf, sizeof(dzBuf), "%d%%", std::clamp(st.stickDeadzonePct, 0, 25));
            valText = dzBuf;
            break;
        }
        case StreamMenuItemId::GyroEnabled:
            if (st.gyroEnabled) {
                valText = std::string(en ? "ON · " : "ACTIVO · ") +
                          p4n::gyro::GyroButtonLabel(st.gyroButton, st.language);
                valColor = theme::kLime;
            } else {
                valText = en ? "OFF" : "DESACTIVADO";
                valColor = theme::kTextMuted;
            }
            break;
        case StreamMenuItemId::GyroSensitivity: {
            char gsBuf[24];
            std::snprintf(gsBuf, sizeof(gsBuf), "%d%%", std::clamp(st.gyroSensitivityPct, 20, 300));
            valText = gsBuf;
            break;
        }
        case StreamMenuItemId::GyroOutputMode:
            valText = p4n::gyro::GyroOutputModeLabel(st.gyroOutputMode, st.language);
            break;
        case StreamMenuItemId::ShortcutSteamKeyboard:
            valText = en ? "Guide + X" : "Guía + X";
            valColor = theme::kAccentBlue;
            break;
        case StreamMenuItemId::ShortcutSteamGuide:
            valText = en ? "Guide" : "Guía";
            valColor = theme::kAccentBlue;
            break;
        case StreamMenuItemId::ShortcutSteamOverlay:
            valText = "Shift + Tab";
            valColor = theme::kLime;
            break;
        case StreamMenuItemId::ShortcutUbisoftAltF2:
            valText = "Alt + F2";
            valColor = theme::kLime;
            break;
        case StreamMenuItemId::ShortcutUbisoftShiftF2:
            valText = "Shift + F2";
            valColor = theme::kLime;
            break;
        default:
            break;
        }

        const bool isPickerRow = StreamMenuItemUsesPicker(id);
        const bool showMicMeter = (id == StreamMenuItemId::ToggleMic && st.micEnabled && st.micDeviceOpen);
        const int meterW = showMicMeter ? sx(68) : 0;
        const int meterGap = showMicMeter ? sx(8) : 0;
        const int chevronW = isPickerRow ? sx(18) : 0;
        const int pillPad = isPickerRow ? sx(24) : sx(26);
        const int maxPillW = (rr.w * 48) / 100;
        const int minPillW = isPickerRow ? sx(92) : sx(66);
        const int measuredValW = font.MeasureText(valText.c_str(), rowValPx).width;
        const int valW = std::clamp(measuredValW + pillPad + chevronW, minPillW, std::max(minPillW, maxPillW));

        const int pillH = std::max(26, sy(32));
        const Rect pillR{rr.right() - valW - sx(12), rr.y + (rr.h - pillH) / 2, valW, pillH};
        layout.pillRects.push_back(pillR);

        const int leftEdgeOfControls = showMicMeter ? (pillR.x - meterGap - meterW) : pillR.x;
        const int titleXPos = rr.x + sx(18);
        const int titleMaxW = std::max(sx(80), leftEdgeOfControls - titleXPos - sx(12));
        const Rgba titleCol = isPrimary && focused
                                  ? theme::kLimeBright
                                  : (isDanger ? (focused ? theme::kTextPrimary : theme::kDanger)
                                              : (isLeave ? (focused ? theme::kWarning : theme::kTextPrimary)
                                                         : (focused ? theme::kTextPrimary : theme::kTextSecondary)));
        const char* rowTitleStr = (isDanger && st.confirmEndSession && focused)
                                      ? (en ? "Confirm: End Session Now?" : "¿Confirmar? Finalizar sesión")
                                      : ItemTitle(id, st.language);
        font.DrawTextEllipsis(canvas, titleXPos, rr.y + (rr.h - rowTitlePx) / 2,
                              titleMaxW, rowTitleStr, rowTitlePx, titleCol);

        if (showMicMeter) {
            const int mH = std::max(10, sy(14));
            const Rect mTrack{pillR.x - meterGap - meterW, rr.y + (rr.h - mH) / 2, meterW, mH};
            canvas.FillRoundedRect(mTrack, mH / 2, Rgba{14, 19, 25, 230});
            canvas.DrawRoundedRectOutline(mTrack, mH / 2, 1, theme::kDivider);
            const int lvl = std::clamp(st.micLevelPct, 0, 100);
            if (lvl > 2) {
                const int mInnerW = std::max(2, mTrack.w - 4);
                const int fillW = std::max(4, (mInnerW * lvl) / 100);
                const Rgba mCol = (lvl >= 85) ? theme::kWarning : theme::kLime;
                canvas.FillRoundedRect(Rect{mTrack.x + 2, mTrack.y + 2, std::min(mInnerW, fillW), std::max(2, mH - 4)},
                                       std::max(1, (mH - 4) / 2), mCol);
            }
        }
        canvas.FillRoundedRect(pillR, pillH / 2, Rgba{14, 19, 25, 235});
        const Rgba pillOutCol = focused ? (isDanger ? theme::kDanger : (isLeave ? theme::kWarning : theme::kLime)) : theme::kDivider;
        canvas.DrawRoundedRectOutline(pillR, pillH / 2, 1, pillOutCol);
        // v1.26.8: Centrar siempre respecto al centro real de la píldora (antes se pasaba pillR.x+8 con Center).
        const int textAreaW = std::max(16, pillR.w - chevronW - sx(16));
        const int textCenterX = pillR.x + (pillR.w - chevronW) / 2;
        font.DrawTextEllipsis(canvas, textCenterX, pillR.y + (pillH - rowValPx) / 2,
                              textAreaW, valText.c_str(), rowValPx, valColor, TextAlign::Center);
        if (isPickerRow) {
            const int icoSz = std::max(10, sy(14));
            const Rect chevR{pillR.right() - sx(8) - icoSz, pillR.y + (pillH - icoSz) / 2, icoSz, icoSz};
            DrawNavIcon(canvas, chevR, NavIcon::ChevronDown, focused ? theme::kLime : theme::kTextMuted);
        }
    }

    // -------------------------------------------------------------------------
    // 6. Pie compacto con atajos táctiles y teclado
    // -------------------------------------------------------------------------
    canvas.FillRoundedRect(layout.footerRect, sy(10), Rgba{16, 21, 28, 255});
    canvas.DrawRoundedRectOutline(layout.footerRect, sy(10), 1, theme::kDivider);
    const int fPx = std::max(11, sy(13));
    const char* line1 = en ? "X: Select / Menu   L1/R1: Tab   O: Resume"
                           : "X: Elegir / Menú   L1/R1: Pestaña   O: Reanudar";
    const char* line2 = en ? "Swipe Up: Virtual Keyboard   |   L3+△ / Down: Menu"
                           : "Deslizar arriba: Teclado   |   L3+△ / Abajo: Menú";
    font.DrawTextEllipsis(canvas, layout.footerRect.x + sx(14), layout.footerRect.y + sy(12),
                          layout.footerRect.w - sx(28), line1, fPx, theme::kTextSecondary);
    font.DrawTextEllipsis(canvas, layout.footerRect.x + sx(14), layout.footerRect.y + sy(38),
                          layout.footerRect.w - sx(28), line2, fPx, theme::kLime);

    // -------------------------------------------------------------------------
    // 7. Menú de selección flotante (v1.26.8) para opciones con varios valores
    // -------------------------------------------------------------------------
    if (st.pickerOpen) {
        const auto opts = BuildPickerOptions(st.pickerItem, st.language);
        if (!opts.empty()) {
            const int activeIdx = CurrentPickerIndex(st, st.pickerItem);
            const int selIdx = std::clamp(st.pickerSelection, 0, static_cast<int>(opts.size()) - 1);

            canvas.FillRoundedRect(layout.panelRect, rad, Rgba{6, 9, 13, 198});

            const int mPadX = sx(22);
            const int optCount = static_cast<int>(opts.size());
            const int optH = (optCount >= 7) ? std::max(34, sy(42)) : std::max(42, sy(52));
            const int optGap = (optCount >= 7) ? std::max(4, sy(6)) : std::max(6, sy(8));
            const int mHeaderH = sy(64);
            const int mFooterH = sy(44);
            const int mBodyH = static_cast<int>(opts.size()) * optH +
                               std::max(0, static_cast<int>(opts.size()) - 1) * optGap;
            const int modalW = std::min(innerW - sx(16), sx(460));
            const int modalH = std::min(H - sy(80), mHeaderH + mBodyH + mFooterH + sy(26));
            const Rect modalR{(W - modalW) / 2, (H - modalH) / 2, modalW, modalH};
            layout.pickerModalRect = modalR;

            const int mRad = std::max(12, sy(16));
            canvas.DrawRoundedGlow(modalR, mRad, std::max(4, sx(8)), theme::kLimeGlow);
            canvas.FillRoundedGradientV(modalR, mRad, Rgba{22, 28, 36, 255}, Rgba{14, 18, 24, 255});
            canvas.DrawRoundedRectOutline(modalR, mRad, 2, theme::kLime);
            canvas.FillRoundedRect(Rect{modalR.x + sx(20), modalR.y + sy(3), modalR.w - sx(40), std::max(3, sy(4))},
                                   2, theme::kLime);

            const int mTitlePx = std::max(14, sy(19));
            const int mSubPx = std::max(10, sy(13));
            font.DrawTextEllipsis(canvas, modalR.x + mPadX, modalR.y + sy(16),
                                  modalR.w - mPadX * 2, ItemTitle(st.pickerItem, st.language),
                                  mTitlePx, theme::kTextPrimary);
            font.DrawTextEllipsis(canvas, modalR.x + mPadX, modalR.y + sy(41),
                                  modalR.w - mPadX * 2,
                                  en ? "Select an option" : "Selecciona una opción",
                                  mSubPx, theme::kTextMuted);

            layout.pickerOptionRects.clear();
            layout.pickerOptionRects.reserve(opts.size());
            const int optY0 = modalR.y + mHeaderH + sy(8);
            const int optPx = std::max(13, sy(17));
            for (size_t oi = 0; oi < opts.size(); ++oi) {
                const Rect orR{modalR.x + mPadX, optY0 + static_cast<int>(oi) * (optH + optGap),
                               modalR.w - mPadX * 2, optH};
                layout.pickerOptionRects.push_back(orR);
                const bool isSel = (static_cast<int>(oi) == selIdx);
                const bool isAct = (static_cast<int>(oi) == activeIdx);
                if (isSel) {
                    canvas.FillRoundedRect(orR, sy(10), theme::kLimeSoftFill);
                    canvas.DrawRoundedRectOutline(orR, sy(10), 2, theme::kLime);
                    canvas.FillRoundedRect(Rect{orR.x + sx(4), orR.y + sy(9), std::max(3, sx(4)), orR.h - sy(18)},
                                           2, theme::kLime);
                } else {
                    canvas.FillRoundedRect(orR, sy(10), Rgba{18, 24, 31, 255});
                    canvas.DrawRoundedRectOutline(orR, sy(10), 1, theme::kBorderSubtle);
                }

                const int badgeW2 = isAct ? sx(86) : 0;
                const int lblMaxW = std::max(60, orR.w - badgeW2 - sx(30));
                font.DrawTextEllipsis(canvas, orR.x + sx(16), orR.y + (orR.h - optPx) / 2,
                                      lblMaxW, opts[oi].label.c_str(), optPx,
                                      isSel ? theme::kLimeBright : theme::kTextPrimary);
                if (isAct) {
                    const int abH = std::max(20, sy(24));
                    const Rect abR{orR.right() - badgeW2 - sx(10), orR.y + (orR.h - abH) / 2, badgeW2, abH};
                    canvas.FillRoundedRect(abR, abH / 2, Rgba{24, 42, 18, 255});
                    canvas.DrawRoundedRectOutline(abR, abH / 2, 1, theme::kLime);
                    const int abPx = std::max(10, sy(12));
                    font.DrawText(canvas, abR.x + abR.w / 2, abR.y + (abH - abPx) / 2,
                                  en ? "ACTIVE" : "ACTIVO", abPx, theme::kLime, TextAlign::Center);
                }
            }

            const char* pHint = en ? "Up/Down: Choose   ·   X: Confirm   ·   O: Cancel"
                                   : "Arriba/Abajo: Elegir   ·   X: Confirmar   ·   O: Cancelar";
            font.DrawTextEllipsis(canvas, modalR.x + modalR.w / 2,
                                  modalR.bottom() - sy(28), modalR.w - sx(24),
                                  pHint, std::max(10, sy(13)), theme::kTextSecondary, TextAlign::Center);
        }
    }

    return layout;
}

}  // namespace p4n::ui
