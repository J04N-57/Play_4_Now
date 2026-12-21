/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_game_detail_view.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string DetailUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

std::string DetailShortStore(const std::string& raw) {
    if (raw.empty()) return "GFN";
    const std::string up = DetailUpperAscii(raw);
    if (up.find("STEAM") != std::string::npos) return "STEAM";
    if (up.find("EPIC") != std::string::npos) return "EPIC GAMES";
    if (up.find("UBI") != std::string::npos || up.find("UPLAY") != std::string::npos) return "UBISOFT";
    if (up.find("XBOX") != std::string::npos || up.find("MICROSOFT") != std::string::npos) return "XBOX";
    if (up.find("EA") == 0 || up.find("ORIGIN") != std::string::npos) return "EA APP";
    if (up.find("GOG") != std::string::npos) return "GOG";
    if (up.find("BATTLE") != std::string::npos) return "BATTLE.NET";
    return up.size() > 14 ? up.substr(0, 14) : up;
}

Rgba DetailStoreBg(const std::string& store) {
    const std::string up = DetailShortStore(store);
    if (up == "STEAM") return Rgba{32, 58, 82, 240};
    if (up == "EPIC GAMES") return Rgba{44, 48, 56, 240};
    if (up == "UBISOFT") return Rgba{36, 58, 112, 240};
    if (up == "XBOX") return Rgba{22, 104, 42, 240};
    if (up == "GOG") return Rgba{92, 42, 118, 240};
    if (up == "EA APP") return Rgba{122, 34, 42, 240};
    if (up == "BATTLE.NET") return Rgba{22, 74, 128, 240};
    return Rgba{30, 38, 48, 240};
}

std::vector<std::string> EffectiveStores(const GameDetailState& st) {
    std::vector<std::string> out;
    for (const auto& s : st.availableStores) {
        if (s.empty()) continue;
        const std::string norm = DetailShortStore(s);
        bool dup = false;
        for (const auto& ex : out) {
            if (DetailShortStore(ex) == norm) { dup = true; break; }
        }
        if (!dup) out.push_back(s);
    }
    if (out.empty()) {
        out.push_back(st.store.empty() ? std::string("STEAM") : st.store);
    }
    return out;
}

bool CanClaimFree(const GameDetailState& st) {
    return !st.linked && !st.isActiveRecoverableGame && st.isFreeToPlay && st.hasLaunchId;
}

constexpr int kDetailVisibleScreenshots = 4;

std::string DetailShotSizedUrl(const std::string& raw, int width) {
    if (raw.empty()) return {};
    if (raw.find("img.nvidiagrid.net") != std::string::npos && raw.find(";w=") == std::string::npos) {
        return raw + ";w=" + std::to_string(width);
    }
    return raw;
}

