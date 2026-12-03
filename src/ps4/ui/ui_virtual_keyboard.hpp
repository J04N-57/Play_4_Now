/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Teclado virtual propio en partida (v1.26.8)
 *
 * Overlay ligero pre-renderizado en p4n::ui::Canvas anclado en la franja inferior
 * (sin pausar ni tapar la vista principal del juego) que emula un teclado fisico
 * real enviando eventos down/up (VK + PC Set-1 scancode + modificadores) por el
 * canal WebRTC de entrada de GeForce NOW.
 *
 * Caracteristicas:
 *   - 5 filas compactas con adaptacion automatica al idioma (Espanol con N / Ingles US).
 *   - Capa principal QWERTY + capa de Simbolos y teclas F1..F12 / navegacion.
 *   - Modificadores reales adherentes (Shift, Caps, Ctrl, Alt, Win) para atajos de PC.
 *   - Redibujado solo bajo demanda (0% coste continuo a 60 FPS).
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class VirtualKeyAction : int {
    None = 0,
    SendKey,
    ToggleShift,
    ToggleCaps,
    ToggleCtrl,
    ToggleAlt,
    ToggleWin,
    ToggleSymbols,
    Close,
};

struct VirtualKeyEvent {
    VirtualKeyAction action = VirtualKeyAction::None;
    uint16_t keycode = 0;    // Windows Virtual-Key code
    uint16_t scancode = 0;   // PC Set-1 scancode
    uint16_t modifiers = 0;  // 0x01 Shift, 0x02 Ctrl, 0x04 Alt, 0x08 Win
    std::string label;       // Etiqueta corta para feedback visual/log
};

struct VirtualKeyboardState {
    int language = 0;        // 0 = Espanol, 1 = English
    bool open = false;
    int cursorRow = 2;
    int cursorCol = 5;

    bool shiftOnce = false;
    bool capsLock = false;
    bool ctrlHeld = false;
    bool altHeld = false;
    bool winHeld = false;
    bool symbolsLayer = false;

    std::string lastSentLabel;
};

struct VirtualKeyboardLayout {
    Rect panelRect{};
    std::vector<Rect> keyRects;
};

// Calcula las dimensiones compactas del teclado en la franja inferior del framebuffer.
void ComputeVirtualKeyboardDimensions(int fbWidth, int fbHeight,
                                      int& outW, int& outH,
                                      int& outOffsetX, int& outOffsetY);

void ResetVirtualKeyboardState(VirtualKeyboardState& st, int language);
void ClampVirtualKeyboardState(VirtualKeyboardState& st);
int VirtualKeyboardRowCount();
int VirtualKeyboardColCount(const VirtualKeyboardState& st, int row);

// Navegacion con DualShock 4 (envuelve horizontalmente y preserva columna proporcional en vertical).
void VirtualKeyboardMove(VirtualKeyboardState& st, int dRow, int dCol);

// Pulsa la tecla enfocada: alterna modificadores/capa o devuelve un evento SendKey listo para enviar.
VirtualKeyEvent VirtualKeyboardActivateFocused(VirtualKeyboardState& st);

// Acciones rapidas de botones DualShock 4 mientras el teclado esta abierto:
//   - Backspace (Cuadrado), Space (Triangulo), Enter (R2), Shift (L2), Symbols (L1/R1).
VirtualKeyEvent VirtualKeyboardQuickBackspace(VirtualKeyboardState& st);
VirtualKeyEvent VirtualKeyboardQuickSpace(VirtualKeyboardState& st);
VirtualKeyEvent VirtualKeyboardQuickEnter(VirtualKeyboardState& st);
void VirtualKeyboardToggleShift(VirtualKeyboardState& st);
void VirtualKeyboardToggleSymbols(VirtualKeyboardState& st);

VirtualKeyboardLayout DrawVirtualKeyboard(Canvas& canvas,
                                          const FontRenderer& font,
                                          const VirtualKeyboardState& st,
                                          uint32_t nowMs);

}  // namespace p4n::ui
