/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_store_view.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace p4n::ui {

namespace {

std::string ToUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

std::string ShortStoreLabel(const std::string& raw) {
    if (raw.empty()) return "GFN";
    const std::string up = ToUpperAscii(raw);
    if (up.find("STEAM") != std::string::npos) return "STEAM";
    if (up.find("EPIC") != std::string::npos) return "EPIC GAMES";
    if (up.find("UBI") != std::string::npos || up.find("UPLAY") != std::string::npos) return "UBISOFT";
    if (up.find("XBOX") != std::string::npos || up.find("MICROSOFT") != std::string::npos) return "XBOX";
    if (up.find("EA") == 0 || up.find("ORIGIN") != std::string::npos) return "EA APP";
    if (up.find("GOG") != std::string::npos) return "GOG";
    if (up.find("BATTLE") != std::string::npos) return "BATTLE.NET";
    return up.size() > 12 ? up.substr(0, 12) : up;
}

Rgba StoreBadgeBg(const std::string& store) {
    const std::string up = ShortStoreLabel(store);
    if (up == "STEAM") return Rgba{42, 71, 94, 255};
    if (up == "EPIC GAMES") return Rgba{54, 58, 66, 255};
    if (up == "UBISOFT") return Rgba{44, 68, 124, 255};
    if (up == "XBOX") return Rgba{28, 118, 48, 255};
    return Rgba{36, 44, 54, 255};
}

std::string MakeInitials(const std::string& title) {
    std::string out;
    bool nextWord = true;
    for (unsigned char c : title) {
        if (std::isalnum(c)) {
            if (nextWord) {
                out.push_back(static_cast<char>(std::toupper(c)));
                nextWord = false;
                if (out.size() >= 2) break;
            }
        } else {
            nextWord = true;
        }
    }
    return out.empty() ? std::string("P4") : out;
}

std::string UrlEncodeQuery(const std::string& raw) {
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(raw.size() * 2);
    for (unsigned char c : raw) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

bool ContainsAny(const std::string& haystackUpper, const char* const* needles, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (haystackUpper.find(needles[i]) != std::string::npos) return true;
    }
    return false;
}

inline uint32_t GenreBit(StoreGenre g) {
    return 1u << static_cast<unsigned>(g);
}

}  // namespace

const char* StoreCategoryLabel(StoreCategory cat, int language) {
    static const char* const kEs[6] = {
        "Todos", "GFN Jueves", "Más vendidos", "Más populares",
        "Nuevos lanzamientos", "Juegos gratuitos"
    };
    static const char* const kEn[6] = {
        "All", "GFN Thursday", "Top Sellers", "Most Popular",
        "New Releases", "Free-to-Play"
    };
    const int idx = std::clamp(static_cast<int>(cat), 0, static_cast<int>(StoreCategory::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

const char* StoreGenreLabel(StoreGenre genre, int language) {
    static const char* const kEs[8] = {
        "Todos", "Acción", "RPG", "Shooter", "Aventura", "Estrategia", "Deportes / Carreras", "Indie"
    };
    static const char* const kEn[8] = {
        "All", "Action", "RPG", "Shooter", "Adventure", "Strategy", "Sports / Racing", "Indie"
    };
    const int idx = std::clamp(static_cast<int>(genre), 0, static_cast<int>(StoreGenre::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

std::string BuildStorePurchaseUrl(const std::string& title, const std::string& store, const std::string& explicitUrl) {
    if (!explicitUrl.empty() && explicitUrl.rfind("http", 0) == 0) return explicitUrl;
    const std::string st = ShortStoreLabel(store);
    const std::string q = UrlEncodeQuery(title);
    if (st == "EPIC GAMES") return "https://store.epicgames.com/browse?q=" + q;
    if (st == "UBISOFT") return "https://store.ubisoft.com/search?q=" + q;
    if (st == "XBOX") return "https://www.xbox.com/games/browse?q=" + q;
    if (st == "GOG") return "https://www.gog.com/en/games?query=" + q;
    if (st == "EA APP") return "https://www.ea.com/games/library/pc-download?q=" + q;
    if (st == "BATTLE.NET") return "https://shop.battle.net/search?q=" + q;
    return "https://store.steampowered.com/search/?term=" + q;
}

void ClassifyStoreGame(StoreGameItem& item, int indexInCatalog, int totalCatalogCount) {
    const std::string tUp = ToUpperAscii(item.title);
    const std::string dUp = ToUpperAscii(item.description);
    const std::string gUp = ToUpperAscii(item.genresText);
    const std::string pUp = ToUpperAscii(item.publisher);
    const std::string all = tUp + " " + gUp + " " + dUp;

    static const char* const kF2pKeys[] = {
        "FORTNITE", "APEX LEGENDS", "GENSHIN IMPACT", "WARFRAME", "ROCKET LEAGUE",
        "DESTINY 2", "COUNTER-STRIKE", "DOTA 2", "OVERWATCH", "PATH OF EXILE",
        "TRACKMANIA", "WAR THUNDER", "WORLD OF TANKS", "WORLD OF WARSHIPS",
        "HALO INFINITE", "FALL GUYS", "THE FINALS", "MARVEL RIVALS", "WUTHERING WAVES",
        "HONKAI", "ZENLESS ZONE ZERO", "PUBG: BATTLEGROUNDS", "LOST ARK", "BRAWLHALLA",
        "SMITE", "PALADINS", "VALORANT", "LEAGUE OF LEGENDS", "TEAM FORTRESS",
        "NARAKA: BLADEPOINT", "ONCE HUMAN", "THE FIRST DESCENDANT", "THRONE AND LIBERTY",
        "FREE-TO-PLAY", "FREE TO PLAY", "JUEGO GRATUITO"
    };
    item.isFreeToPlay = ContainsAny(all, kF2pKeys, sizeof(kF2pKeys) / sizeof(kF2pKeys[0]));

    static const char* const kTopPubs[] = {
        "CD PROJEKT", "ROCKSTAR", "UBISOFT", "ELECTRONIC ARTS", "CAPCOM",
        "BETHESDA", "ACTIVISION", "BLIZZARD", "SEGA", "SQUARE ENIX",
        "BANDAI NAMCO", "WARNER BROS", "2K", "VALVE", "XBOX GAME STUDIOS", "LARIAN"
    };
    item.isTopSeller = (indexInCatalog < std::max(40, totalCatalogCount / 6)) ||
                       ContainsAny(pUp, kTopPubs, sizeof(kTopPubs) / sizeof(kTopPubs[0]));

    item.isGfnThursday = (indexInCatalog < 48) ||
                         (dUp.find("NEW") != std::string::npos && indexInCatalog < 160);

    static const char* const kNewKeys[] = {"2025", "2026", "REMASTERED", "REMAKE", "DEFINITIVE EDITION", "II", " 2", " 3", " 4"};
    item.isNewRelease = (indexInCatalog < 72) ||
                        ContainsAny(tUp, kNewKeys, sizeof(kNewKeys) / sizeof(kNewKeys[0]));


    uint32_t mask = GenreBit(StoreGenre::All);
    static const char* const kAction[] = {"ACTION", "ACCION", "COMBAT", "FIGHT", "NINJA", "SOULS", "DEVIL", "ASSASSIN", "BATMAN", "SPIDER", "TOMB RAIDER", "GHOST", "WITCHER", "CYBERPUNK", "MONSTER HUNTER", "YAKUZA"};
    static const char* const kRpg[] = {"RPG", "ROLE-PLAYING", "FANTASY", "BALDUR", "ELDER SCROLLS", "FALLOUT", "DIABLO", "STARFIELD", "PERSONA", "DRAGON", "FINAL FANTASY", "WITCHER", "CYBERPUNK", "PATH OF EXILE", "GENSHIN", "MASS EFFECT"};
    static const char* const kShooter[] = {"SHOOTER", "FPS", "CALL OF DUTY", "BATTLEFIELD", "DOOM", "APEX", "FORTNITE", "COUNTER-STRIKE", "OVERWATCH", "DESTINY", "HALO", "FAR CRY", "RAINBOW SIX", "BORDERLANDS", "METRO", "WOLFENSTEIN", "GHOST RECON", "S.T.A.L.K.E.R", "CRYSIS", "TITANFALL"};
    static const char* const kAdventure[] = {"ADVENTURE", "AVENTURA", "EXPLOR", "SURVIVAL", "STORY", "SUBNAUTICA", "NO MAN'S SKY", "TOMB RAIDER", "ALAN WAKE", "RESIDENT EVIL", "CONTROL", "LIFE IS STRANGE", "A PLAGUE TALE"};
    static const char* const kStrategy[] = {"STRATEGY", "ESTRATEGIA", "TACTICAL", "RTS", "SIMULATION", "CITY", "CIVILIZATION", "TOTAL WAR", "AGE OF EMPIRES", "STELLARIS", "HEARTS OF IRON", "CRUSADER", "XCOM", "ANNO", "FROSTPUNK", "CITIES: SKYLINES", "FACTORIO"};
    static const char* const kSports[] = {"SPORT", "RACING", "CARRERAS", "FORZA", "NEED FOR SPEED", "F1 ", "FIFA", "EA SPORTS", "NBA", "ROCKET LEAGUE", "TRACKMANIA", "ASSETTO", "DIRT", "WRC", "RIDER", "MOTO", "GOLF", "FOOTBALL"};
    static const char* const kIndie[] = {"INDIE", "ROGUELIKE", "ROGUELITE", "METROIDVANIA", "PIXEL", "HADES", "HOLLOW KNIGHT", "CELESTE", "STARDEW", "TERRARIA", "DEAD CELLS", "VAMPIRE SURVIVORS", "BALATRO", "DAVE THE DIVER", "PALWORLD", "VALHEIM"};

    if (ContainsAny(all, kAction, sizeof(kAction) / sizeof(kAction[0]))) mask |= GenreBit(StoreGenre::Action);
    if (ContainsAny(all, kRpg, sizeof(kRpg) / sizeof(kRpg[0]))) mask |= GenreBit(StoreGenre::Rpg);
    if (ContainsAny(all, kShooter, sizeof(kShooter) / sizeof(kShooter[0]))) mask |= GenreBit(StoreGenre::Shooter);
    if (ContainsAny(all, kAdventure, sizeof(kAdventure) / sizeof(kAdventure[0]))) mask |= GenreBit(StoreGenre::Adventure);
    if (ContainsAny(all, kStrategy, sizeof(kStrategy) / sizeof(kStrategy[0]))) mask |= GenreBit(StoreGenre::Strategy);
    if (ContainsAny(all, kSports, sizeof(kSports) / sizeof(kSports[0]))) mask |= GenreBit(StoreGenre::SportsRacing);
    if (ContainsAny(all, kIndie, sizeof(kIndie) / sizeof(kIndie[0]))) mask |= GenreBit(StoreGenre::Indie);

    if (mask == GenreBit(StoreGenre::All)) {
        mask |= ((indexInCatalog % 2 == 0) ? GenreBit(StoreGenre::Action) : GenreBit(StoreGenre::Adventure));
    }
    item.genreMask = mask;
}

bool StoreItemMatchesCategory(const StoreGameItem& item, StoreCategory cat, StoreGenre genre) {
    (void)genre;
    switch (cat) {
    case StoreCategory::All:         return true;
    case StoreCategory::GfnThursday: return item.isGfnThursday;
    case StoreCategory::TopSellers:  return item.isTopSeller;
    case StoreCategory::MostPopular: return item.isTopSeller || item.isFreeToPlay || item.linked;
    case StoreCategory::NewReleases: return item.isNewRelease;
    case StoreCategory::FreeToPlay:  return item.isFreeToPlay;
    default: return true;
    }
}

bool StoreItemMatchesSearch(const StoreGameItem& item, const std::string& query) {
    if (query.empty()) return true;
    const std::string qUp = ToUpperAscii(query);
    if (ToUpperAscii(item.title).find(qUp) != std::string::npos) return true;
    if (ToUpperAscii(item.store).find(qUp) != std::string::npos) return true;
    if (ToUpperAscii(item.publisher).find(qUp) != std::string::npos) return true;
    if (ToUpperAscii(item.genresText).find(qUp) != std::string::npos) return true;
    return false;
}

void ClampStoreState(StoreViewState& st, int gameCount) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 3);
    st.categoryCursor = std::clamp(st.categoryCursor, 0, static_cast<int>(StoreCategory::Count) - 1);
    st.genreCursor = std::clamp(st.genreCursor, 0, static_cast<int>(StoreGenre::Count) - 1);

    const auto profActions = BuildProfileMenuActions(st.signedIn);
    st.profileSelection = profActions.empty()
                              ? 0
                              : std::clamp(st.profileSelection, 0, static_cast<int>(profActions.size()) - 1);

    if (gameCount <= 0) {
        st.selectedIndex = 0;
        st.scrollRow = 0;
        return;
    }
    st.selectedIndex = std::clamp(st.selectedIndex, 0, gameCount - 1);
    const int totalRows = (gameCount + kStoreGridCols - 1) / kStoreGridCols;
    const int maxScrollRow = std::max(0, totalRows - kStoreGridVisibleRows);
    const int selRow = st.selectedIndex / kStoreGridCols;
    st.scrollRow = std::clamp(st.scrollRow, 0, maxScrollRow);
    if (selRow < st.scrollRow) st.scrollRow = selRow;
    else if (selRow >= st.scrollRow + kStoreGridVisibleRows) st.scrollRow = selRow - kStoreGridVisibleRows + 1;
}

void StoreToggleProfileMenu(StoreViewState& st) {
    if (st.qrModalOpen) st.qrModalOpen = false;
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = StoreFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = StoreFocusZone::Grid;
    }
}

bool StoreOpenQrForSelected(StoreViewState& st, const std::vector<StoreGameItem>& games) {
    if (games.empty()) return false;
    const int idx = std::clamp(st.selectedIndex, 0, static_cast<int>(games.size()) - 1);
    st.profileMenuOpen = false;
    st.qrModalOpen = true;
    st.qrModalGameIndex = games[static_cast<size_t>(idx)].catalogIndex;
    st.qrModalItem = games[static_cast<size_t>(idx)];
    st.focusZone = StoreFocusZone::QrModal;
    return true;
}

StoreCommand StoreMoveHorizontal(StoreViewState& st, int gameCount, int dir) {
    StoreCommand cmd{};
    if (dir == 0 || st.profileMenuOpen || st.qrModalOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.focusZone == StoreFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 4) % 4;
        return cmd;
    }
    if (st.focusZone == StoreFocusZone::Categories) {
        constexpr int kCats = static_cast<int>(StoreCategory::Count);
        st.categoryCursor = (st.categoryCursor + step + kCats) % kCats;
        st.activeCategory = static_cast<StoreCategory>(st.categoryCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        cmd.kind = StoreCommandKind::CategoryChanged;
        return cmd;
    }

    if (gameCount > 0) {
        const int row = st.selectedIndex / kStoreGridCols;
        const int rowStart = row * kStoreGridCols;
        const int rowEnd = std::min(gameCount, rowStart + kStoreGridCols);
        const int rowLen = std::max(1, rowEnd - rowStart);
        const int col = st.selectedIndex - rowStart;
        st.selectedIndex = rowStart + ((col + step + rowLen) % rowLen);
        ClampStoreState(st, gameCount);
    }
    return cmd;
}

StoreCommand StoreMoveVertical(StoreViewState& st, int gameCount, int dir) {
    StoreCommand cmd{};
    if (dir == 0 || st.qrModalOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int n = static_cast<int>(actions.size());
            st.profileSelection = (st.profileSelection + step + n) % n;
        }
        return cmd;
    }

    if (step < 0) {
        if (st.focusZone == StoreFocusZone::Grid) {
            const int row = st.selectedIndex / kStoreGridCols;
            if (row > 0) {
                st.selectedIndex = std::max(0, st.selectedIndex - kStoreGridCols);
                ClampStoreState(st, gameCount);
            } else {
                st.focusZone = StoreFocusZone::Categories;
                st.categoryCursor = static_cast<int>(st.activeCategory);
            }
        } else if (st.focusZone == StoreFocusZone::Categories) {
            st.focusZone = StoreFocusZone::TopBar;
            st.topBarSelection = static_cast<int>(UiTab::Store);
        }
    } else {
        if (st.focusZone == StoreFocusZone::TopBar) {
            st.focusZone = StoreFocusZone::Categories;
            st.categoryCursor = static_cast<int>(st.activeCategory);
        } else if (st.focusZone == StoreFocusZone::Categories) {
            st.focusZone = StoreFocusZone::Grid;
            ClampStoreState(st, gameCount);
        } else if (st.focusZone == StoreFocusZone::Grid && gameCount > 0) {
            const int next = st.selectedIndex + kStoreGridCols;
            if (next < gameCount) {
                st.selectedIndex = next;
                ClampStoreState(st, gameCount);
            } else {
                const int lastRowStart = ((gameCount - 1) / kStoreGridCols) * kStoreGridCols;
                if (st.selectedIndex < lastRowStart) {
                    st.selectedIndex = gameCount - 1;
                    ClampStoreState(st, gameCount);
                }
            }
        }
    }
    return cmd;
}

StoreCommand StoreActivate(StoreViewState& st, const std::vector<StoreGameItem>& games) {
    StoreCommand cmd{};

    if (st.qrModalOpen) {
        if (st.signedIn && st.qrModalItem.hasLaunchId && st.qrModalItem.catalogIndex >= 0) {
            cmd.kind = StoreCommandKind::LaunchGame;
            cmd.catalogIndex = st.qrModalItem.catalogIndex;
        }
        st.qrModalOpen = false;
        st.focusZone = StoreFocusZone::Grid;
        return cmd;
    }

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = StoreFocusZone::Grid;
            cmd.kind = StoreCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }

    if (st.focusZone == StoreFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            StoreToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = StoreCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 2));
        if (cmd.tab == UiTab::Store) {
            st.focusZone = StoreFocusZone::Grid;
            cmd.kind = StoreCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == StoreFocusZone::Categories) {
        st.activeCategory = static_cast<StoreCategory>(st.categoryCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        st.focusZone = StoreFocusZone::Grid;
        cmd.kind = StoreCommandKind::CategoryChanged;
        return cmd;
    }

    if (st.catalogError) {
        cmd.kind = StoreCommandKind::RefreshStore;
        return cmd;
    }

    if (!games.empty()) {
        const int idx = std::clamp(st.selectedIndex, 0, static_cast<int>(games.size()) - 1);
        const auto& item = games[static_cast<size_t>(idx)];
        if (item.linked && st.signedIn && item.hasLaunchId) {
            cmd.kind = StoreCommandKind::LaunchGame;
            cmd.catalogIndex = item.catalogIndex;
        } else {
            (void)StoreOpenQrForSelected(st, games);
        }
    }
    return cmd;
}

bool StoreCancel(StoreViewState& st) {
    if (st.qrModalOpen) {
        st.qrModalOpen = false;
        st.focusZone = StoreFocusZone::Grid;
        return true;
    }
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = StoreFocusZone::Grid;
        return true;
    }
    if (st.focusZone != StoreFocusZone::Grid) {
        st.focusZone = StoreFocusZone::Grid;
        return true;
    }
    return false;
}

StoreCommand StoreCycleCategory(StoreViewState& st, int gameCount, int dir) {
    StoreCommand cmd{};
    const int step = (dir >= 0) ? 1 : -1;
    constexpr int kCats = static_cast<int>(StoreCategory::Count);
    const int next = (static_cast<int>(st.activeCategory) + step + kCats) % kCats;
    st.activeCategory = static_cast<StoreCategory>(next);
    st.categoryCursor = next;
    st.selectedIndex = 0;
    st.scrollRow = 0;
    ClampStoreState(st, gameCount);
    cmd.kind = StoreCommandKind::CategoryChanged;
    return cmd;
}

StoreLayout DrawStoreView(Canvas& canvas,
                          const FontRenderer& font,
                          const StoreViewState& st,
                          const std::vector<StoreGameItem>& games,
                          UiImageCache* imageCache,
                          const RgbaImage* brandLogo,
                          const QrEncoderFn& qrEncoder,
                          uint32_t nowMs) {
    StoreLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    TopBarState tb{};
    tb.activeTab = (st.focusZone == StoreFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3))
                       : UiTab::Store;
    tb.topBarFocused = (st.focusZone == StoreFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int contentW = W - marginX * 2;

    const int heroY = layout.topBar.barRect.bottom() + sy(14);
    const int heroH = sy(248);
    const int heroRad = std::max(10, sy(theme::kHeroRadius));
    layout.heroRect = Rect{marginX, heroY, contentW, heroH};

    const StoreGameItem* focused = nullptr;
    if (!games.empty()) {
        const int idx = std::clamp(st.selectedIndex, 0, static_cast<int>(games.size()) - 1);
        focused = &games[static_cast<size_t>(idx)];
    }

    canvas.FillRoundedGradientH(layout.heroRect, heroRad, theme::kSurface, theme::kSurfaceElevated);

    std::shared_ptr<const RgbaImage> heroImg;
    if (focused && imageCache) {
        const std::string& heroUrl = !focused->heroImageUrl.empty() ? focused->heroImageUrl : focused->imageUrl;
        if (!heroUrl.empty()) {
            heroImg = imageCache->RequestHeroDebounced(heroUrl, nowMs, 150);
            if (!heroImg && !focused->imageUrl.empty()) {
                heroImg = imageCache->RequestCover(focused->imageUrl, true);
            }
        }
    }

    if (heroImg && heroImg->valid()) {
        canvas.BlitImageCover(*heroImg, layout.heroRect, heroRad, 255);
        const int leftFadeW = (layout.heroRect.w * 66) / 100;
        canvas.FillRoundedGradientH(Rect{layout.heroRect.x, layout.heroRect.y, leftFadeW, layout.heroRect.h},
                                    heroRad, Rgba{10, 13, 17, 248}, Rgba{10, 13, 17, 28});
        canvas.FillRoundedGradientV(
            Rect{layout.heroRect.x, layout.heroRect.y + layout.heroRect.h / 2,
                 layout.heroRect.w, layout.heroRect.h - layout.heroRect.h / 2},
            heroRad, Rgba{10, 13, 17, 0}, Rgba{10, 13, 17, 200});
    } else {
        canvas.FillRoundedGradientH(layout.heroRect, heroRad, Rgba{18, 24, 30, 255}, Rgba{24, 33, 42, 255});
    }

    canvas.DrawRoundedRectOutline(layout.heroRect, heroRad, 1, theme::kBorderSubtle);
    canvas.FillRoundedRect(
        Rect{layout.heroRect.x + sx(4), layout.heroRect.y + sy(20), std::max(4, sx(5)), layout.heroRect.h - sy(40)},
        3, theme::kLime);

    const int infoX = layout.heroRect.x + sx(40);
    const int maxInfoW = (layout.heroRect.w * 56) / 100;

    const int badgeY = layout.heroRect.y + sy(22);
    const int badgePx = std::max(11, sy(14));
    const bool hasSearch = !st.searchQuery.empty();
    const char* catLabel = hasSearch
                               ? (en ? "SEARCH RESULTS" : "RESULTADOS DE BÚSQUEDA")
                               : StoreCategoryLabel(st.activeCategory, st.language);
    const int catPillW = font.MeasureText(catLabel, badgePx).width + sx(24);
    const int catPillH = sy(26);
    canvas.FillRoundedRect(Rect{infoX, badgeY, catPillW, catPillH}, catPillH / 2, theme::kLimeSoftFill);
    canvas.DrawRoundedRectOutline(Rect{infoX, badgeY, catPillW, catPillH}, catPillH / 2, 1, theme::kLime);
    font.DrawText(canvas, infoX + catPillW / 2, badgeY + (catPillH - badgePx) / 2,
                  catLabel, badgePx, theme::kLime, TextAlign::Center);

    // Píldora de búsqueda integrada en Tienda (activada con △)
    const int spH = sy(38);
    const int spPx = std::max(12, sy(16));
    const int spRight = layout.heroRect.right() - sx(24);
    if (hasSearch) {
        const char* clrLbl = en ? "[O] Clear" : "[O] Limpiar";
        const int clrW = font.MeasureText(clrLbl, spPx).width + sx(26);
        layout.clearSearchRect = Rect{spRight - clrW, badgeY - sy(4), clrW, spH};
        canvas.FillRoundedRect(layout.clearSearchRect, spH / 2, Rgba{18, 24, 30, 232});
        canvas.DrawRoundedRectOutline(layout.clearSearchRect, spH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.clearSearchRect.x + clrW / 2, layout.clearSearchRect.y + (spH - spPx) / 2,
                      clrLbl, spPx, theme::kTextSecondary, TextAlign::Center);

        const int spW = sx(340);
        layout.searchPillRect = Rect{layout.clearSearchRect.x - sx(10) - spW, badgeY - sy(4), spW, spH};
        canvas.FillRoundedRect(layout.searchPillRect, spH / 2, Rgba{14, 22, 12, 238});
        canvas.DrawRoundedRectOutline(layout.searchPillRect, spH / 2, 2, theme::kLime);
        const int icS = std::max(14, sy(18));
        DrawNavIcon(canvas, Rect{layout.searchPillRect.x + sx(14), layout.searchPillRect.y + (spH - icS) / 2, icS, icS},
                    NavIcon::Search, theme::kLime);
        const std::string qLabel = "[△] "" + st.searchQuery + """;
        font.DrawTextEllipsis(canvas, layout.searchPillRect.x + sx(14) + icS + sx(8),
                              layout.searchPillRect.y + (spH - spPx) / 2,
                              spW - icS - sx(34), qLabel.c_str(), spPx, theme::kTextPrimary);
    } else {
        const char* ph = en ? "[△] Search games..." : "[△] Buscar juegos...";
        const int spW = sx(256);
        layout.searchPillRect = Rect{spRight - spW, badgeY - sy(4), spW, spH};
        canvas.FillRoundedRect(layout.searchPillRect, spH / 2, Rgba{15, 20, 26, 224});
        canvas.DrawRoundedRectOutline(layout.searchPillRect, spH / 2, 1, theme::kBorderStrong);
        const int icS = std::max(14, sy(18));
        DrawNavIcon(canvas, Rect{layout.searchPillRect.x + sx(14), layout.searchPillRect.y + (spH - icS) / 2, icS, icS},
                    NavIcon::Search, theme::kLime);
        font.DrawTextEllipsis(canvas, layout.searchPillRect.x + sx(14) + icS + sx(8),
                              layout.searchPillRect.y + (spH - spPx) / 2,
                              spW - icS - sx(30), ph, spPx, theme::kTextSecondary);
    }

    if (focused) {
        const int titlePx = std::max(22, sy(36));
        const int titleY = badgeY + catPillH + sy(10);
        font.DrawTextEllipsis(canvas, infoX, titleY, maxInfoW,
                              focused->title.c_str(), titlePx, theme::kTextPrimary, TextAlign::Left);

        const int descPx = std::max(13, sy(18));
        const int descY = titleY + titlePx + sy(8);
        std::string desc = focused->description;
        if (desc.empty()) {
            const std::string stName = ShortStoreLabel(focused->store);
            desc = focused->linked
                       ? (en ? ("Owned in your " + stName + " library. Ready to stream on GeForce NOW.")
                             : ("Disponible en tu biblioteca de " + stName + ". Listo para jugar en GeForce NOW."))
                       : (en ? ("Available on GeForce NOW via " + stName + ". Open QR to purchase on your phone or PC.")
                             : ("Compatible con GeForce NOW mediante " + stName + ". Abre el QR para comprarlo desde tu móvil o PC."));
        }
        font.DrawTextWrapped(canvas, Rect{infoX, descY, maxInfoW, sy(52)}, desc.c_str(), descPx, theme::kTextSecondary, 2, sy(4));

        const int btnY = layout.heroRect.bottom() - sy(64);
        const int btnH = sy(46);
        const int btnRad = btnH / 2;
        const bool canPlay = focused->linked && st.signedIn && focused->hasLaunchId;
        const int btnW = sx(canPlay ? 210 : 256);
        layout.heroPrimaryBtnRect = Rect{infoX, btnY, btnW, btnH};

        if (st.focusZone == StoreFocusZone::Grid && !st.profileMenuOpen && !st.qrModalOpen) {
            canvas.DrawRoundedGlow(layout.heroPrimaryBtnRect, btnRad, std::max(4, sx(7)), theme::kLimeGlow);
        }
        canvas.FillRoundedRect(layout.heroPrimaryBtnRect, btnRad, theme::kLime);
        const int btnFontPx = std::max(14, sy(19));
        const char* cta = canPlay ? (en ? "PLAY NOW" : "JUGAR AHORA")
                                  : (en ? "BUY / STORE QR" : "COMPRAR (QR)");
        font.DrawText(canvas, layout.heroPrimaryBtnRect.x + btnW / 2, btnY + (btnH - btnFontPx) / 2,
                      cta, btnFontPx, theme::kTextOnLime, TextAlign::Center);

        int metaX = layout.heroPrimaryBtnRect.right() + sx(18);
        const std::string stBadge = ShortStoreLabel(focused->store);
        const int stPx = std::max(12, sy(16));
        const int stW = font.MeasureText(stBadge.c_str(), stPx).width + sx(24);
        const int stH = sy(34);
        const Rect stRect{metaX, btnY + (btnH - stH) / 2, stW, stH};
        canvas.FillRoundedRect(stRect, stH / 2, StoreBadgeBg(focused->store));
        canvas.DrawRoundedRectOutline(stRect, stH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, stRect.x + stRect.w / 2, stRect.y + (stH - stPx) / 2,
                      stBadge.c_str(), stPx, theme::kTextPrimary, TextAlign::Center);

        metaX = stRect.right() + sx(12);
        if (focused->supportedControls != 0) {
            const bool hasPad = (focused->supportedControls & kUiControlGamepad) != 0;
            const bool hasKbm = (focused->supportedControls & kUiControlKeyboardMouse) != 0;
            const int icS = std::max(15, sy(19));
            const int cPadX = sx(9);
            const int cGap = sx(7);
            const int cCnt = (hasPad ? 1 : 0) + (hasKbm ? 1 : 0);
            const int cW = cPadX * 2 + cCnt * icS + (cCnt > 1 ? cGap : 0);
            const Rect cR{metaX, btnY + (btnH - stH) / 2, cW, stH};
            canvas.FillRoundedRect(cR, stH / 2, Rgba{20, 26, 34, 235});
            canvas.DrawRoundedRectOutline(cR, stH / 2, 1, theme::kBorderStrong);
            int ix = cR.x + cPadX;
            const int iy = cR.y + (stH - icS) / 2;
            if (hasPad) {
                DrawNavIcon(canvas, Rect{ix, iy, icS, icS}, NavIcon::Gamepad, theme::kLime);
                ix += icS + cGap;
            }
            if (hasKbm) {
                DrawNavIcon(canvas, Rect{ix, iy, icS, icS}, NavIcon::Keyboard, theme::kTextPrimary);
            }
            metaX = cR.right() + sx(12);
        } else {
            metaX += sx(4);
        }
        if (focused->isFreeToPlay) {
            const char* f2pTxt = en ? "FREE TO PLAY" : "GRATUITO";
            const int fw = font.MeasureText(f2pTxt, stPx).width + sx(22);
            const Rect fRect{metaX, btnY + (btnH - stH) / 2, fw, stH};
            canvas.FillRoundedRect(fRect, stH / 2, Rgba{24, 58, 36, 255});
            canvas.DrawRoundedRectOutline(fRect, stH / 2, 1, theme::kOnline);
            font.DrawText(canvas, fRect.x + fRect.w / 2, fRect.y + (stH - stPx) / 2,
                          f2pTxt, stPx, theme::kOnline, TextAlign::Center);
            metaX = fRect.right() + sx(14);
        }
        if (focused->linked) {
            const char* ownTxt = en ? "IN YOUR LIBRARY" : "EN TU BIBLIOTECA";
            font.DrawText(canvas, metaX, btnY + (btnH - stPx) / 2, ownTxt, stPx, theme::kLime);
        }
    } else {
        const int titlePx = std::max(22, sy(34));
        const char* title = st.catalogLoading
                                ? (en ? "Loading GeForce NOW Store..." : "Cargando Tienda de GeForce NOW...")
                                : (en ? "Discover GeForce NOW Catalog" : "Descubre el catálogo de GeForce NOW");
        font.DrawText(canvas, infoX, badgeY + catPillH + sy(18), title, titlePx, theme::kTextPrimary);
        const char* sub = st.catalogLoading
                              ? (en ? "Fetching full catalog, categories and high-res covers..."
                                    : "Descargando catálogo completo, categorías y portadas...")
                              : (en ? "Select another category or press X to refresh the Store."
                                    : "Elige otra categoría o pulsa X para actualizar el catálogo de Tienda.");
        font.DrawText(canvas, infoX, badgeY + catPillH + titlePx + sy(32), sub, std::max(14, sy(19)), theme::kTextSecondary);
    }

    const int catRowY = layout.heroRect.bottom() + sy(16);
    const int catH = sy(38);
    const int catFontPx = std::max(12, sy(16));
    const int catGap = sx(10);
    int cx = marginX;
    for (int i = 0; i < static_cast<int>(StoreCategory::Count); ++i) {
        const auto cat = static_cast<StoreCategory>(i);
        const char* lbl = StoreCategoryLabel(cat, st.language);
        const int pw = font.MeasureText(lbl, catFontPx).width + sx(26);
        const Rect pr{cx, catRowY, pw, catH};
        layout.categoryRects[static_cast<size_t>(i)] = pr;

        const bool isActive = (st.activeCategory == cat);
        const bool isFocused = (st.focusZone == StoreFocusZone::Categories && st.categoryCursor == i &&
                                !st.profileMenuOpen && !st.qrModalOpen);
        if (isFocused) {
            canvas.DrawRoundedGlow(pr, catH / 2, std::max(3, sx(6)), theme::kLimeGlow);
            canvas.FillRoundedRect(pr, catH / 2, theme::kLime);
            canvas.DrawRoundedRectOutline(pr, catH / 2, 2, theme::kLimeBright);
        } else if (isActive) {
            canvas.FillRoundedRect(pr, catH / 2, theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(pr, catH / 2, 1, theme::kLime);
        } else {
            canvas.FillRoundedRect(pr, catH / 2, theme::kSurface);
            canvas.DrawRoundedRectOutline(pr, catH / 2, 1, theme::kBorderSubtle);
        }
        const Rgba fg = isFocused ? theme::kTextOnLime : (isActive ? theme::kLime : theme::kTextSecondary);
        font.DrawText(canvas, pr.x + pr.w / 2, pr.y + (pr.h - catFontPx) / 2,
                      lbl, catFontPx, fg, TextAlign::Center);
        cx += pw + catGap;
    }

    char countBuf[48];
    if (!games.empty()) {
        std::snprintf(countBuf, sizeof(countBuf), "%d / %zu",
                      std::clamp(st.selectedIndex, 0, static_cast<int>(games.size()) - 1) + 1,
                      games.size());
    } else {
        std::snprintf(countBuf, sizeof(countBuf), "0");
    }
    font.DrawText(canvas, W - marginX, catRowY + (catH - catFontPx) / 2, countBuf, catFontPx, theme::kTextMuted, TextAlign::Right);

    const int gridTop = catRowY + catH + sy(16);

    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};
    const int gridAvailH = std::max(120, layout.footerRect.y - gridTop - sy(10));
    layout.gridRect = Rect{marginX, gridTop, contentW, gridAvailH};

    const int gapX = sx(20);
    const int gapY = sy(16);
    const int cardW = (contentW - gapX * (kStoreGridCols - 1)) / kStoreGridCols;
    const int titleSpace = sy(24);
    const int rowH = (gridAvailH - gapY) / kStoreGridVisibleRows;
    const int cardH = std::max(sy(110), rowH - titleSpace);
    const int cardRad = std::max(8, sy(12));

    if (!games.empty()) {
        const int totalCount = static_cast<int>(games.size());
        const int startIdx = std::clamp(st.scrollRow * kStoreGridCols, 0, std::max(0, totalCount - 1));
        const int maxVisible = kStoreGridCols * kStoreGridVisibleRows;
        const int visible = std::min(maxVisible, totalCount - startIdx);

        if (imageCache) {
            const int preEnd = std::min(totalCount, startIdx + visible + kStoreGridCols);
            for (int idx = startIdx; idx < preEnd; ++idx) {
                if (!games[static_cast<size_t>(idx)].imageUrl.empty()) {
                    const bool highPrio = (idx < startIdx + visible);
                    (void)imageCache->RequestStoreCover(games[static_cast<size_t>(idx)].imageUrl, highPrio);
                }
            }
        }

        layout.visibleCardRects.resize(static_cast<size_t>(visible));
        layout.visibleCardIndices.resize(static_cast<size_t>(visible));
        int focusedSlot = -1;

        auto drawSlot = [&](int slot, bool isFocused) {
            const int gameIdx = startIdx + slot;
            const auto& item = games[static_cast<size_t>(gameIdx)];
            const int rIdx = slot / kStoreGridCols;
            const int cIdx = slot % kStoreGridCols;
            const int baseX = marginX + cIdx * (cardW + gapX);
            const int baseY = gridTop + rIdx * (rowH + gapY);
            const int exX = isFocused ? sx(6) : 0;
            const int exY = isFocused ? sy(6) : 0;
            const Rect r{baseX - exX, baseY - exY, cardW + exX * 2, cardH + exY * 2};
            layout.visibleCardRects[static_cast<size_t>(slot)] = r;
            layout.visibleCardIndices[static_cast<size_t>(slot)] = gameIdx;

            if (isFocused) {
                canvas.DrawRoundedGlow(r, cardRad, std::max(4, sx(9)), theme::kLimeGlow);
            }

            std::shared_ptr<const RgbaImage> cover;
            if (imageCache && !item.imageUrl.empty()) {
                cover = imageCache->RequestStoreCover(item.imageUrl, true);
            }
            if (cover && cover->valid()) {
                canvas.BlitImageCover(*cover, r, cardRad, 255);
                const int scrimH = r.h / 3;
                canvas.FillRoundedGradientV(Rect{r.x, r.bottom() - scrimH, r.w, scrimH},
                                            cardRad, Rgba{10, 14, 18, 0}, Rgba{10, 14, 18, 175});
            } else {
                canvas.FillRoundedGradientV(r, cardRad, theme::kSurfaceElevated, theme::kCardPlaceholder);
                const std::string init = MakeInitials(item.title);
                const int initPx = std::max(20, sy(36));
                font.DrawText(canvas, r.x + r.w / 2, r.y + r.h / 2 - initPx / 2,
                              init.c_str(), initPx, isFocused ? theme::kLime : theme::kBorderStrong,
                              TextAlign::Center);
            }

            const std::string stShort = ShortStoreLabel(item.store);
            const int tagPx = std::max(9, sy(12));
            const int tagH = sy(20);
            const bool hasPad = (item.supportedControls & kUiControlGamepad) != 0;
            const bool hasKbm = (item.supportedControls & kUiControlKeyboardMouse) != 0;
            const int ctrlIc = std::max(11, sy(14));
            const int ctrlCount = (hasPad ? 1 : 0) + (hasKbm ? 1 : 0);
            const int ctrlPillW = (ctrlCount > 0) ? (sx(8) + ctrlCount * ctrlIc + (ctrlCount > 1 ? sx(4) : 0)) : 0;
            const int maxTagW = std::max(sx(34), r.w - sx(16) - (ctrlPillW > 0 ? (ctrlPillW + sx(5)) : 0));
            const int tagW = std::min(font.MeasureText(stShort.c_str(), tagPx).width + sx(12), maxTagW);
            const Rect tagR{r.x + sx(8), r.bottom() - tagH - sy(8), tagW, tagH};
            canvas.FillRoundedRect(tagR, 5, Rgba{11, 14, 18, 215});
            font.DrawTextEllipsis(canvas, tagR.x + sx(6), tagR.y + (tagH - tagPx) / 2,
                                  tagR.w - sx(12), stShort.c_str(), tagPx, theme::kTextSecondary);
            if (ctrlPillW > 0) {
                const Rect cR{tagR.right() + sx(5), tagR.y, ctrlPillW, tagH};
                canvas.FillRoundedRect(cR, 5, Rgba{11, 14, 18, 215});
                int cxIcon = cR.x + sx(4);
                const int cyIcon = cR.y + (tagH - ctrlIc) / 2;
                if (hasPad) {
                    DrawNavIcon(canvas, Rect{cxIcon, cyIcon, ctrlIc, ctrlIc}, NavIcon::Gamepad, theme::kLime);
                    cxIcon += ctrlIc + sx(4);
                }
                if (hasKbm) {
                    DrawNavIcon(canvas, Rect{cxIcon, cyIcon, ctrlIc, ctrlIc}, NavIcon::Keyboard, theme::kTextPrimary);
                }
            }

            if (item.linked) {
                const char* own = en ? "OWNED" : "TUYO";
                const int ow = font.MeasureText(own, tagPx).width + sx(12);
                const Rect oR{r.x + sx(8), r.y + sy(8), ow, tagH};
                canvas.FillRoundedRect(oR, 5, Rgba{22, 42, 12, 230});
                canvas.DrawRoundedRectOutline(oR, 5, 1, theme::kLime);
                font.DrawText(canvas, oR.x + oR.w / 2, oR.y + (tagH - tagPx) / 2,
                              own, tagPx, theme::kLime, TextAlign::Center);
            }

            if (item.favorite) {
                const int favS = std::max(20, sy(24));
                const Rect favR{r.right() - favS - sx(8), r.y + sy(8), favS, favS};
                canvas.FillCircle(static_cast<float>(favR.x) + favS * 0.5f,
                                  static_cast<float>(favR.y) + favS * 0.5f,
                                  favS * 0.5f, Rgba{11, 14, 18, 215});
                DrawNavIcon(canvas, Rect{favR.x + 4, favR.y + 4, favS - 8, favS - 8}, NavIcon::Heart, theme::kLime);
            }

            canvas.DrawRoundedRectOutline(r, cardRad, isFocused ? std::max(2, sx(3)) : 1,
                                          isFocused ? theme::kLime : theme::kBorderSubtle);

            const int namePx = std::max(12, sy(15));
            font.DrawTextEllipsis(canvas, baseX + sx(2), baseY + cardH + sy(5), cardW - sx(4),
                                  item.title.c_str(), namePx,
                                  isFocused ? theme::kTextPrimary : theme::kTextSecondary,
                                  TextAlign::Left);
        };

        for (int slot = 0; slot < visible; ++slot) {
            const int gameIdx = startIdx + slot;
            const bool isFocused = (st.focusZone == StoreFocusZone::Grid && !st.profileMenuOpen &&
                                    !st.qrModalOpen && gameIdx == st.selectedIndex);
            if (isFocused) {
                focusedSlot = slot;
                continue;
            }
            drawSlot(slot, false);
        }
        if (focusedSlot >= 0) drawSlot(focusedSlot, true);

        const int totalRows = (totalCount + kStoreGridCols - 1) / kStoreGridCols;
        if (totalRows > kStoreGridVisibleRows) {
            const int sbX = W - marginX + sx(16);
            const int sbW = std::max(4, sx(5));
            const int sbH = gridAvailH - sy(12);
            canvas.FillRoundedRect(Rect{sbX, gridTop, sbW, sbH}, sbW / 2, theme::kSurfaceElevated);
            const int thumbH = std::max(sy(36), (sbH * kStoreGridVisibleRows) / totalRows);
            const int maxScroll = std::max(1, totalRows - kStoreGridVisibleRows);
            const int thumbY = gridTop + ((sbH - thumbH) * st.scrollRow) / maxScroll;
            canvas.FillRoundedRect(Rect{sbX, thumbY, sbW, thumbH}, sbW / 2, theme::kLime);
        }
    } else {
        const Rect emptyBox{marginX, gridTop, contentW, std::min(sy(220), gridAvailH)};
        canvas.FillRoundedRect(emptyBox, heroRad, theme::kSurface);
        canvas.DrawRoundedRectOutline(emptyBox, heroRad, 1, theme::kBorderSubtle);
        const char* msg = st.catalogLoading
                              ? (en ? "Loading GeForce NOW Store catalog..." : "Descargando catálogo completo de la Tienda...")
                              : (st.catalogError
                                     ? (en ? "Could not load Store catalog. Press X to retry."
                                           : "No se pudo cargar la Tienda. Pulsa X para reintentar.")
                                     : (!st.searchQuery.empty()
                                            ? (en ? "No games match your search. Press △ to edit or O to clear."
                                                  : "Sin resultados para tu búsqueda. Pulsa △ para editar o O para limpiar.")
                                            : (en ? "No games found in this category. Press □ to switch category."
                                                  : "No hay títulos en esta categoría. Pulsa □ para cambiar de categoría.")));
        const int msgPx = std::max(15, sy(21));
        font.DrawText(canvas, emptyBox.x + emptyBox.w / 2, emptyBox.y + emptyBox.h / 2 - msgPx / 2,
                      msg, msgPx, theme::kTextSecondary, TextAlign::Center);
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, (focused && focused->linked) ? "Jugar" : "Comprar (QR)"},
        {PadGlyph::Triangle, st.searchQuery.empty() ? "Buscar" : "Editar búsqueda"},
        {PadGlyph::Square, "Categoría"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, (focused && focused->linked) ? "Play" : "Buy (QR)"},
        {PadGlyph::Triangle, st.searchQuery.empty() ? "Search" : "Edit Search"},
        {PadGlyph::Square, "Category"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — TIENDA v" + (st.appVersion.empty() ? std::string("1.24") : st.appVersion);
    DrawFooterHints(canvas, font, layout.footerRect, en ? hintsEn : hintsEs, 5, rightVer.c_str());

    if (st.profileMenuOpen) {
        ProfileMenuState pm{};
        pm.language = st.language;
        pm.signedIn = st.signedIn;
        pm.hasRecoverableSession = st.hasRecoverableSession;
        pm.selectedIndex = st.profileSelection;
        pm.userName = st.userName;
        pm.userSubtitle = st.userSubtitle;
        pm.linkedSummary = st.linkedSummary;
        const ProfileMenuLayout pml = DrawProfileDropdown(canvas, font, layout.topBar, pm);
        layout.profilePanelRect = pml.panelRect;
        layout.profileItemRects = pml.itemRects;
        layout.profileItemActions = pml.itemActions;
    }

    if (st.qrModalOpen) {
        canvas.FillRect(Rect{0, 0, W, H}, theme::kOverlayScrim);
        const int mw = sx(940);
        const int mh = sy(500);
        const Rect modal{(W - mw) / 2, (H - mh) / 2, mw, mh};
        layout.qrModalRect = modal;
        const int rad = std::max(12, sy(18));

        canvas.FillRoundedRect(Rect{modal.x + 6, modal.y + 8, mw, mh}, rad, Rgba{0, 0, 0, 160});
        canvas.FillRoundedRect(modal, rad, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(modal, rad, 2, theme::kLime);
        canvas.FillRoundedRect(Rect{modal.x + sx(28), modal.y + sy(4), mw - sx(56), std::max(3, sy(4))}, 2, theme::kLime);

        const int padX = sx(34);
        const int padY = sy(30);
        const int qrBoxSize = sy(270);
        const Rect qrCard{modal.right() - padX - qrBoxSize, modal.y + padY + sy(22), qrBoxSize, qrBoxSize};

        const std::string buyUrl = BuildStorePurchaseUrl(st.qrModalItem.title, st.qrModalItem.store, st.qrModalItem.storeUrl);
        const std::string storeLabel = ShortStoreLabel(st.qrModalItem.store);

        const int leftX = modal.x + padX;
        const int leftW = qrCard.x - leftX - sx(30);
        font.DrawText(canvas, leftX, modal.y + padY,
                      en ? "PURCHASE / EXTERNAL STORE" : "TIENDA EXTERNA • CÓDIGO QR",
                      std::max(12, sy(15)), theme::kLime);
        font.DrawTextEllipsis(canvas, leftX, modal.y + padY + sy(28), leftW,
                              st.qrModalItem.title.c_str(), std::max(22, sy(32)), theme::kTextPrimary);

        const int stPillW = font.MeasureText(storeLabel.c_str(), std::max(12, sy(16))).width + sx(26);
        const Rect stPill{leftX, modal.y + padY + sy(76), stPillW, sy(34)};
        canvas.FillRoundedRect(stPill, stPill.h / 2, StoreBadgeBg(st.qrModalItem.store));
        canvas.DrawRoundedRectOutline(stPill, stPill.h / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, stPill.x + stPill.w / 2, stPill.y + (stPill.h - std::max(12, sy(16))) / 2,
                      storeLabel.c_str(), std::max(12, sy(16)), theme::kTextPrimary, TextAlign::Center);

        const std::string desc = !st.qrModalItem.description.empty()
                                     ? st.qrModalItem.description
                                     : (en ? ("Scan the QR code with your phone to open " + storeLabel +
                                              " and add this title to your linked account, then play it in GeForce NOW.")
                                           : ("Escanea el código QR con tu móvil para abrir " + storeLabel +
                                              ", añadir este juego a tu cuenta vinculada y jugarlo en GeForce NOW."));
        font.DrawTextWrapped(canvas, Rect{leftX, stPill.bottom() + sy(18), leftW, sy(126)},
                             desc.c_str(), std::max(13, sy(18)), theme::kTextSecondary, 4, sy(5));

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
        const int btnH = sy(40);
        int bx = leftX;
        if (st.signedIn && st.qrModalItem.hasLaunchId) {
            layout.qrLaunchBtnRect = Rect{bx, footY - btnH / 2, sx(236), btnH};
            canvas.FillRoundedRect(layout.qrLaunchBtnRect, btnH / 2, theme::kLime);
            font.DrawText(canvas, layout.qrLaunchBtnRect.x + layout.qrLaunchBtnRect.w / 2,
                          layout.qrLaunchBtnRect.y + (btnH - std::max(13, sy(17))) / 2,
                          en ? "[X] Launch on GFN" : "[X] Iniciar en GFN",
                          std::max(13, sy(17)), theme::kTextOnLime, TextAlign::Center);
            bx = layout.qrLaunchBtnRect.right() + sx(16);
        }
        layout.qrCloseBtnRect = Rect{bx, footY - btnH / 2, sx(176), btnH};
        canvas.FillRoundedRect(layout.qrCloseBtnRect, btnH / 2, theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.qrCloseBtnRect, btnH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.qrCloseBtnRect.x + layout.qrCloseBtnRect.w / 2,
                      layout.qrCloseBtnRect.y + (btnH - std::max(13, sy(17))) / 2,
                      en ? "[O] Close" : "[O] Cerrar",
                      std::max(13, sy(17)), theme::kTextPrimary, TextAlign::Center);
    }

    return layout;
}

StoreCommand StoreHandleClick(StoreViewState& st,
                              const StoreLayout& layout,
                              const std::vector<StoreGameItem>& games,
                              int x, int y) {
    StoreCommand cmd{};

    if (st.qrModalOpen) {
        if (!layout.qrLaunchBtnRect.empty() && layout.qrLaunchBtnRect.contains(x, y)) {
            return StoreActivate(st, games);
        }
        if (layout.qrCloseBtnRect.contains(x, y) || !layout.qrModalRect.contains(x, y)) {
            st.qrModalOpen = false;
            st.focusZone = StoreFocusZone::Grid;
        }
        return cmd;
    }

    if (st.profileMenuOpen) {
        for (size_t i = 0; i < layout.profileItemRects.size() && i < layout.profileItemActions.size(); ++i) {
            if (layout.profileItemRects[i].contains(x, y)) {
                st.profileSelection = static_cast<int>(i);
                st.profileMenuOpen = false;
                st.focusZone = StoreFocusZone::Grid;
                cmd.kind = StoreCommandKind::ProfileMenuAction;
                cmd.profileAction = layout.profileItemActions[i];
                return cmd;
            }
        }
        st.profileMenuOpen = false;
        st.focusZone = StoreFocusZone::Grid;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            StoreToggleProfileMenu(st);
            return cmd;
        }
        if (topHit != static_cast<int>(UiTab::Store)) {
            cmd.kind = StoreCommandKind::OpenTab;
            cmd.tab = static_cast<UiTab>(topHit);
        }
        return cmd;
    }

    if (!layout.clearSearchRect.empty() && layout.clearSearchRect.contains(x, y)) {
        st.searchQuery.clear();
        st.selectedIndex = 0;
        st.scrollRow = 0;
        cmd.kind = StoreCommandKind::ClearSearch;
        return cmd;
    }

    if (!layout.searchPillRect.empty() && layout.searchPillRect.contains(x, y)) {
        cmd.kind = StoreCommandKind::OpenSearch;
        return cmd;
    }

    if (layout.heroPrimaryBtnRect.contains(x, y)) {
        st.focusZone = StoreFocusZone::Grid;
        return StoreActivate(st, games);
    }

    for (size_t i = 0; i < layout.categoryRects.size(); ++i) {
        if (layout.categoryRects[i].contains(x, y)) {
            st.activeCategory = static_cast<StoreCategory>(i);
            st.categoryCursor = static_cast<int>(i);
            st.selectedIndex = 0;
            st.scrollRow = 0;
            st.focusZone = StoreFocusZone::Grid;
            cmd.kind = StoreCommandKind::CategoryChanged;
            return cmd;
        }
    }



    for (size_t i = 0; i < layout.visibleCardRects.size() && i < layout.visibleCardIndices.size(); ++i) {
        if (layout.visibleCardRects[i].contains(x, y)) {
            const int gameIdx = layout.visibleCardIndices[i];
            st.focusZone = StoreFocusZone::Grid;
            if (st.selectedIndex == gameIdx) {
                return StoreActivate(st, games);
            }
            st.selectedIndex = gameIdx;
            return cmd;
        }
    }

    return cmd;
}

}  // namespace p4n::ui
