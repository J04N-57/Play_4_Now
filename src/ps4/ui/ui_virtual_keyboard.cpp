/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_virtual_keyboard.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace p4n::ui {

namespace {

constexpr uint16_t kModShift = 0x0001u;
constexpr uint16_t kModCtrl  = 0x0002u;
constexpr uint16_t kModAlt   = 0x0004u;
constexpr uint16_t kModWin   = 0x0008u;

struct VKeySpec {
    const char* labelEs;
    const char* labelEn;
    const char* shiftLabelEs;
    const char* shiftLabelEn;
    uint16_t keycode;
    uint16_t scancode;
    uint16_t intrinsicMods;  // Ej. Shift implicito en simbolos como @, #, !, ?
    uint8_t weight;          // Ancho relativo en unidades de rejilla (10 = tecla estandar)
    VirtualKeyAction action;
};

constexpr int kRowCount = 5;

// -----------------------------------------------------------------------------
// Capa 0: QWERTY principal (Espanol / Ingles) — 5 filas compactas
// -----------------------------------------------------------------------------
constexpr std::array<VKeySpec, 13> kMainRow0 {{
    {"Esc", "Esc", nullptr, nullptr, 0x1bu, 0x01u, 0u, 11, VirtualKeyAction::SendKey},
    {"1",   "1",   "!",     "!",     '1',   0x02u, 0u, 10, VirtualKeyAction::SendKey},
    {"2",   "2",   "\"",    "@",     '2',   0x03u, 0u, 10, VirtualKeyAction::SendKey},
    {"3",   "3",   "#",     "#",     '3',   0x04u, 0u, 10, VirtualKeyAction::SendKey},
    {"4",   "4",   "$",     "$",     '4',   0x05u, 0u, 10, VirtualKeyAction::SendKey},
    {"5",   "5",   "%",     "%",     '5',   0x06u, 0u, 10, VirtualKeyAction::SendKey},
    {"6",   "6",   "&",     "^",     '6',   0x07u, 0u, 10, VirtualKeyAction::SendKey},
    {"7",   "7",   "/",     "&",     '7',   0x08u, 0u, 10, VirtualKeyAction::SendKey},
    {"8",   "8",   "(",     "*",     '8',   0x09u, 0u, 10, VirtualKeyAction::SendKey},
    {"9",   "9",   ")",     "(",     '9',   0x0au, 0u, 10, VirtualKeyAction::SendKey},
    {"0",   "0",   "=",     ")",     '0',   0x0bu, 0u, 10, VirtualKeyAction::SendKey},
    {"-",   "-",   "_",     "_",     0xbdu, 0x0cu, 0u, 10, VirtualKeyAction::SendKey},
    {"Borrar", "Bksp", nullptr, nullptr, 0x08u, 0x0eu, 0u, 17, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kMainRow1 {{
    {"Tab", "Tab", nullptr, nullptr, 0x09u, 0x0fu, 0u, 14, VirtualKeyAction::SendKey},
    {"q",   "q",   "Q",     "Q",     'Q',   0x10u, 0u, 10, VirtualKeyAction::SendKey},
    {"w",   "w",   "W",     "W",     'W',   0x11u, 0u, 10, VirtualKeyAction::SendKey},
    {"e",   "e",   "E",     "E",     'E',   0x12u, 0u, 10, VirtualKeyAction::SendKey},
    {"r",   "r",   "R",     "R",     'R',   0x13u, 0u, 10, VirtualKeyAction::SendKey},
    {"t",   "t",   "T",     "T",     'T',   0x14u, 0u, 10, VirtualKeyAction::SendKey},
    {"y",   "y",   "Y",     "Y",     'Y',   0x15u, 0u, 10, VirtualKeyAction::SendKey},
    {"u",   "u",   "U",     "U",     'U',   0x16u, 0u, 10, VirtualKeyAction::SendKey},
    {"i",   "i",   "I",     "I",     'I',   0x17u, 0u, 10, VirtualKeyAction::SendKey},
    {"o",   "o",   "O",     "O",     'O',   0x18u, 0u, 10, VirtualKeyAction::SendKey},
    {"p",   "p",   "P",     "P",     'P',   0x19u, 0u, 10, VirtualKeyAction::SendKey},
    {"Supr", "Del", nullptr, nullptr, 0x2eu, 0x53u, 0u, 14, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kMainRow2 {{
    {"Bloq", "Caps", nullptr, nullptr, 0x14u, 0x3au, 0u, 15, VirtualKeyAction::ToggleCaps},
    {"a",    "a",    "A",     "A",     'A',   0x1eu, 0u, 10, VirtualKeyAction::SendKey},
    {"s",    "s",    "S",     "S",     'S',   0x1fu, 0u, 10, VirtualKeyAction::SendKey},
    {"d",    "d",    "D",     "D",     'D',   0x20u, 0u, 10, VirtualKeyAction::SendKey},
    {"f",    "f",    "F",     "F",     'F',   0x21u, 0u, 10, VirtualKeyAction::SendKey},
    {"g",    "g",    "G",     "G",     'G',   0x22u, 0u, 10, VirtualKeyAction::SendKey},
    {"h",    "h",    "H",     "H",     'H',   0x23u, 0u, 10, VirtualKeyAction::SendKey},
    {"j",    "j",    "J",     "J",     'J',   0x24u, 0u, 10, VirtualKeyAction::SendKey},
    {"k",    "k",    "K",     "K",     'K',   0x25u, 0u, 10, VirtualKeyAction::SendKey},
    {"l",    "l",    "L",     "L",     'L',   0x26u, 0u, 10, VirtualKeyAction::SendKey},
    {"ñ",    ";",    "Ñ",     ":",     0xbau, 0x27u, 0u, 10, VirtualKeyAction::SendKey},
    {"Intro", "Enter", nullptr, nullptr, 0x0du, 0x1cu, 0u, 18, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kMainRow3 {{
    {"Mayús", "Shift", nullptr, nullptr, 0x10u, 0x2au, 0u, 18, VirtualKeyAction::ToggleShift},
    {"z",     "z",     "Z",     "Z",     'Z',   0x2cu, 0u, 10, VirtualKeyAction::SendKey},
    {"x",     "x",     "X",     "X",     'X',   0x2du, 0u, 10, VirtualKeyAction::SendKey},
    {"c",     "c",     "C",     "C",     'C',   0x2eu, 0u, 10, VirtualKeyAction::SendKey},
    {"v",     "v",     "V",     "V",     'V',   0x2fu, 0u, 10, VirtualKeyAction::SendKey},
    {"b",     "b",     "B",     "B",     'B',   0x30u, 0u, 10, VirtualKeyAction::SendKey},
    {"n",     "n",     "N",     "N",     'N',   0x31u, 0u, 10, VirtualKeyAction::SendKey},
    {"m",     "m",     "M",     "M",     'M',   0x32u, 0u, 10, VirtualKeyAction::SendKey},
    {",",     ",",     "<",     "<",     0xbcu, 0x33u, 0u, 10, VirtualKeyAction::SendKey},
    {".",     ".",     ">",     ">",     0xbeu, 0x34u, 0u, 10, VirtualKeyAction::SendKey},
    {"/",     "/",     "?",     "?",     0xbfu, 0x35u, 0u, 10, VirtualKeyAction::SendKey},
    {"↑",     "↑",     nullptr, nullptr, 0x26u, 0x48u, 0u, 12, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 9> kMainRow4 {{
    {"Ctrl",    "Ctrl",  nullptr, nullptr, 0x11u, 0x1du, 0u, 13, VirtualKeyAction::ToggleCtrl},
    {"Alt",     "Alt",   nullptr, nullptr, 0x12u, 0x38u, 0u, 12, VirtualKeyAction::ToggleAlt},
    {"Win",     "Win",   nullptr, nullptr, 0x5bu, 0x5bu, 0u, 12, VirtualKeyAction::ToggleWin},
    {"Símb/F",  "Sym/F", nullptr, nullptr, 0u,    0u,    0u, 15, VirtualKeyAction::ToggleSymbols},
    {"Espacio", "Space", nullptr, nullptr, 0x20u, 0x39u, 0u, 42, VirtualKeyAction::SendKey},
    {"←",       "←",     nullptr, nullptr, 0x25u, 0x4bu, 0u, 10, VirtualKeyAction::SendKey},
    {"↓",       "↓",     nullptr, nullptr, 0x28u, 0x50u, 0u, 10, VirtualKeyAction::SendKey},
    {"→",       "→",     nullptr, nullptr, 0x27u, 0x4du, 0u, 10, VirtualKeyAction::SendKey},
    {"Cerrar",  "Close", nullptr, nullptr, 0u,    0u,    0u, 16, VirtualKeyAction::Close},
}};

// -----------------------------------------------------------------------------
// Capa 1: Teclas F1..F12, Simbolos directos y Navegacion PC
// -----------------------------------------------------------------------------
constexpr std::array<VKeySpec, 13> kSymRow0 {{
    {"Esc", "Esc", nullptr, nullptr, 0x1bu, 0x01u, 0u, 11, VirtualKeyAction::SendKey},
    {"F1",  "F1",  nullptr, nullptr, 0x70u, 0x3bu, 0u, 10, VirtualKeyAction::SendKey},
    {"F2",  "F2",  nullptr, nullptr, 0x71u, 0x3cu, 0u, 10, VirtualKeyAction::SendKey},
    {"F3",  "F3",  nullptr, nullptr, 0x72u, 0x3du, 0u, 10, VirtualKeyAction::SendKey},
    {"F4",  "F4",  nullptr, nullptr, 0x73u, 0x3eu, 0u, 10, VirtualKeyAction::SendKey},
    {"F5",  "F5",  nullptr, nullptr, 0x74u, 0x3fu, 0u, 10, VirtualKeyAction::SendKey},
    {"F6",  "F6",  nullptr, nullptr, 0x75u, 0x40u, 0u, 10, VirtualKeyAction::SendKey},
    {"F7",  "F7",  nullptr, nullptr, 0x76u, 0x41u, 0u, 10, VirtualKeyAction::SendKey},
    {"F8",  "F8",  nullptr, nullptr, 0x77u, 0x42u, 0u, 10, VirtualKeyAction::SendKey},
    {"F9",  "F9",  nullptr, nullptr, 0x78u, 0x43u, 0u, 10, VirtualKeyAction::SendKey},
    {"F10", "F10", nullptr, nullptr, 0x79u, 0x44u, 0u, 10, VirtualKeyAction::SendKey},
    {"F11", "F11", nullptr, nullptr, 0x7au, 0x57u, 0u, 10, VirtualKeyAction::SendKey},
    {"F12", "F12", nullptr, nullptr, 0x7bu, 0x58u, 0u, 11, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kSymRow1 {{
    {"`",  "`",  "~", "~", 0xc0u, 0x29u, 0u,        11, VirtualKeyAction::SendKey},
    {"!",  "!",  nullptr, nullptr, '1', 0x02u, kModShift, 10, VirtualKeyAction::SendKey},
    {"@",  "@",  nullptr, nullptr, '2', 0x03u, kModShift, 10, VirtualKeyAction::SendKey},
    {"#",  "#",  nullptr, nullptr, '3', 0x04u, kModShift, 10, VirtualKeyAction::SendKey},
    {"$",  "$",  nullptr, nullptr, '4', 0x05u, kModShift, 10, VirtualKeyAction::SendKey},
    {"%",  "%",  nullptr, nullptr, '5', 0x06u, kModShift, 10, VirtualKeyAction::SendKey},
    {"^",  "^",  nullptr, nullptr, '6', 0x07u, kModShift, 10, VirtualKeyAction::SendKey},
    {"&",  "&",  nullptr, nullptr, '7', 0x08u, kModShift, 10, VirtualKeyAction::SendKey},
    {"*",  "*",  nullptr, nullptr, '8', 0x09u, kModShift, 10, VirtualKeyAction::SendKey},
    {"(",  "(",  nullptr, nullptr, '9', 0x0au, kModShift, 10, VirtualKeyAction::SendKey},
    {")",  ")",  nullptr, nullptr, '0', 0x0bu, kModShift, 10, VirtualKeyAction::SendKey},
    {"Borrar", "Bksp", nullptr, nullptr, 0x08u, 0x0eu, 0u, 16, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kSymRow2 {{
    {"Ini", "Home", nullptr, nullptr, 0x24u, 0x47u, 0u,        14, VirtualKeyAction::SendKey},
    {"_",   "_",    nullptr, nullptr, 0xbdu, 0x0cu, kModShift, 10, VirtualKeyAction::SendKey},
    {"=",   "=",    nullptr, nullptr, 0xbbu, 0x0du, 0u,        10, VirtualKeyAction::SendKey},
    {"+",   "+",    nullptr, nullptr, 0xbbu, 0x0du, kModShift, 10, VirtualKeyAction::SendKey},
    {"[",   "[",    nullptr, nullptr, 0xdbu, 0x1au, 0u,        10, VirtualKeyAction::SendKey},
    {"]",   "]",    nullptr, nullptr, 0xddu, 0x1bu, 0u,        10, VirtualKeyAction::SendKey},
    {"{",   "{",    nullptr, nullptr, 0xdbu, 0x1au, kModShift, 10, VirtualKeyAction::SendKey},
    {"}",   "}",    nullptr, nullptr, 0xddu, 0x1bu, kModShift, 10, VirtualKeyAction::SendKey},
    {"\\",  "\\",   nullptr, nullptr, 0xdcu, 0x2bu, 0u,        10, VirtualKeyAction::SendKey},
    {"|",   "|",    nullptr, nullptr, 0xdcu, 0x2bu, kModShift, 10, VirtualKeyAction::SendKey},
    {":",   ":",    nullptr, nullptr, 0xbau, 0x27u, kModShift, 10, VirtualKeyAction::SendKey},
    {"Intro", "Enter", nullptr, nullptr, 0x0du, 0x1cu, 0u,     18, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 12> kSymRow3 {{
    {"Fin",  "End",  nullptr, nullptr, 0x23u, 0x4fu, 0u,        14, VirtualKeyAction::SendKey},
    {";",    ";",    nullptr, nullptr, 0xbau, 0x27u, 0u,        10, VirtualKeyAction::SendKey},
    {"'",    "'",    nullptr, nullptr, 0xdeu, 0x28u, 0u,        10, VirtualKeyAction::SendKey},
    {"\"",   "\"",   nullptr, nullptr, 0xdeu, 0x28u, kModShift, 10, VirtualKeyAction::SendKey},
    {"<",    "<",    nullptr, nullptr, 0xbcu, 0x33u, kModShift, 10, VirtualKeyAction::SendKey},
    {">",    ">",    nullptr, nullptr, 0xbeu, 0x34u, kModShift, 10, VirtualKeyAction::SendKey},
    {"?",    "?",    nullptr, nullptr, 0xbfu, 0x35u, kModShift, 10, VirtualKeyAction::SendKey},
    {"~",    "~",    nullptr, nullptr, 0xc0u, 0x29u, kModShift, 10, VirtualKeyAction::SendKey},
    {"RePág","PgUp", nullptr, nullptr, 0x21u, 0x49u, 0u,        12, VirtualKeyAction::SendKey},
    {"AvPág","PgDn", nullptr, nullptr, 0x22u, 0x51u, 0u,        12, VirtualKeyAction::SendKey},
    {"Ins",  "Ins",  nullptr, nullptr, 0x2du, 0x52u, 0u,        10, VirtualKeyAction::SendKey},
    {"↑",    "↑",    nullptr, nullptr, 0x26u, 0x48u, 0u,        12, VirtualKeyAction::SendKey},
}};

constexpr std::array<VKeySpec, 9> kSymRow4 {{
    {"Ctrl",    "Ctrl",  nullptr, nullptr, 0x11u, 0x1du, 0u, 13, VirtualKeyAction::ToggleCtrl},
    {"Alt",     "Alt",   nullptr, nullptr, 0x12u, 0x38u, 0u, 12, VirtualKeyAction::ToggleAlt},
    {"Win",     "Win",   nullptr, nullptr, 0x5bu, 0x5bu, 0u, 12, VirtualKeyAction::ToggleWin},
    {"ABC",     "ABC",   nullptr, nullptr, 0u,    0u,    0u, 15, VirtualKeyAction::ToggleSymbols},
    {"Espacio", "Space", nullptr, nullptr, 0x20u, 0x39u, 0u, 42, VirtualKeyAction::SendKey},
    {"←",       "←",     nullptr, nullptr, 0x25u, 0x4bu, 0u, 10, VirtualKeyAction::SendKey},
    {"↓",       "↓",     nullptr, nullptr, 0x28u, 0x50u, 0u, 10, VirtualKeyAction::SendKey},
    {"→",       "→",     nullptr, nullptr, 0x27u, 0x4du, 0u, 10, VirtualKeyAction::SendKey},
    {"Cerrar",  "Close", nullptr, nullptr, 0u,    0u,    0u, 16, VirtualKeyAction::Close},
}};

struct RowView {
    const VKeySpec* keys = nullptr;
    int count = 0;
};

RowView GetRowView(bool symbols, int row) {
    const int r = std::clamp(row, 0, kRowCount - 1);
    if (symbols) {
        switch (r) {
        case 0: return {kSymRow0.data(), static_cast<int>(kSymRow0.size())};
        case 1: return {kSymRow1.data(), static_cast<int>(kSymRow1.size())};
        case 2: return {kSymRow2.data(), static_cast<int>(kSymRow2.size())};
        case 3: return {kSymRow3.data(), static_cast<int>(kSymRow3.size())};
        default: return {kSymRow4.data(), static_cast<int>(kSymRow4.size())};
        }
    }
    switch (r) {
    case 0: return {kMainRow0.data(), static_cast<int>(kMainRow0.size())};
    case 1: return {kMainRow1.data(), static_cast<int>(kMainRow1.size())};
    case 2: return {kMainRow2.data(), static_cast<int>(kMainRow2.size())};
    case 3: return {kMainRow3.data(), static_cast<int>(kMainRow3.size())};
    default: return {kMainRow4.data(), static_cast<int>(kMainRow4.size())};
    }
}

float RowKeyCenterFraction(const RowView& rv, int col) {
    int total = 0;
    for (int i = 0; i < rv.count; ++i) total += rv.keys[i].weight;
    if (total <= 0) return 0.5f;
    const int c = std::clamp(col, 0, rv.count - 1);
    int acc = 0;
    for (int i = 0; i < c; ++i) acc += rv.keys[i].weight;
    return (static_cast<float>(acc) + static_cast<float>(rv.keys[c].weight) * 0.5f) /
           static_cast<float>(total);
}

int BestColForFraction(const RowView& rv, float frac) {
    int total = 0;
    for (int i = 0; i < rv.count; ++i) total += rv.keys[i].weight;
    if (total <= 0 || rv.count <= 0) return 0;
    int bestCol = 0;
    float bestDist = 999.0f;
    int acc = 0;
    for (int i = 0; i < rv.count; ++i) {
        const float cf = (static_cast<float>(acc) + static_cast<float>(rv.keys[i].weight) * 0.5f) /
                         static_cast<float>(total);
        const float d = std::fabs(cf - frac);
        if (d < bestDist) {
            bestDist = d;
            bestCol = i;
        }
        acc += rv.keys[i].weight;
    }
    return bestCol;
}

const char* DisplayKeyLabel(const VKeySpec& k, const VirtualKeyboardState& st) {
    const bool en = (st.language == 1);
    const bool shifted = st.shiftOnce || st.capsLock;
    if (shifted) {
        const char* sl = en ? k.shiftLabelEn : k.shiftLabelEs;
        if (sl && *sl) return sl;
    }
    return en ? k.labelEn : k.labelEs;
}

uint16_t ActiveModifierMask(const VirtualKeyboardState& st) {
    uint16_t m = 0;
    if (st.shiftOnce || st.capsLock) m |= kModShift;
    if (st.ctrlHeld) m |= kModCtrl;
    if (st.altHeld)  m |= kModAlt;
    if (st.winHeld)  m |= kModWin;
    return m;
}

bool IsKeyModifierActive(const VKeySpec& k, const VirtualKeyboardState& st) {
    switch (k.action) {
    case VirtualKeyAction::ToggleShift:   return st.shiftOnce;
    case VirtualKeyAction::ToggleCaps:    return st.capsLock;
    case VirtualKeyAction::ToggleCtrl:    return st.ctrlHeld;
    case VirtualKeyAction::ToggleAlt:     return st.altHeld;
    case VirtualKeyAction::ToggleWin:     return st.winHeld;
    case VirtualKeyAction::ToggleSymbols: return st.symbolsLayer;
    default: return false;
    }
}

std::string FormatSentBadge(const char* keyLabel, uint16_t mods) {
    std::string out;
    if (mods & kModCtrl)  out += "Ctrl+";
    if (mods & kModAlt)   out += "Alt+";
    if (mods & kModWin)   out += "Win+";
    if (mods & kModShift) out += "Shift+";
    if (keyLabel && *keyLabel) out += keyLabel;
    return out;
}

}  // namespace

void ComputeVirtualKeyboardDimensions(int fbWidth, int fbHeight,
                                      int& outW, int& outH,
                                      int& outOffsetX, int& outOffsetY) {
    const int safeW = (fbWidth > 0) ? fbWidth : 1920;
    const int safeH = (fbHeight > 0) ? fbHeight : 1080;
    int w = theme::ScaleX(1120, safeW);
    int h = theme::ScaleY(376, safeH);
    const int marginX = std::max(16, theme::ScaleX(24, safeW));
    const int marginBottom = std::max(14, theme::ScaleY(24, safeH));
    w = std::clamp(w, std::min(560, safeW - marginX * 2), std::max(560, safeW - marginX * 2));
    h = std::clamp(h, 210, std::max(210, safeH - marginBottom * 2));
    w = (w + 3) & ~3;  // multiplo de 4 para pitch BGRA limpio
    outW = w;
    outH = h;
    outOffsetX = std::max(0, (safeW - w) / 2);
    outOffsetY = std::max(0, safeH - h - marginBottom);
}

void ResetVirtualKeyboardState(VirtualKeyboardState& st, int language) {
    st.language = (language == 1) ? 1 : 0;
    st.open = true;
    st.cursorRow = 2;
    st.cursorCol = 5;
    st.shiftOnce = false;
    st.ctrlHeld = false;
    st.altHeld = false;
    st.winHeld = false;
    st.symbolsLayer = false;
    st.lastSentLabel.clear();
    ClampVirtualKeyboardState(st);
}

int VirtualKeyboardRowCount() {
    return kRowCount;
}

int VirtualKeyboardColCount(const VirtualKeyboardState& st, int row) {
    return GetRowView(st.symbolsLayer, row).count;
}

void ClampVirtualKeyboardState(VirtualKeyboardState& st) {
    st.cursorRow = std::clamp(st.cursorRow, 0, kRowCount - 1);
    const RowView rv = GetRowView(st.symbolsLayer, st.cursorRow);
    st.cursorCol = (rv.count > 0) ? std::clamp(st.cursorCol, 0, rv.count - 1) : 0;
}

void VirtualKeyboardMove(VirtualKeyboardState& st, int dRow, int dCol) {
    ClampVirtualKeyboardState(st);
    if (dRow != 0) {
        const RowView oldRv = GetRowView(st.symbolsLayer, st.cursorRow);
        const float frac = RowKeyCenterFraction(oldRv, st.cursorCol);
        const int step = (dRow > 0) ? 1 : -1;
        st.cursorRow = (st.cursorRow + step + kRowCount) % kRowCount;
        const RowView newRv = GetRowView(st.symbolsLayer, st.cursorRow);
        st.cursorCol = BestColForFraction(newRv, frac);
    }
    if (dCol != 0) {
        const RowView rv = GetRowView(st.symbolsLayer, st.cursorRow);
        if (rv.count > 0) {
            const int step = (dCol > 0) ? 1 : -1;
            st.cursorCol = (st.cursorCol + step + rv.count) % rv.count;
        }
    }
}

VirtualKeyEvent VirtualKeyboardActivateFocused(VirtualKeyboardState& st) {
    ClampVirtualKeyboardState(st);
    VirtualKeyEvent ev{};
    const RowView rv = GetRowView(st.symbolsLayer, st.cursorRow);
    if (rv.count <= 0) return ev;
    const VKeySpec& k = rv.keys[st.cursorCol];

    switch (k.action) {
    case VirtualKeyAction::ToggleShift:
        st.shiftOnce = !st.shiftOnce;
        ev.action = VirtualKeyAction::ToggleShift;
        return ev;
    case VirtualKeyAction::ToggleCaps:
        st.capsLock = !st.capsLock;
        if (st.capsLock) st.shiftOnce = false;
        ev.action = VirtualKeyAction::ToggleCaps;
        return ev;
    case VirtualKeyAction::ToggleCtrl:
        st.ctrlHeld = !st.ctrlHeld;
        ev.action = VirtualKeyAction::ToggleCtrl;
        return ev;
    case VirtualKeyAction::ToggleAlt:
        st.altHeld = !st.altHeld;
        ev.action = VirtualKeyAction::ToggleAlt;
        return ev;
    case VirtualKeyAction::ToggleWin:
        st.winHeld = !st.winHeld;
        ev.action = VirtualKeyAction::ToggleWin;
        return ev;
    case VirtualKeyAction::ToggleSymbols: {
        const float frac = RowKeyCenterFraction(rv, st.cursorCol);
        st.symbolsLayer = !st.symbolsLayer;
        const RowView nextRv = GetRowView(st.symbolsLayer, st.cursorRow);
        st.cursorCol = BestColForFraction(nextRv, frac);
        ev.action = VirtualKeyAction::ToggleSymbols;
        return ev;
    }
    case VirtualKeyAction::Close:
        ev.action = VirtualKeyAction::Close;
        return ev;
    case VirtualKeyAction::SendKey: {
        uint16_t mods = static_cast<uint16_t>(ActiveModifierMask(st) | k.intrinsicMods);
        // CapsLock solo aplica Shift a letras alfabeticas (no a numeros/simbolos/especiales)
        const bool isLetter = (k.keycode >= 'A' && k.keycode <= 'Z') ||
                              (st.language == 0 && k.keycode == 0xbau && !st.symbolsLayer);
        if (!isLetter && st.capsLock && !st.shiftOnce && (k.intrinsicMods & kModShift) == 0) {
            mods = static_cast<uint16_t>(mods & ~kModShift);
        }
        ev.action = VirtualKeyAction::SendKey;
        ev.keycode = k.keycode;
        ev.scancode = k.scancode;
        ev.modifiers = mods;
        const char* disp = DisplayKeyLabel(k, st);
        ev.label = FormatSentBadge(disp, static_cast<uint16_t>(mods & ~kModShift));
        st.lastSentLabel = ev.label;

        // Liberar modificadores de un solo uso tras emitir la tecla
        st.shiftOnce = false;
        st.ctrlHeld = false;
        st.altHeld = false;
        st.winHeld = false;
        return ev;
    }
    default:
        return ev;
    }
}

VirtualKeyEvent VirtualKeyboardQuickBackspace(VirtualKeyboardState& st) {
    VirtualKeyEvent ev{};
    ev.action = VirtualKeyAction::SendKey;
    ev.keycode = 0x08u;
    ev.scancode = 0x0eu;
    ev.modifiers = static_cast<uint16_t>(ActiveModifierMask(st) & ~kModShift);
    ev.label = (st.language == 1) ? "Bksp" : "Borrar";
    st.lastSentLabel = ev.label;
    st.ctrlHeld = false;
    st.altHeld = false;
    st.winHeld = false;
    return ev;
}

VirtualKeyEvent VirtualKeyboardQuickSpace(VirtualKeyboardState& st) {
    VirtualKeyEvent ev{};
    ev.action = VirtualKeyAction::SendKey;
    ev.keycode = 0x20u;
    ev.scancode = 0x39u;
    ev.modifiers = 0u;
    ev.label = (st.language == 1) ? "Space" : "Espacio";
    st.lastSentLabel = ev.label;
    return ev;
}

VirtualKeyEvent VirtualKeyboardQuickEnter(VirtualKeyboardState& st) {
    VirtualKeyEvent ev{};
    ev.action = VirtualKeyAction::SendKey;
    ev.keycode = 0x0du;
    ev.scancode = 0x1cu;
    ev.modifiers = static_cast<uint16_t>(ActiveModifierMask(st) & ~kModShift);
    ev.label = (st.language == 1) ? "Enter" : "Intro";
    st.lastSentLabel = ev.label;
    st.ctrlHeld = false;
    st.altHeld = false;
    st.winHeld = false;
    return ev;
}

void VirtualKeyboardToggleShift(VirtualKeyboardState& st) {
    st.shiftOnce = !st.shiftOnce;
}

void VirtualKeyboardToggleSymbols(VirtualKeyboardState& st) {
    ClampVirtualKeyboardState(st);
    const RowView oldRv = GetRowView(st.symbolsLayer, st.cursorRow);
    const float frac = RowKeyCenterFraction(oldRv, st.cursorCol);
    st.symbolsLayer = !st.symbolsLayer;
    const RowView newRv = GetRowView(st.symbolsLayer, st.cursorRow);
    st.cursorCol = BestColForFraction(newRv, frac);
}

VirtualKeyboardLayout DrawVirtualKeyboard(Canvas& canvas,
                                          const FontRenderer& font,
                                          const VirtualKeyboardState& st,
                                          uint32_t nowMs) {
    (void)nowMs;
    VirtualKeyboardLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    if (W <= 0 || H <= 0) return layout;

    const auto sx = [W](int v) { return (v * W + 560) / 1120; };
    const auto sy = [H](int v) { return (v * H + 188) / 376; };
    const bool en = (st.language == 1);

    layout.panelRect = Rect{0, 0, W, H};
    canvas.Clear(Rgba{10, 14, 19, 255});

    const int rad = std::max(10, sy(16));
    canvas.FillRoundedGradientV(layout.panelRect, rad, Rgba{17, 22, 29, 255}, Rgba{11, 14, 19, 255});
    canvas.DrawRoundedRectOutline(layout.panelRect, rad, 2, theme::kBorderStrong);
    canvas.FillRoundedRect(Rect{sx(28), sy(3), W - sx(56), std::max(3, sy(4))}, 2, theme::kLime);

    const int padX = sx(18);
    const int innerW = W - padX * 2;
    const int headerY = sy(14);
    const int headerH = sy(34);

    // 1. Cabecera compacta: titulo + capa activa + badges de modificadores + leyenda DS4
    const int titlePx = std::max(12, sy(16));
    const int badgePx = std::max(10, sy(13));
    const char* titleStr = en ? "VIRTUAL KEYBOARD · EN" : "TECLADO VIRTUAL · ES";
    const int titleW = font.DrawText(canvas, padX, headerY + (headerH - titlePx) / 2,
                                     titleStr, titlePx, theme::kTextPrimary, TextAlign::Left);

    int badgeX = padX + titleW + sx(12);
    auto drawBadge = [&](const char* txt, Rgba fill, Rgba border, Rgba fg) {
        const int bw = font.MeasureText(txt, badgePx).width + sx(16);
        const int bh = std::max(20, sy(24));
        const Rect br{badgeX, headerY + (headerH - bh) / 2, bw, bh};
        canvas.FillRoundedRect(br, bh / 2, fill);
        canvas.DrawRoundedRectOutline(br, bh / 2, 1, border);
        font.DrawText(canvas, br.x + br.w / 2, br.y + (bh - badgePx) / 2,
                      txt, badgePx, fg, TextAlign::Center);
        badgeX += bw + sx(6);
    };

    const char* layerTxt = st.symbolsLayer
                               ? (en ? "SYM · F1-F12" : "SÍMB · F1-F12")
                               : ((st.shiftOnce || st.capsLock)
                                      ? (en ? "UPPER" : "MAYÚS")
                                      : "QWERTY");
    drawBadge(layerTxt,
              st.symbolsLayer ? Rgba{22, 42, 68, 255} : theme::kLimeSoftFill,
              st.symbolsLayer ? theme::kAccentBlue : theme::kLime,
              st.symbolsLayer ? theme::kAccentBlue : theme::kLime);

    if (st.capsLock)  drawBadge("CAPS", theme::kLimeSoftFill, theme::kLime, theme::kLime);
    if (st.shiftOnce) drawBadge("SHIFT", theme::kLimeSoftFill, theme::kLime, theme::kLime);
    if (st.ctrlHeld)  drawBadge("CTRL", Rgba{22, 42, 68, 255}, theme::kAccentBlue, theme::kAccentBlue);
    if (st.altHeld)   drawBadge("ALT",  Rgba{22, 42, 68, 255}, theme::kAccentBlue, theme::kAccentBlue);
    if (st.winHeld)   drawBadge("WIN",  Rgba{22, 42, 68, 255}, theme::kAccentBlue, theme::kAccentBlue);
    if (!st.lastSentLabel.empty() && badgeX < padX + innerW / 2) {
        const std::string sentTxt = (en ? "Sent: " : "Env: ") + st.lastSentLabel;
        drawBadge(sentTxt.c_str(), Rgba{20, 26, 34, 255}, theme::kBorderSubtle, theme::kTextSecondary);
    }

    const char* hintStr = en ? "X Key · [] Bksp · ^ Space · L2 Shift · R2 Enter · O Close"
                             : "X Tecla · [] Borrar · ^ Espacio · L2 Mayús · R2 Intro · O Cerrar";
    const int hintMaxW = std::max(sx(120), (padX + innerW) - badgeX - sx(8));
    if (hintMaxW >= sx(140)) {
        font.DrawTextEllipsis(canvas, padX + innerW, headerY + (headerH - badgePx) / 2,
                              hintMaxW, hintStr, badgePx, theme::kTextMuted, TextAlign::Right);
    }

    // 2. Rejilla de 5 filas de teclas con anchos proporcionales exactos
    const int gridTop = headerY + headerH + sy(10);
    const int padBottom = sy(14);
    const int rowGap = std::max(4, sy(7));
    const int keyGap = std::max(4, sx(6));
    const int availH = std::max(100, H - gridTop - padBottom);
    const int keyH = std::max(24, (availH - rowGap * (kRowCount - 1)) / kRowCount);
    const int keyRad = std::max(6, sy(9));
    const int keyPx = std::max(12, sy(18));
    const int keySmallPx = std::max(11, sy(14));

    layout.keyRects.clear();
    layout.keyRects.reserve(64);

    for (int r = 0; r < kRowCount; ++r) {
        const RowView rv = GetRowView(st.symbolsLayer, r);
        if (rv.count <= 0) continue;

        int totalWeight = 0;
        for (int c = 0; c < rv.count; ++c) totalWeight += rv.keys[c].weight;
        const int usableW = std::max(100, innerW - keyGap * (rv.count - 1));
        const int y = gridTop + r * (keyH + rowGap);

        int x = padX;
        int accWeight = 0;
        for (int c = 0; c < rv.count; ++c) {
            const VKeySpec& k = rv.keys[c];
            accWeight += k.weight;
            const int targetRight = (c == rv.count - 1)
                                        ? (padX + innerW)
                                        : (padX + (usableW * accWeight) / totalWeight + c * keyGap);
            const int kw = std::max(20, targetRight - x);
            const Rect kr{x, y, kw, keyH};
            layout.keyRects.push_back(kr);

            const bool focused = (r == st.cursorRow && c == st.cursorCol);
            const bool modActive = IsKeyModifierActive(k, st);
            const bool isClose = (k.action == VirtualKeyAction::Close);
            const bool isEnter = (k.action == VirtualKeyAction::SendKey && k.keycode == 0x0du);
            const bool isSpecial = (k.action != VirtualKeyAction::SendKey || k.weight >= 12);

            Rgba fillCol = isSpecial ? Rgba{24, 31, 40, 255} : theme::kSurfaceElevated;
            Rgba borderCol = theme::kBorderSubtle;
            Rgba textCol = theme::kTextPrimary;

            if (isClose) {
                fillCol = Rgba{46, 22, 25, 255};
                borderCol = Rgba{110, 48, 52, 255};
                textCol = theme::kDanger;
            } else if (isEnter) {
                fillCol = Rgba{24, 40, 20, 255};
                borderCol = theme::kLimeDark;
                textCol = theme::kLime;
            } else if (modActive) {
                fillCol = (k.action == VirtualKeyAction::ToggleShift || k.action == VirtualKeyAction::ToggleCaps)
                              ? theme::kLimeSoftFill
                              : Rgba{22, 42, 68, 255};
                borderCol = (k.action == VirtualKeyAction::ToggleShift || k.action == VirtualKeyAction::ToggleCaps)
                                ? theme::kLime
                                : theme::kAccentBlue;
                textCol = borderCol;
            }

            if (focused) {
                const Rgba focusOut = isClose ? theme::kDanger : theme::kLime;
                const Rgba focusFill = isClose ? Rgba{118, 30, 34, 255} : theme::kLime;
                canvas.DrawRoundedGlow(kr, keyRad, std::max(2, sx(4)),
                                       isClose ? theme::kDanger.withAlpha(110) : theme::kLimeGlow);
                canvas.FillRoundedRect(kr, keyRad, focusFill);
                canvas.DrawRoundedRectOutline(kr, keyRad, 2, focusOut);
                textCol = isClose ? theme::kTextPrimary : theme::kTextOnLime;
            } else {
                canvas.FillRoundedRect(kr, keyRad, fillCol);
                canvas.DrawRoundedRectOutline(kr, keyRad, 1, borderCol);
            }

            const char* lbl = DisplayKeyLabel(k, st);
            const int usePx = (std::char_traits<char>::length(lbl) >= 4) ? keySmallPx : keyPx;
            font.DrawTextEllipsis(canvas, kr.x + kr.w / 2, kr.y + (kr.h - usePx) / 2,
                                  std::max(10, kr.w - sx(8)), lbl, usePx, textCol, TextAlign::Center);

            x = targetRight + keyGap;
        }
    }

    return layout;
}

}  // namespace p4n::ui