std::string FormatDetailGenres(const std::string& raw, int language) {
    if (raw.empty()) return {};
    const bool en = (language == 1);
    auto mapToken = [en](const std::string& tok) -> std::string {
        const std::string up = DetailUpperAscii(tok);
        if (up == "ACTION") return en ? "Action" : "Acción";
        if (up == "ADVENTURE") return en ? "Adventure" : "Aventura";
        if (up == "FIRST_PERSON_SHOOTER" || up == "FPS") return en ? "First-Person Shooter" : "Shooter en primera persona";
        if (up == "SHOOTER" || up == "THIRD_PERSON_SHOOTER") return "Shooter";
        if (up == "ROLE_PLAYING" || up == "RPG") return en ? "RPG" : "Rol (RPG)";
        if (up == "STRATEGY") return en ? "Strategy" : "Estrategia";
        if (up == "SIMULATION") return en ? "Simulation" : "Simulación";
        if (up == "RACING") return en ? "Racing" : "Carreras";
        if (up == "SPORTS") return en ? "Sports" : "Deportes";
        if (up == "INDIE") return "Indie";
        if (up == "SURVIVAL") return en ? "Survival" : "Supervivencia";
        if (up == "HORROR") return en ? "Horror" : "Terror";
        if (up == "PLATFORMER") return en ? "Platformer" : "Plataformas";
        if (up == "PUZZLE") return en ? "Puzzle" : "Puzles";
        if (up == "OPEN_WORLD") return en ? "Open World" : "Mundo abierto";
        if (up == "MULTIPLAYER") return en ? "Multiplayer" : "Multijugador";
        if (up == "CO_OP" || up == "COOP") return en ? "Co-op" : "Cooperativo";
        if (up == "ARCADE") return "Arcade";
        if (up == "FIGHTING") return en ? "Fighting" : "Lucha";
        if (up == "CASUAL" || up == "FAMILY") return en ? "Family" : "Familiar";
        if (up == "MMO" || up == "MASSIVELY_MULTIPLAYER") return "MMO";
        if (up == "FREE_TO_PLAY") return en ? "Free to Play" : "Gratuito";
        std::string pretty;
        bool capNext = true;
        for (unsigned char c : tok) {
            if (c == '_') {
                pretty.push_back(' ');
                capNext = true;
            } else if (capNext) {
                pretty.push_back(static_cast<char>(std::toupper(c)));
                capNext = false;
            } else {
                pretty.push_back(static_cast<char>(std::tolower(c)));
            }
        }
        return pretty;
    };

    std::string out;
    size_t start = 0;
    while (start <= raw.size()) {
        const size_t comma = raw.find(',', start);
        std::string part = (comma == std::string::npos) ? raw.substr(start) : raw.substr(start, comma - start);
        while (!part.empty() && part.front() == ' ') part.erase(part.begin());
        while (!part.empty() && part.back() == ' ') part.pop_back();
        if (!part.empty()) {
            if (!out.empty()) out += " • ";
            out += mapToken(part);
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

int DetailActionCount(const GameDetailState& st) {
    // Free-to-play no reclamado: [0] Reclamar gratis | [1] Tienda (QR) | [2] Favorito
    // Juego de pago no poseido:   [0] Adquirir en tienda (QR) | [1] Favorito  (SIN boton de cola)
    // Juego en biblioteca:        [0] Jugar / Reanudar / Iniciar sesion | [1] Favorito
    return CanClaimFree(st) ? 3 : 2;
}

}  // namespace

std::string GameDetailActiveStore(const GameDetailState& st) {
    const auto stores = EffectiveStores(st);
    const int idx = std::clamp(st.selectedStoreIndex, 0, static_cast<int>(stores.size()) - 1);
    return stores[static_cast<size_t>(idx)];
}

void GameDetailCycleStore(GameDetailState& st, int dir) {
    if (dir == 0) return;
    const auto stores = EffectiveStores(st);
    if (stores.size() <= 1) return;
    const int n = static_cast<int>(stores.size());
    const int step = (dir > 0) ? 1 : -1;
    st.selectedStoreIndex = (st.selectedStoreIndex + step + n) % n;
}

void ClampGameDetailState(GameDetailState& st) {
    const auto stores = EffectiveStores(st);
    st.selectedStoreIndex = std::clamp(st.selectedStoreIndex, 0, static_cast<int>(stores.size()) - 1);
    const int n = DetailActionCount(st);
    st.selectedAction = std::clamp(st.selectedAction, 0, n - 1);

    const int shotCount = static_cast<int>(st.screenshotUrls.size());
    if (shotCount <= 0) {
        st.focusRow = 0;
        st.selectedScreenshot = 0;
        st.screenshotScroll = 0;
        st.screenshotModalOpen = false;
    } else {
        st.focusRow = std::clamp(st.focusRow, 0, 1);
        st.selectedScreenshot = std::clamp(st.selectedScreenshot, 0, shotCount - 1);
        const int maxScroll = std::max(0, shotCount - kDetailVisibleScreenshots);
        st.screenshotScroll = std::clamp(st.screenshotScroll, 0, maxScroll);
        if (st.selectedScreenshot < st.screenshotScroll) {
            st.screenshotScroll = st.selectedScreenshot;
        } else if (st.selectedScreenshot >= st.screenshotScroll + kDetailVisibleScreenshots) {
            st.screenshotScroll = st.selectedScreenshot - kDetailVisibleScreenshots + 1;
        }
    }
}

GameDetailCommand GameDetailMoveVertical(GameDetailState& st, int dir) {
    GameDetailCommand cmd{};
    if (dir == 0 || st.qrModalOpen || st.screenshotModalOpen) return cmd;
    ClampGameDetailState(st);
    if (st.screenshotUrls.empty()) {
        st.focusRow = 0;
        return cmd;
    }
    if (dir > 0 && st.focusRow == 0) {
        st.focusRow = 1;
    } else if (dir < 0 && st.focusRow == 1) {
        st.focusRow = 0;
    }
    ClampGameDetailState(st);
    return cmd;
}

GameDetailCommand GameDetailMoveHorizontal(GameDetailState& st, int dir) {
    GameDetailCommand cmd{};
    if (dir == 0) return cmd;
    if (st.qrModalOpen) {
        // Dentro del modal QR, Izquierda/Derecha cambia la tienda para mostrar su QR correspondiente
        GameDetailCycleStore(st, dir);
        return cmd;
    }
    ClampGameDetailState(st);
    const int step = (dir > 0) ? 1 : -1;
    if ((st.screenshotModalOpen || st.focusRow == 1) && !st.screenshotUrls.empty()) {
        const int sn = static_cast<int>(st.screenshotUrls.size());
        st.selectedScreenshot = (st.selectedScreenshot + step + sn) % sn;
        ClampGameDetailState(st);
        return cmd;
    }
    const int n = DetailActionCount(st);
    st.selectedAction = (st.selectedAction + step + n) % n;
    return cmd;
}

GameDetailCommand GameDetailActivate(GameDetailState& st) {
    GameDetailCommand cmd{};
    cmd.catalogIndex = st.catalogIndex;
    cmd.fromStore = st.fromStore;
    cmd.selectedStore = GameDetailActiveStore(st);

    if (st.screenshotModalOpen) {
        st.screenshotModalOpen = false;
        return cmd;
    }

    if (st.qrModalOpen) {
        // v1.26.12: NO iniciar cola desde el modal QR cuando el usuario no posee el juego.
        st.qrModalOpen = false;
        return cmd;
    }

    ClampGameDetailState(st);

    if (st.focusRow == 1 && !st.screenshotUrls.empty()) {
        st.screenshotModalOpen = true;
        return cmd;
    }

    if (st.selectedAction == 0) {
        if (st.isActiveRecoverableGame) {
            cmd.kind = GameDetailCommandKind::ResumeSession;
            return cmd;
        }
        if (GameRequiresTierUpgrade(st.minTier, st.userTier)) {
            return cmd;
        }
        if (st.linked) {
            if (!st.signedIn) {
                cmd.kind = GameDetailCommandKind::OpenLogin;
                return cmd;
            }
            if (st.hasLaunchId) {
                cmd.kind = GameDetailCommandKind::LaunchGame;
                return cmd;
            }
        }
        if (CanClaimFree(st)) {
            cmd.kind = GameDetailCommandKind::ClaimFreeGame;
            return cmd;
        }
        // Juego de pago no poseido -> abrir modal de tiendas/QR (sin hacer cola)
        st.qrModalOpen = true;
        return cmd;
    }

    if (CanClaimFree(st) && st.selectedAction == 1) {
        st.qrModalOpen = true;
        return cmd;
    }

    cmd.kind = GameDetailCommandKind::ToggleFavorite;
    return cmd;
}

GameDetailCommand GameDetailCancel(GameDetailState& st) {
    GameDetailCommand cmd{};
    if (st.screenshotModalOpen) {
        st.screenshotModalOpen = false;
        return cmd;
    }
    if (st.qrModalOpen) {
        st.qrModalOpen = false;
        return cmd;
    }
    cmd.kind = GameDetailCommandKind::Back;
    return cmd;
}

GameDetailLayout DrawGameDetailView(Canvas& canvas,
                                    const FontRenderer& font,
                                    const GameDetailState& st,
                                    UiImageCache* imageCache,
                                    const RgbaImage* brandLogo,
                                    const QrEncoderFn& qrEncoder,
                                    uint32_t nowMs) {
    GameDetailLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    std::shared_ptr<const RgbaImage> heroImg;
    if (imageCache) {
        const std::string& heroUrl = !st.heroImageUrl.empty() ? st.heroImageUrl : st.imageUrl;
        if (!heroUrl.empty()) {
            heroImg = imageCache->RequestHeroDebounced(heroUrl, nowMs, 0);
            if (!heroImg && !st.imageUrl.empty()) {
                heroImg = st.fromStore ? imageCache->RequestStoreCover(st.imageUrl, true)
                                       : imageCache->RequestCover(st.imageUrl, true);
            }
        }
    }

    static Canvas s_cachedDetailBg;
    static const RgbaImage* s_cachedHeroPtr = nullptr;
    static int s_cachedW = 0, s_cachedH = 0;
    const RgbaImage* curPtr = (heroImg && heroImg->valid()) ? heroImg.get() : nullptr;

    if (s_cachedW != W || s_cachedH != H || s_cachedHeroPtr != curPtr || s_cachedDetailBg.Empty()) {
        s_cachedDetailBg.Resize(W, H);
        if (curPtr) {
            s_cachedDetailBg.BlitImageCover(*curPtr, Rect{0, 0, W, H}, 0, 255);
            s_cachedDetailBg.FillGradientV(Rect{0, 0, W, sy(150)},
                                           Rgba{6, 9, 13, 220}, Rgba{6, 9, 13, 0});
            s_cachedDetailBg.FillGradientH(Rect{0, 0, W, H},
                                           Rgba{7, 10, 14, 240}, Rgba{7, 10, 14, 0});
            s_cachedDetailBg.FillGradientV(Rect{0, (H * 56) / 100, W, H - (H * 56) / 100},
                                           Rgba{7, 10, 14, 0}, Rgba{7, 10, 14, 248});
        } else {
            s_cachedDetailBg.FillGradientV(Rect{0, 0, W, H}, Rgba{14, 19, 25, 255}, Rgba{8, 11, 14, 255});
        }
        s_cachedHeroPtr = curPtr;
        s_cachedW = W;
        s_cachedH = H;
    }
    canvas.BlitRawCanvas(s_cachedDetailBg);

    const int marginX = sx(74);
    const int topY = sy(34);
    int brandX = marginX;
    if (brandLogo && brandLogo->valid()) {
        const int logoS = sy(46);
        canvas.BlitImageContain(*brandLogo, Rect{brandX, topY, logoS, logoS}, 255);
        brandX += logoS + sx(14);
    }
    const int brPx = std::max(15, sy(22));
    const int wP = font.DrawText(canvas, brandX, topY + sy(4), "PLAY 4 ", brPx, theme::kTextPrimary);
    font.DrawText(canvas, brandX + wP, topY + sy(4), "NOW", brPx, theme::kLime);
    const std::string subBrand = !st.regionLabel.empty()
                                     ? ("GeForce NOW  •  " + st.regionLabel)
                                     : "GeForce NOW Cloud Gaming";
    font.DrawTextEllipsis(canvas, brandX, topY + sy(30), sx(560), subBrand.c_str(),
                          std::max(11, sy(14)), theme::kTextSecondary);

    if (st.signedIn) {
        const std::string uname = !st.userName.empty() ? st.userName : "GeForce NOW";
        const int uPx = std::max(13, sy(18));
        font.DrawText(canvas, W - marginX, topY + sy(6), uname.c_str(), uPx, theme::kTextPrimary, TextAlign::Right);
        if (!st.userTier.empty()) {
            font.DrawText(canvas, W - marginX, topY + sy(30), st.userTier.c_str(),
                          std::max(11, sy(14)), theme::kLime, TextAlign::Right);
        }
    }

    const int infoX = marginX;
    const int maxInfoW = (W * 60) / 100;
    int curY = sy(150);

    const int titlePx = std::max(26, sy(48));
    const std::string titleStr = st.title.empty() ? "Play 4 Now" : st.title;
    font.DrawTextEllipsis(canvas, infoX, curY, maxInfoW, titleStr.c_str(), titlePx, theme::kTextPrimary);
    curY += titlePx + sy(10);

    const auto stores = EffectiveStores(st);
    const int activeStoreIdx = std::clamp(st.selectedStoreIndex, 0, static_cast<int>(stores.size()) - 1);
    const std::string activeStoreRaw = stores[static_cast<size_t>(activeStoreIdx)];
    const std::string storeLabel = DetailShortStore(activeStoreRaw);

    const std::string pubLine = !st.publisher.empty()
                                    ? ((en ? "By " : "De ") + st.publisher)
                                    : ((en ? "Available via " : "Disponible en ") + storeLabel);
    const int pubPx = std::max(14, sy(20));
    font.DrawTextEllipsis(canvas, infoX, curY, maxInfoW, pubLine.c_str(), pubPx, theme::kTextSecondary);
    curY += pubPx + sy(12);

    // =========================================================================
    // Fila 1 de insignias: TODAS las tiendas disponibles con logo vectorial (v1.26.12)
    // =========================================================================
    const int pillH = sy(34);
    const int pillPx = std::max(12, sy(15));
    const int sLogoS = std::max(15, sy(18));
    if (stores.size() > 1) {
        const char* stHdr = en ? "Available stores (L1/R1 to switch):" : "Tiendas disponibles (L1/R1 para cambiar):";
        const int shPx = std::max(11, sy(14));
        font.DrawText(canvas, infoX, curY, stHdr, shPx, theme::kTextSecondary);
        curY += shPx + sy(8);
    }

    int badgeX = infoX;
    layout.storeChipRects.clear();
    for (size_t i = 0; i < stores.size(); ++i) {
        const std::string lbl = DetailShortStore(stores[i]);
        const int stW = sx(10) + sLogoS + sx(7) + font.MeasureText(lbl.c_str(), pillPx).width + sx(14);
        if (badgeX + stW > infoX + maxInfoW && badgeX > infoX) {
            badgeX = infoX;
            curY += pillH + sy(8);
        }
        const Rect stR{badgeX, curY, stW, pillH};
        const bool isSel = (static_cast<int>(i) == activeStoreIdx);
        canvas.FillRoundedRect(stR, sy(8), DetailStoreBg(stores[i]));
        canvas.DrawRoundedRectOutline(stR, sy(8), isSel ? 2 : 1,
                                      isSel ? theme::kLime : theme::kBorderStrong);
        DrawStoreLogo(canvas, Rect{stR.x + sx(10), stR.y + (pillH - sLogoS) / 2, sLogoS, sLogoS},
                      ParseStoreLogo(stores[i]), theme::kTextPrimary);
        font.DrawText(canvas, stR.x + sx(10) + sLogoS + sx(7), stR.y + (pillH - pillPx) / 2,
                      lbl.c_str(), pillPx, isSel ? Rgba{255, 255, 255, 255} : theme::kTextPrimary);
        layout.storeChipRects.push_back(stR);
        badgeX = stR.right() + sx(10);
    }
    curY += pillH + sy(12);

    // =========================================================================
    // Fila 2 de insignias: Iconos de Mando / Teclado+Raton + Estado de propiedad
    // =========================================================================
    badgeX = infoX;
    const uint8_t effControls = (st.supportedControls != 0)
                                    ? st.supportedControls
                                    : static_cast<uint8_t>(kUiControlGamepad | kUiControlKeyboardMouse);
    {
        const bool hasPad = (effControls & kUiControlGamepad) != 0;
        const bool hasKbm = (effControls & kUiControlKeyboardMouse) != 0;
        const int icS = std::max(16, sy(20));
        if (hasPad) {
            const char* padTxt = en ? "Controller" : "Mando";
            const int cW = sx(12) + icS + sx(8) + font.MeasureText(padTxt, pillPx).width + sx(14);
            const Rect cR{badgeX, curY, cW, pillH};
            canvas.FillRoundedRect(cR, sy(8), Rgba{18, 24, 32, 238});
            canvas.DrawRoundedRectOutline(cR, sy(8), 1, theme::kBorderStrong);
            DrawNavIcon(canvas, Rect{cR.x + sx(10), cR.y + (pillH - icS) / 2, icS, icS},
                        NavIcon::Gamepad, theme::kLime);
            font.DrawText(canvas, cR.x + sx(10) + icS + sx(8), cR.y + (pillH - pillPx) / 2,
                          padTxt, pillPx, theme::kTextPrimary);
            badgeX = cR.right() + sx(10);
        }
        if (hasKbm) {
            const char* kbTxt = en ? "Keyboard & Mouse" : "Teclado y ratón";
            const int cW = sx(12) + icS + sx(8) + font.MeasureText(kbTxt, pillPx).width + sx(14);
            const Rect cR{badgeX, curY, cW, pillH};
            canvas.FillRoundedRect(cR, sy(8), Rgba{18, 24, 32, 238});
            canvas.DrawRoundedRectOutline(cR, sy(8), 1, theme::kBorderStrong);
            DrawNavIcon(canvas, Rect{cR.x + sx(10), cR.y + (pillH - icS) / 2, icS, icS},
                        NavIcon::Keyboard, theme::kTextPrimary);
            font.DrawText(canvas, cR.x + sx(10) + icS + sx(8), cR.y + (pillH - pillPx) / 2,
                          kbTxt, pillPx, theme::kTextPrimary);
            badgeX = cR.right() + sx(10);
        }
    }

    if (st.isActiveRecoverableGame) {
        const char* actTxt = en ? "ACTIVE SESSION" : "SESIÓN ACTIVA";
        const int aw = font.MeasureText(actTxt, pillPx).width + sx(24);
        const Rect aR{badgeX, curY, aw, pillH};
        canvas.FillRoundedRect(aR, sy(8), Rgba{52, 40, 14, 240});
        canvas.DrawRoundedRectOutline(aR, sy(8), 1, theme::kWarning);
        font.DrawText(canvas, aR.x + aR.w / 2, aR.y + (pillH - pillPx) / 2,
                      actTxt, pillPx, theme::kWarning, TextAlign::Center);
        badgeX = aR.right() + sx(10);
    } else if (st.linked) {
        const char* ownTxt = st.justClaimed
                                 ? (en ? "CLAIMED • IN LIBRARY" : "RECLAMADO • EN BIBLIOTECA")
                                 : (en ? "IN LIBRARY" : "EN TU BIBLIOTECA");
        const int ow = font.MeasureText(ownTxt, pillPx).width + sx(24);
        const Rect oR{badgeX, curY, ow, pillH};
        canvas.FillRoundedRect(oR, sy(8), Rgba{22, 42, 12, 235});
        canvas.DrawRoundedRectOutline(oR, sy(8), 1, theme::kLime);
        font.DrawText(canvas, oR.x + oR.w / 2, oR.y + (pillH - pillPx) / 2,
                      ownTxt, pillPx, theme::kLime, TextAlign::Center);
        badgeX = oR.right() + sx(10);
    }
    if (st.isFreeToPlay) {
        const char* f2pTxt = en ? "FREE TO PLAY" : "GRATUITO";
        const int fw = font.MeasureText(f2pTxt, pillPx).width + sx(22);
        const Rect fR{badgeX, curY, fw, pillH};
        canvas.FillRoundedRect(fR, sy(8), Rgba{20, 52, 32, 235});
        canvas.DrawRoundedRectOutline(fR, sy(8), 1, theme::kOnline);
        font.DrawText(canvas, fR.x + fR.w / 2, fR.y + (pillH - pillPx) / 2,
                      f2pTxt, pillPx, theme::kOnline, TextAlign::Center);
        badgeX = fR.right() + sx(10);
    }
    const char* reqTierTxt = RequiredTierBadgeText(st.minTier);
    const bool tierLocked = !st.isActiveRecoverableGame && GameRequiresTierUpgrade(st.minTier, st.userTier);
    if (reqTierTxt && reqTierTxt[0] != '\0') {
        const bool isUlt = (MembershipTierRank(st.minTier) >= 2);
        const int tw = font.MeasureText(reqTierTxt, pillPx).width + sx(24);
        const Rect tR{badgeX, curY, tw, pillH};
        const Rgba tBg = isUlt ? Rgba{42, 18, 66, 235} : Rgba{14, 38, 62, 235};
        const Rgba tFg = isUlt ? Rgba{206, 130, 255, 255} : Rgba{86, 196, 255, 255};
        canvas.FillRoundedRect(tR, sy(8), tBg);
        canvas.DrawRoundedRectOutline(tR, sy(8), 1, tFg);
        font.DrawText(canvas, tR.x + tR.w / 2, tR.y + (pillH - pillPx) / 2,
                      reqTierTxt, pillPx, tFg, TextAlign::Center);
    }
    curY += pillH + sy(14);

    if (!st.genresText.empty()) {
        const std::string niceGenres = FormatDetailGenres(st.genresText, st.language);
        const int genPx = std::max(13, sy(16));
        font.DrawTextEllipsis(canvas, infoX, curY, maxInfoW, niceGenres.c_str(), genPx, theme::kTextSecondary);
        curY += genPx + sy(12);
    }

    // Descripcion oficial de GeForce NOW en el idioma de la interfaz (zona roja)
    std::string desc = st.description;
    Rgba descColor = theme::kTextPrimary;
    if (desc.empty()) {
        if (st.metadataLoading) {
            desc = en ? "Loading official GeForce NOW description..."
                      : "Cargando descripción oficial de GeForce NOW...";
            descColor = theme::kTextSecondary;
        } else if (st.linked) {
            desc = en ? ("Available in your GeForce NOW library via " + storeLabel +
                         ". Launch directly in the cloud on your PlayStation 4 with DualShock 4 or USB controls.")
                      : ("Disponible en tu biblioteca de GeForce NOW mediante " + storeLabel +
                         ". Inícialo directamente en la nube desde tu PlayStation 4 con DualShock 4 o teclado y ratón.");
        } else if (st.isFreeToPlay) {
            desc = en ? ("Free-to-play title supported on GeForce NOW via " + storeLabel +
                         ". Claim it directly here to add it to Your Library and start playing.")
                      : ("Juego gratuito compatible con GeForce NOW mediante " + storeLabel +
                         ". Reclámalo gratis aquí para añadirlo a Tu Biblioteca y empezar a jugar.");
        } else {
            desc = en ? ("Supported on GeForce NOW via " + storeLabel +
                         ". Acquire it on one of the available stores above and sync your account to play.")
                      : ("Compatible con GeForce NOW mediante " + storeLabel +
                         ". Adquiérelo en alguna de las tiendas disponibles arriba y sincroniza tu cuenta para jugarlo.");
        }
    }
    const int descPx = std::max(14, sy(19));
    const int descUsed = font.DrawTextWrapped(canvas, Rect{infoX, curY, maxInfoW, sy(128)},
                                              desc.c_str(), descPx, descColor, 4, sy(6));
    curY += std::max(sy(54), descUsed) + sy(26);

    // Aviso de plan requerido o juego de pago no poseido (bloqueo de cola)
    const bool showNotOwnedBanner = (!tierLocked && !st.linked && !st.isActiveRecoverableGame && !st.isFreeToPlay);
    if (tierLocked) {
        const bool isUlt = (MembershipTierRank(st.minTier) >= 2);
        const Rgba tBg = isUlt ? Rgba{42, 18, 66, 235} : Rgba{14, 38, 62, 235};
        const Rgba tFg = isUlt ? Rgba{206, 130, 255, 255} : Rgba{86, 196, 255, 255};
        const Rect warnBox{infoX, curY, maxInfoW, sy(46)};
        canvas.FillRoundedRect(warnBox, sy(10), tBg);
        canvas.DrawRoundedRectOutline(warnBox, sy(10), 1, tFg);
        const std::string tierMsg = en
            ? (std::string("This game requires an active GeForce NOW ") + reqTierTxt + " membership to play.")
            : (std::string("Este juego requiere una suscripción activa GeForce NOW ") + reqTierTxt + " para jugar.");
        font.DrawTextEllipsis(canvas, warnBox.x + sx(16), warnBox.y + (warnBox.h - std::max(12, sy(15))) / 2,
                              warnBox.w - sx(32), tierMsg.c_str(), std::max(12, sy(15)), tFg);
        curY += warnBox.h + sy(14);
    } else if (showNotOwnedBanner) {
        const Rect warnBox{infoX, curY, maxInfoW, sy(46)};
        canvas.FillRoundedRect(warnBox, sy(10), Rgba{52, 34, 14, 232});
        canvas.DrawRoundedRectOutline(warnBox, sy(10), 1, theme::kWarning);
        const char* warnMsg = en
            ? "You don't own this game. Visit one of the available stores (QR) to purchase it before playing."
            : "No posees este juego en tu biblioteca. Dirígete a una tienda disponible (QR) para adquirirlo.";
        font.DrawTextEllipsis(canvas, warnBox.x + sx(16), warnBox.y + (warnBox.h - std::max(12, sy(15))) / 2,
                              warnBox.w - sx(32), warnMsg, std::max(12, sy(15)), theme::kWarning);
        curY += warnBox.h + sy(14);
    }

    const int footerH = sy(64);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    // Geometria de la tira inferior de capturas (zona morada) para evitar solape con los botones y el pie
    const bool hasShots = !st.screenshotUrls.empty();
    const int shotGap = sx(18);
    const int contentW = W - marginX * 2;
    const int shotW = std::max(120, (contentW - shotGap * (kDetailVisibleScreenshots - 1)) / kDetailVisibleScreenshots);
    const int shotH = sy(224);
    const int stripY = layout.footerRect.y - sy(54) - shotH;
    const int stripHdrY = stripY - sy(30);

    // =========================================================================
    // Botones de accion
    // =========================================================================
    const int btnH = sy(58);
    const int maxBtnY = hasShots ? (stripHdrY - btnH - sy(20)) : (H - sy(150));
    const int btnY = std::min(curY + sy(12), maxBtnY);
    const int btnRad = btnH / 2;
    const int btnPx = std::max(15, sy(21));

    const bool canResume = st.isActiveRecoverableGame;
    const bool canPlay = !tierLocked && st.linked && st.signedIn && st.hasLaunchId;
    const bool needLogin = !tierLocked && st.linked && !st.signedIn;
    const bool canClaim = !tierLocked && CanClaimFree(st);

    const std::string tierLockLbl = tierLocked
        ? ((en ? "Requires " : "Requiere ") + std::string(reqTierTxt))
        : std::string();
    const char* primaryLabel = canResume ? (en ? "Resume" : "Reanudar")
                                         : (tierLocked ? tierLockLbl.c_str()
                                                       : (canPlay ? (en ? "Play" : "Jugar")
                                                                  : (needLogin ? (en ? "Sign In" : "Iniciar sesión")
                                                                               : (canClaim ? (en ? "Claim Free" : "Reclamar gratis")
                                                                                           : (en ? "Buy in Store (QR)" : "Ir a la tienda (QR)")))));
    const int pW = std::max(sx(246), font.MeasureText(primaryLabel, btnPx).width + sx(104));
    layout.primaryBtnRect = Rect{infoX, btnY, pW, btnH};

    const bool btnRowActive = (st.focusRow == 0) && !st.qrModalOpen && !st.screenshotModalOpen;
    const bool pFocused = btnRowActive && (st.selectedAction == 0);
    const bool isUltLock = tierLocked && (MembershipTierRank(st.minTier) >= 2);
    const Rgba pFill = canResume ? theme::kWarning
                                 : (tierLocked ? (isUltLock ? Rgba{206, 130, 255, 255} : Rgba{86, 196, 255, 255})
                                               : (canClaim ? theme::kOnline : theme::kLime));
    if (pFocused) {
        canvas.DrawRoundedGlow(layout.primaryBtnRect, btnRad, std::max(5, sx(10)), pFill.withAlpha(110));
        canvas.FillRoundedRect(layout.primaryBtnRect, btnRad, pFill);
        canvas.DrawRoundedRectOutline(layout.primaryBtnRect, btnRad, 2, Rgba{255, 255, 255, 220});
    } else {
        canvas.FillRoundedRect(layout.primaryBtnRect, btnRad, Rgba{28, 36, 44, 232});
        canvas.DrawRoundedRectOutline(layout.primaryBtnRect, btnRad, 2, pFill);
    }
    const int icS = std::max(18, sy(23));
    const Rgba pFg = pFocused ? theme::kTextOnLime : pFill;
    DrawNavIcon(canvas, Rect{layout.primaryBtnRect.x + sx(28), btnY + (btnH - icS) / 2, icS, icS},
                (canResume || canPlay) ? NavIcon::Play : (canClaim ? NavIcon::Check : NavIcon::Store), pFg);
    font.DrawText(canvas, layout.primaryBtnRect.x + sx(64), btnY + (btnH - btnPx) / 2,
                  primaryLabel, btnPx, pFg);

    int nextBtnX = layout.primaryBtnRect.right() + sx(18);

    if (canClaim) {
        const char* secLbl = en ? "Store (QR)" : "Tienda (QR)";
        const int sW = std::max(sx(196), font.MeasureText(secLbl, btnPx).width + sx(64));
        layout.secondaryBtnRect = Rect{nextBtnX, btnY, sW, btnH};
        const bool sFocused = btnRowActive && (st.selectedAction == 1);
        if (sFocused) {
            canvas.DrawRoundedGlow(layout.secondaryBtnRect, btnRad, std::max(4, sx(8)), theme::kLimeGlow);
            canvas.FillRoundedRect(layout.secondaryBtnRect, btnRad, theme::kLime);
            canvas.DrawRoundedRectOutline(layout.secondaryBtnRect, btnRad, 2, Rgba{255, 255, 255, 220});
        } else {
            canvas.FillRoundedRect(layout.secondaryBtnRect, btnRad, Rgba{24, 30, 38, 226});
            canvas.DrawRoundedRectOutline(layout.secondaryBtnRect, btnRad, 1, theme::kBorderStrong);
        }
        font.DrawText(canvas, layout.secondaryBtnRect.x + sW / 2, btnY + (btnH - btnPx) / 2,
                      secLbl, btnPx, sFocused ? theme::kTextOnLime : theme::kTextPrimary, TextAlign::Center);
        nextBtnX = layout.secondaryBtnRect.right() + sx(18);
    }

    const int favIdx = canClaim ? 2 : 1;
    const char* favLbl = st.favorite ? (en ? "In Favorites" : "En favoritos")
                                     : (en ? "Add to Favorites" : "Favorito");
    const int fW = std::max(sx(196), font.MeasureText(favLbl, std::max(14, sy(19))).width + sx(74));
    layout.favBtnRect = Rect{nextBtnX, btnY, fW, btnH};
    const bool fFocused = btnRowActive && (st.selectedAction == favIdx);
    if (fFocused) {
        canvas.DrawRoundedGlow(layout.favBtnRect, btnRad, std::max(4, sx(8)), theme::kLimeGlow);
        canvas.FillRoundedRect(layout.favBtnRect, btnRad, theme::kLimeSoftFill);
        canvas.DrawRoundedRectOutline(layout.favBtnRect, btnRad, 2, theme::kLime);
    } else {
        canvas.FillRoundedRect(layout.favBtnRect, btnRad, Rgba{20, 26, 34, 215});
        canvas.DrawRoundedRectOutline(layout.favBtnRect, btnRad, 1, st.favorite ? theme::kLime : theme::kBorderStrong);
    }
    const int heartS = std::max(16, sy(22));
    DrawNavIcon(canvas, Rect{layout.favBtnRect.x + sx(22), btnY + (btnH - heartS) / 2, heartS, heartS},
                NavIcon::Heart, (st.favorite || fFocused) ? theme::kLime : theme::kTextSecondary);
    const int favPx = std::max(14, sy(19));
    font.DrawText(canvas, layout.favBtnRect.x + sx(52), btnY + (btnH - favPx) / 2,
                  favLbl, favPx, (st.favorite || fFocused) ? theme::kTextPrimary : theme::kTextSecondary);

    // =========================================================================
    // Tira inferior de capturas de GeForce NOW (zona amarilla)
    // =========================================================================
    layout.screenshotRects.clear();
    layout.screenshotIndices.clear();
    if (hasShots) {
        const int totalShots = static_cast<int>(st.screenshotUrls.size());
        const int visibleShots = std::min(kDetailVisibleScreenshots, totalShots);
        const int startShot = std::clamp(st.screenshotScroll, 0, std::max(0, totalShots - visibleShots));
        const int hdrPx = std::max(12, sy(16));
        const char* hdrTitle = en ? "Game Screenshots" : "Capturas del juego";
        const int hw = font.DrawText(canvas, marginX, stripHdrY, hdrTitle, hdrPx, theme::kTextPrimary);

        char cntBuf[48];
        if (st.focusRow == 1) {
            std::snprintf(cntBuf, sizeof(cntBuf), "%d / %d", st.selectedScreenshot + 1, totalShots);
        } else {
            std::snprintf(cntBuf, sizeof(cntBuf), "(%d)", totalShots);
        }
        font.DrawText(canvas, marginX + hw + sx(12), stripHdrY + sy(1), cntBuf,
                      std::max(11, sy(14)), (st.focusRow == 1) ? theme::kLime : theme::kTextSecondary);

        const char* shotHint = (st.focusRow == 1)
            ? (en ? "[X] Enlarge  •  [↑] Back to actions" : "[X] Ampliar  •  [↑] Volver a acciones")
            : (en ? "[↓] View screenshots" : "[↓] Ver capturas");
        font.DrawText(canvas, W - marginX, stripHdrY + sy(1), shotHint,
                      std::max(11, sy(14)), (st.focusRow == 1) ? theme::kLime : theme::kTextSecondary, TextAlign::Right);

        const int shotRad = std::max(8, sy(12));
        for (int s = 0; s < visibleShots; ++s) {
            const int shotIdx = startShot + s;
            const Rect sr{marginX + s * (shotW + shotGap), stripY, shotW, shotH};
            layout.screenshotRects.push_back(sr);
            layout.screenshotIndices.push_back(shotIdx);

            const bool isShotFocused = (st.focusRow == 1 && !st.qrModalOpen && !st.screenshotModalOpen && shotIdx == st.selectedScreenshot);
            if (isShotFocused) {
                canvas.DrawRoundedGlow(sr, shotRad, std::max(4, sx(8)), theme::kLimeGlow);
            }
            canvas.FillRoundedRect(sr, shotRad, theme::kSurfaceElevated);

            std::shared_ptr<const RgbaImage> shotImg;
            if (imageCache) {
                const std::string thumbUrl = DetailShotSizedUrl(st.screenshotUrls[static_cast<size_t>(shotIdx)], 480);
                shotImg = imageCache->RequestScreenshot(thumbUrl, true);
            }
            if (shotImg && shotImg->valid()) {
                canvas.BlitImageCover(*shotImg, sr, shotRad, 255);
            } else {
                canvas.FillRoundedGradientV(sr, shotRad, Rgba{22, 28, 36, 235}, Rgba{14, 18, 24, 245});
                font.DrawText(canvas, sr.x + sr.w / 2, sr.y + sr.h / 2 - sy(8),
                              en ? "Loading..." : "Cargando...",
                              std::max(11, sy(15)), theme::kTextMuted, TextAlign::Center);
            }
            canvas.DrawRoundedRectOutline(sr, shotRad, isShotFocused ? std::max(2, sx(3)) : 1,
                                          isShotFocused ? theme::kLime : theme::kBorderSubtle);
        }

        // Pre-solicitar la siguiente captura fuera de pantalla para desplazamiento fluido
        if (imageCache && startShot + visibleShots < totalShots) {
            const std::string nextUrl = DetailShotSizedUrl(st.screenshotUrls[static_cast<size_t>(startShot + visibleShots)], 480);
            (void)imageCache->RequestScreenshot(nextUrl, false);
        }
    }

    const int fCy = layout.footerRect.y + footerH / 2;
    const int gSize = std::max(18, sy(22));
    const int fPx = std::max(13, sy(18));

    std::vector<FooterHint> hints;
    if (st.focusRow == 1 && hasShots) {
        hints.push_back({PadGlyph::Cross, en ? "Enlarge" : "Ampliar"});
    } else {
        hints.push_back({PadGlyph::Cross, canResume ? (en ? "Resume" : "Reanudar")
                                                    : (canPlay ? (en ? "Play" : "Jugar")
                                                               : (canClaim ? (en ? "Claim / Select" : "Reclamar / Seleccionar")
                                                                           : (en ? "View Stores (QR)" : "Ver tiendas (QR)")))});
    }
    if (stores.size() > 1) {
        hints.push_back({PadGlyph::L1, en ? "Switch Store" : "Cambiar tienda"});
    }
    hints.push_back({PadGlyph::Triangle, st.favorite ? (en ? "Remove Favorite" : "Quitar favorito")
                                                     : (en ? "Add to Favorites" : "Añadir a favoritos")});
    hints.push_back({PadGlyph::Circle, en ? "Back" : "Atrás"});

    int totalHintW = 0;
    for (size_t i = 0; i < hints.size(); ++i) {
        totalHintW += gSize + sx(10) + font.MeasureText(hints[i].label, fPx).width + (i + 1 < hints.size() ? sx(28) : 0);
    }
    int hx = W - marginX - totalHintW;
    for (size_t i = 0; i < hints.size(); ++i) {
        const int gw = DrawPadGlyph(canvas, font, hx, fCy, gSize, hints[i].glyph);
        hx += gw + sx(10);
        hx += font.DrawText(canvas, hx, fCy - fPx / 2, hints[i].label, fPx, theme::kTextPrimary) + sx(28);
    }

    // =========================================================================
    // Modal QR multi-tienda (SIN boton de iniciar cola si no se posee)
    // =========================================================================
    if (st.qrModalOpen) {
        canvas.FillRect(Rect{0, 0, W, H}, theme::kOverlayScrim);
        const int mw = sx(960);
        const int mh = sy(520);
        const Rect modal{(W - mw) / 2, (H - mh) / 2, mw, mh};
        layout.qrModalRect = modal;
        const int rad = std::max(12, sy(18));

        canvas.FillRoundedRect(Rect{modal.x + 6, modal.y + 8, mw, mh}, rad, Rgba{0, 0, 0, 165});
        canvas.FillRoundedRect(modal, rad, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(modal, rad, 2, theme::kLime);
        canvas.FillRoundedRect(Rect{modal.x + sx(28), modal.y + sy(4), mw - sx(56), std::max(3, sy(4))}, 2, theme::kLime);

        const int padX = sx(34);
        const int padY = sy(30);
        const int qrBoxSize = sy(270);
        const Rect qrCard{modal.right() - padX - qrBoxSize, modal.y + padY + sy(22), qrBoxSize, qrBoxSize};

        const std::string buyUrl = BuildStorePurchaseUrl(st.title, activeStoreRaw, st.storeUrl);
        const int leftX = modal.x + padX;
        const int leftW = qrCard.x - leftX - sx(30);
        font.DrawText(canvas, leftX, modal.y + padY,
                      en ? "PURCHASE / AVAILABLE STORES" : "TIENDAS DISPONIBLES • CÓDIGO QR",
                      std::max(12, sy(15)), theme::kLime);
        font.DrawTextEllipsis(canvas, leftX, modal.y + padY + sy(28), leftW,
                              st.title.c_str(), std::max(22, sy(32)), theme::kTextPrimary);

        // Selector de tiendas dentro del modal QR
        int sxCur = leftX;
        int syCur = modal.y + padY + sy(76);
        const int stPillH = sy(34);
        const int stPillPx = std::max(12, sy(15));
        for (size_t i = 0; i < stores.size(); ++i) {
            const std::string sl = DetailShortStore(stores[i]);
            const int sw = sx(10) + sLogoS + sx(6) + font.MeasureText(sl.c_str(), stPillPx).width + sx(12);
            if (sxCur + sw > leftX + leftW && sxCur > leftX) {
                sxCur = leftX;
                syCur += stPillH + sy(8);
            }
            const Rect sp{sxCur, syCur, sw, stPillH};
            const bool isSel = (static_cast<int>(i) == activeStoreIdx);
            canvas.FillRoundedRect(sp, stPillH / 2, DetailStoreBg(stores[i]));
            canvas.DrawRoundedRectOutline(sp, stPillH / 2, isSel ? 2 : 1,
                                          isSel ? theme::kLime : theme::kBorderStrong);
            DrawStoreLogo(canvas, Rect{sp.x + sx(10), sp.y + (stPillH - sLogoS) / 2, sLogoS, sLogoS},
                          ParseStoreLogo(stores[i]), theme::kTextPrimary);
            font.DrawText(canvas, sp.x + sx(10) + sLogoS + sx(6), sp.y + (stPillH - stPillPx) / 2,
                          sl.c_str(), stPillPx, isSel ? Rgba{255, 255, 255, 255} : theme::kTextPrimary);
            sxCur = sp.right() + sx(8);
        }

        const int descTop = syCur + stPillH + sy(16);
        std::string qrDesc;
        if (st.isFreeToPlay) {
            qrDesc = en
                ? ("Scan the QR code to open " + storeLabel + " if you need to add the free license to your store account.")
                : ("Escanea el código QR para abrir " + storeLabel + " si necesitas añadir la licencia gratuita a tu cuenta de tienda.");
        } else {
            qrDesc = en
                ? ("You don't own this title in your GeForce NOW library. Scan the QR code to buy it on " + storeLabel +
                   (stores.size() > 1 ? " (use Left/Right to switch store)." : "."))
                : ("No posees este juego en tu biblioteca. Escanea el código QR para adquirirlo en " + storeLabel +
                   (stores.size() > 1 ? " (usa Izquierda/Derecha para cambiar de tienda)." : "."));
        }
        font.DrawTextWrapped(canvas, Rect{leftX, descTop, leftW, sy(110)},
                             qrDesc.c_str(), std::max(13, sy(17)), theme::kTextSecondary, 4, sy(5));

        const Rect urlBox{leftX, modal.bottom() - sy(132), leftW, sy(46)};
        canvas.FillRoundedRect(urlBox, sy(10), theme::kSurface);
        canvas.DrawRoundedRectOutline(urlBox, sy(10), 1, theme::kBorderSubtle);
        font.DrawTextEllipsis(canvas, urlBox.x + sx(14), urlBox.y + (urlBox.h - std::max(11, sy(14))) / 2,
                              urlBox.w - sx(28), buyUrl.c_str(), std::max(11, sy(14)), theme::kTextMuted);

        canvas.FillRoundedRect(qrCard, sy(12), Rgba{248, 250, 252, 255});
        QrMatrix qr{};
        const bool qrOk = qrEncoder ? qrEncoder(buyUrl, qr) : false;
        if (qrOk && qr.valid()) {
            const int quiet = std::max(10, qrBoxSize / 14);
            const int avail = qrBoxSize - quiet * 2;
            const int modPx = std::max(1, avail / qr.size);
            const int qrDrawSize = modPx * qr.size;
            const int qx0 = qrCard.x + (qrCard.w - qrDrawSize) / 2;
            const int qy0 = qrCard.y + (qrCard.h - qrDrawSize) / 2;
            for (int my = 0; my < qr.size; ++my) {
                for (int mx = 0; mx < qr.size; ++mx) {
                    if (qr.at(mx, my)) {
                        canvas.FillRect(Rect{qx0 + mx * modPx, qy0 + my * modPx, modPx, modPx}, Rgba{10, 12, 16, 255});
                    }
                }
            }
        } else {
            font.DrawText(canvas, qrCard.x + qrCard.w / 2, qrCard.y + qrCard.h / 2 - sy(10),
                          en ? "QR unavailable" : "QR no disponible",
                          std::max(13, sy(17)), Rgba{40, 48, 58, 255}, TextAlign::Center);
        }
        font.DrawText(canvas, qrCard.x + qrCard.w / 2, qrCard.bottom() + sy(10),
                      en ? "Scan with phone camera" : "Escanea con tu móvil",
                      std::max(12, sy(15)), theme::kTextSecondary, TextAlign::Center);

        const int footY = modal.bottom() - sy(54);
        const int bH = sy(40);
        int bx = leftX;
        if (stores.size() > 1) {
            layout.qrPrevStoreRect = Rect{bx, footY - bH / 2, sx(160), bH};
            canvas.FillRoundedRect(layout.qrPrevStoreRect, bH / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(layout.qrPrevStoreRect, bH / 2, 1, theme::kLime);
            font.DrawText(canvas, layout.qrPrevStoreRect.x + layout.qrPrevStoreRect.w / 2,
                          layout.qrPrevStoreRect.y + (bH - std::max(12, sy(15))) / 2,
                          en ? "< Prev Store" : "< Ant. tienda",
                          std::max(12, sy(15)), theme::kLime, TextAlign::Center);
            bx = layout.qrPrevStoreRect.right() + sx(12);

            layout.qrNextStoreRect = Rect{bx, footY - bH / 2, sx(160), bH};
            canvas.FillRoundedRect(layout.qrNextStoreRect, bH / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(layout.qrNextStoreRect, bH / 2, 1, theme::kLime);
            font.DrawText(canvas, layout.qrNextStoreRect.x + layout.qrNextStoreRect.w / 2,
                          layout.qrNextStoreRect.y + (bH - std::max(12, sy(15))) / 2,
                          en ? "Next Store >" : "Sig. tienda >",
                          std::max(12, sy(15)), theme::kLime, TextAlign::Center);
            bx = layout.qrNextStoreRect.right() + sx(16);
        }
        layout.qrCloseBtnRect = Rect{bx, footY - bH / 2, sx(176), bH};
        canvas.FillRoundedRect(layout.qrCloseBtnRect, bH / 2, theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.qrCloseBtnRect, bH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.qrCloseBtnRect.x + layout.qrCloseBtnRect.w / 2,
                      layout.qrCloseBtnRect.y + (bH - std::max(13, sy(17))) / 2,
                      en ? "[O] Close" : "[O] Cerrar",
                      std::max(13, sy(17)), theme::kTextPrimary, TextAlign::Center);
    }

    // =========================================================================
    // Visor ampliado de captura (Lightbox)
    // =========================================================================
    if (st.screenshotModalOpen && hasShots) {
        const int totalShots = static_cast<int>(st.screenshotUrls.size());
        const int shotIdx = std::clamp(st.selectedScreenshot, 0, totalShots - 1);
        const std::string& rawUrl = st.screenshotUrls[static_cast<size_t>(shotIdx)];

        canvas.FillRect(Rect{0, 0, W, H}, Rgba{5, 7, 10, 232});
        const int mw = sx(1440);
        const int mh = sy(810);
        const Rect modal{(W - mw) / 2, (H - mh) / 2 - sy(18), mw, mh};
        layout.screenshotModalRect = modal;
        const int mRad = std::max(12, sy(16));

        canvas.FillRoundedRect(modal, mRad, theme::kSurfaceElevated);

        std::shared_ptr<const RgbaImage> hiImg;
        if (imageCache) {
            hiImg = imageCache->RequestHeroDebounced(DetailShotSizedUrl(rawUrl, 1280), nowMs, 0);
            if (!hiImg) {
                hiImg = imageCache->RequestScreenshot(DetailShotSizedUrl(rawUrl, 480), true);
            }
        }
        if (hiImg && hiImg->valid()) {
            canvas.BlitImageCover(*hiImg, modal, mRad, 255);
        } else {
            font.DrawText(canvas, modal.x + modal.w / 2, modal.y + modal.h / 2 - sy(12),
                          en ? "Loading screenshot..." : "Cargando captura...",
                          std::max(16, sy(22)), theme::kTextSecondary, TextAlign::Center);
        }
        canvas.DrawRoundedRectOutline(modal, mRad, 2, theme::kLime);

        // Barra inferior del visor con flechas y contador
        const int barY = modal.bottom() + sy(18);
        const int btnB = sy(42);
        const int pPx = std::max(13, sy(16));
        if (totalShots > 1) {
            layout.screenshotPrevRect = Rect{modal.x, barY, sx(160), btnB};
            canvas.FillRoundedRect(layout.screenshotPrevRect, btnB / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(layout.screenshotPrevRect, btnB / 2, 1, theme::kLime);
            font.DrawText(canvas, layout.screenshotPrevRect.x + layout.screenshotPrevRect.w / 2,
                          layout.screenshotPrevRect.y + (btnB - pPx) / 2,
                          en ? "< Previous" : "< Anterior", pPx, theme::kLime, TextAlign::Center);

            layout.screenshotNextRect = Rect{modal.x + sx(174), barY, sx(160), btnB};
            canvas.FillRoundedRect(layout.screenshotNextRect, btnB / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(layout.screenshotNextRect, btnB / 2, 1, theme::kLime);
            font.DrawText(canvas, layout.screenshotNextRect.x + layout.screenshotNextRect.w / 2,
                          layout.screenshotNextRect.y + (btnB - pPx) / 2,
                          en ? "Next >" : "Siguiente >", pPx, theme::kLime, TextAlign::Center);
        }

        char capBuf[96];
        std::snprintf(capBuf, sizeof(capBuf),
                      en ? "Screenshot %d / %d  •  [←/→] Switch" : "Captura %d / %d  •  [←/→] Cambiar",
                      shotIdx + 1, totalShots);
        font.DrawText(canvas, W / 2, barY + (btnB - pPx) / 2, capBuf, pPx, theme::kTextPrimary, TextAlign::Center);

        layout.screenshotCloseRect = Rect{modal.right() - sx(170), barY, sx(170), btnB};
        canvas.FillRoundedRect(layout.screenshotCloseRect, btnB / 2, theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.screenshotCloseRect, btnB / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.screenshotCloseRect.x + layout.screenshotCloseRect.w / 2,
                      layout.screenshotCloseRect.y + (btnB - pPx) / 2,
                      en ? "[O] Close" : "[O] Cerrar", pPx, theme::kTextPrimary, TextAlign::Center);
    }

    return layout;
}

GameDetailCommand GameDetailHandleClick(GameDetailState& st,
                                        const GameDetailLayout& layout,
                                        int x, int y) {
    GameDetailCommand cmd{};
    if (st.screenshotModalOpen) {
        if (!layout.screenshotPrevRect.empty() && layout.screenshotPrevRect.contains(x, y)) {
            return GameDetailMoveHorizontal(st, -1);
        }
        if (!layout.screenshotNextRect.empty() && layout.screenshotNextRect.contains(x, y)) {
            return GameDetailMoveHorizontal(st, 1);
        }
        if (layout.screenshotCloseRect.contains(x, y) || !layout.screenshotModalRect.contains(x, y)) {
            st.screenshotModalOpen = false;
        }
        return cmd;
    }

    if (st.qrModalOpen) {
        if (!layout.qrPrevStoreRect.empty() && layout.qrPrevStoreRect.contains(x, y)) {
            GameDetailCycleStore(st, -1);
            return cmd;
        }
        if (!layout.qrNextStoreRect.empty() && layout.qrNextStoreRect.contains(x, y)) {
            GameDetailCycleStore(st, 1);
            return cmd;
        }
        if (layout.qrCloseBtnRect.contains(x, y) || !layout.qrModalRect.contains(x, y)) {
            st.qrModalOpen = false;
        }
        return cmd;
    }

    for (size_t i = 0; i < layout.storeChipRects.size(); ++i) {
        if (layout.storeChipRects[i].contains(x, y)) {
            st.selectedStoreIndex = static_cast<int>(i);
            return cmd;
        }
    }

    if (layout.primaryBtnRect.contains(x, y)) {
        st.focusRow = 0;
        st.selectedAction = 0;
        return GameDetailActivate(st);
    }
    if (!layout.secondaryBtnRect.empty() && layout.secondaryBtnRect.contains(x, y)) {
        st.focusRow = 0;
        st.selectedAction = 1;
        return GameDetailActivate(st);
    }
    if (layout.favBtnRect.contains(x, y)) {
        st.focusRow = 0;
        cmd.kind = GameDetailCommandKind::ToggleFavorite;
        cmd.catalogIndex = st.catalogIndex;
        cmd.fromStore = st.fromStore;
        return cmd;
    }
    for (size_t i = 0; i < layout.screenshotRects.size() && i < layout.screenshotIndices.size(); ++i) {
        if (layout.screenshotRects[i].contains(x, y)) {
            st.focusRow = 1;
            st.selectedScreenshot = layout.screenshotIndices[i];
            st.screenshotModalOpen = true;
            ClampGameDetailState(st);
            return cmd;
        }
    }
    return cmd;
}

}  // namespace p4n::ui
