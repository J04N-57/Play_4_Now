/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_topbar.hpp"

#include <algorithm>

namespace p4n::ui {

namespace {

const char* TabLabel(int idx, int language) {
    static const char* const kEs[4] = {"Biblioteca", "Tienda", "Buscar", "Configuración"};
    static const char* const kEn[4] = {"Library", "Store", "Search", "Settings"};
    const int i = std::clamp(idx, 0, 3);
    return (language == 1) ? kEn[i] : kEs[i];
}

NavIcon TabIcon(int idx) {
    switch (idx) {
    case 0: return NavIcon::Library;
    case 1: return NavIcon::Store;
    case 2: return NavIcon::Search;
    default: return NavIcon::Settings;
    }
}

}  // namespace

TopBarLayout ComputeTopBarLayout(int canvasWidth, int canvasHeight) {
    TopBarLayout l{};
    const int w = std::max(320, canvasWidth);
    const int h = std::max(240, canvasHeight);
    const auto sx = [w](int v) { return theme::ScaleX(v, w); };
    const auto sy = [h](int v) { return theme::ScaleY(v, h); };

    const int barH = sy(theme::kTopBarHeight);
    const int marginX = sx(theme::kMarginX);
    l.barRect = Rect{0, 0, w, barH};

    const int logoH = sy(52);
    l.logoRect = Rect{marginX, (barH - logoH) / 2, sx(280), logoH};

    const int tabH = sy(50);
    const int tabY = (barH - tabH) / 2;
    const int tabGap = sx(14);
    const int tabWidths[4] = {sx(196), sx(158), sx(158), sx(214)};
    int curX = sx(448);
    for (int i = 0; i < 4; ++i) {
        l.tabRects[static_cast<size_t>(i)] = Rect{curX, tabY, tabWidths[i], tabH};
        curX += tabWidths[i] + tabGap;
    }

    const int profW = sx(224);
    const int profH = sy(52);
    l.profileRect = Rect{w - marginX - profW, (barH - profH) / 2, profW, profH};

    return l;
}

TopBarLayout DrawTopBar(Canvas& canvas, const FontRenderer& font,
                        const TopBarState& state,
                        const RgbaImage* brandLogo) {
    const TopBarLayout l = ComputeTopBarLayout(canvas.Width(), canvas.Height());
    const int w = canvas.Width();
    const int h = canvas.Height();
    const auto sx = [w](int v) { return theme::ScaleX(v, w); };
    const auto sy = [h](int v) { return theme::ScaleY(v, h); };

    canvas.FillRect(l.barRect, theme::kBgTopBar);
    canvas.FillRect(Rect{0, l.barRect.bottom() - 1, w, 1}, theme::kDivider);

    int brandTextX = l.logoRect.x;
    if (brandLogo && brandLogo->valid()) {
        const int iconBox = l.logoRect.h;
        canvas.BlitImageContain(*brandLogo, Rect{l.logoRect.x, l.logoRect.y, iconBox, iconBox}, 255);
        brandTextX = l.logoRect.x + iconBox + sx(14);
    }
    const int brandPx = std::max(16, sy(26));
    const int brandY = l.barRect.y + (l.barRect.h - brandPx) / 2;
    const int wPlay = font.DrawText(canvas, brandTextX, brandY, "PLAY 4 ", brandPx, theme::kTextPrimary);
    font.DrawText(canvas, brandTextX + wPlay, brandY, "NOW", brandPx, theme::kLime);

    const int cy = l.barRect.y + l.barRect.h / 2;
    const int shoulderSize = std::max(18, sy(24));
    DrawPadGlyph(canvas, font, l.tabRects[0].x - sx(54), cy, shoulderSize, PadGlyph::L1);

    const int tabFontPx = std::max(14, sy(21));
    const int tabRadius = std::max(8, sy(theme::kPillRadius));
    for (int i = 0; i < 4; ++i) {
        const Rect& tr = l.tabRects[static_cast<size_t>(i)];
        const bool isActive = (static_cast<int>(state.activeTab) == i);

        if (isActive) {
            if (state.topBarFocused) {
                canvas.DrawRoundedGlow(tr, tabRadius, std::max(4, sx(8)), theme::kLimeGlow);
            }
            canvas.FillRoundedRect(tr, tabRadius, theme::kLime);
            if (state.topBarFocused) {
                canvas.DrawRoundedRectOutline(tr, tabRadius, 2, theme::kLimeBright);
            }
        } else {
            canvas.FillRoundedRect(tr, tabRadius, theme::kSurface);
            canvas.DrawRoundedRectOutline(tr, tabRadius, 1, theme::kBorderSubtle);
        }

        const Rgba fg = isActive ? theme::kTextOnLime : theme::kTextPrimary;
        const int iconS = std::max(14, sy(22));
        const int iconX = tr.x + sx(16);
        const int iconY = tr.y + (tr.h - iconS) / 2;
        DrawNavIcon(canvas, Rect{iconX, iconY, iconS, iconS}, TabIcon(i), fg);

        const int textX = iconX + iconS + sx(11);
        const int maxTextW = tr.right() - textX - sx(12);
        font.DrawTextEllipsis(canvas, textX, tr.y + (tr.h - tabFontPx) / 2,
                              maxTextW, TabLabel(i, state.language), tabFontPx, fg, TextAlign::Left);
    }

    DrawPadGlyph(canvas, font, l.tabRects[3].right() + sx(14), cy, shoulderSize, PadGlyph::R1);

    const int divX = l.profileRect.x - sx(22);
    canvas.FillRect(Rect{divX, l.barRect.y + sy(24), 1, l.barRect.h - sy(48)}, theme::kDivider);

    const bool profileActive = (state.activeTab == UiTab::Profile) || state.profileMenuOpen;
    const int profRadius = std::max(10, sy(26));
    if (profileActive) {
        canvas.DrawRoundedGlow(l.profileRect, profRadius, std::max(4, sx(7)), theme::kLimeGlow);
        canvas.FillRoundedRect(l.profileRect, profRadius, theme::kSurfaceHover);
        canvas.DrawRoundedRectOutline(l.profileRect, profRadius, 2, theme::kLime);
    } else {
        canvas.FillRoundedRect(l.profileRect, profRadius, theme::kSurface);
        canvas.DrawRoundedRectOutline(l.profileRect, profRadius, 1, theme::kBorderSubtle);
    }

    const float avatarR = static_cast<float>(l.profileRect.h - sy(12)) * 0.5f;
    const float avatarCx = static_cast<float>(l.profileRect.x + sx(8)) + avatarR;
    const float avatarCy = static_cast<float>(l.profileRect.y) + static_cast<float>(l.profileRect.h) * 0.5f;
    canvas.FillCircle(avatarCx, avatarCy, avatarR, theme::kSurfaceElevated);
    const int avBox = static_cast<int>(avatarR * 1.4f);
    DrawNavIcon(canvas,
                Rect{static_cast<int>(avatarCx) - avBox / 2, static_cast<int>(avatarCy) - avBox / 2, avBox, avBox},
                NavIcon::Profile,
                state.signedIn ? theme::kTextPrimary : theme::kTextMuted);

    const Rgba dotCol = state.hasRecoverableSession
                            ? theme::kWarning
                            : (state.signedIn ? theme::kOnline : theme::kTextMuted);
    const float dotR = std::max(4.0f, static_cast<float>(sy(6)));
    canvas.FillCircle(avatarCx + avatarR * 0.68f, avatarCy + avatarR * 0.68f, dotR + 1.5f, theme::kBgTopBar);
    canvas.FillCircle(avatarCx + avatarR * 0.68f, avatarCy + avatarR * 0.68f, dotR, dotCol);

    const std::string display = !state.userName.empty()
                                    ? state.userName
                                    : (state.signedIn ? (state.language == 1 ? "Account" : "Cuenta")
                                                      : (state.language == 1 ? "Sign in" : "Iniciar"));
    const int nameX = static_cast<int>(avatarCx + avatarR) + sx(10);
    const int chevSize = std::max(12, sy(16));
    const int chevX = l.profileRect.right() - sx(14) - chevSize;
    const int namePx = std::max(13, sy(18));
    font.DrawTextEllipsis(canvas, nameX, l.profileRect.y + (l.profileRect.h - namePx) / 2,
                          std::max(16, chevX - nameX - sx(6)), display.c_str(), namePx,
                          theme::kTextPrimary, TextAlign::Left);
    DrawNavIcon(canvas, Rect{chevX, l.profileRect.y + (l.profileRect.h - chevSize) / 2, chevSize, chevSize},
                NavIcon::ChevronDown, profileActive ? theme::kLime : theme::kTextSecondary);

    return l;
}

int HitTestTopBar(const TopBarLayout& layout, int x, int y) {
    if (!layout.barRect.contains(x, y)) return -1;
    for (int i = 0; i < 4; ++i) {
        if (layout.tabRects[static_cast<size_t>(i)].contains(x, y)) return i;
    }
    if (layout.profileRect.contains(x, y)) return static_cast<int>(UiTab::Profile);
    return -1;
}

}  // namespace p4n::ui
