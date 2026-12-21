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
    if (up == "STEAM") return Rgba{32, 58, 82, 240};
    if (up == "EPIC GAMES") return Rgba{42, 46, 54, 240};
    if (up == "UBISOFT") return Rgba{36, 58, 112, 240};
    if (up == "XBOX") return Rgba{22, 104, 42, 240};
    if (up == "GOG") return Rgba{92, 42, 118, 240};
    if (up == "EA APP") return Rgba{122, 34, 42, 240};
    if (up == "BATTLE.NET") return Rgba{22, 74, 128, 240};
    return Rgba{32, 40, 50, 240};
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

bool ShouldShowStoreHero(const StoreViewState& st, int gameCount) {
    return st.searchQuery.empty() && st.scrollRow == 0 && gameCount > 0;
}

int EffectiveStoreVisibleRows(const StoreViewState& st, int gameCount) {
    return ShouldShowStoreHero(st, gameCount) ? 1 : kStoreGridVisibleRows;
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
    const std::string st = ShortStoreLabel(store);
    if (!explicitUrl.empty() && explicitUrl.rfind("http", 0) == 0) {
        // Solo usar steamUrl explicita si la tienda elegida es Steam
        const bool isSteamUrl = (explicitUrl.find("steampowered.com") != std::string::npos);
        if (!isSteamUrl || st == "STEAM") {
            return explicitUrl;
        }
    }
    const std::string q = UrlEncodeQuery(title);
    if (st == "EPIC GAMES") return "https://store.epicgames.com/browse?q=" + q;
    if (st == "UBISOFT") return "https://store.ubisoft.com/search?q=" + q;
    if (st == "XBOX") return "https://www.xbox.com/games/browse?q=" + q;
    if (st == "GOG") return "https://www.gog.com/en/games?query=" + q;
    if (st == "EA APP") return "https://www.ea.com/games/library/pc-download?q=" + q;
    if (st == "BATTLE.NET") return "https://shop.battle.net/search?q=" + q;
    return "https://store.steampowered.com/search/?term=" + q;
}

std::vector<int> BuildStoreHeroSlides(const std::vector<StoreGameItem>& games) {
    std::vector<int> slides;
    slides.reserve(kStoreHeroMaxSlides);
    auto addIfNew = [&](int idx) {
        if (static_cast<int>(slides.size()) >= kStoreHeroMaxSlides) return;
        if (std::find(slides.begin(), slides.end(), idx) == slides.end()) {
            slides.push_back(idx);
        }
    };
    static const char* const kRecentYearKeys[] = {"2026", "2025", "REMASTERED", "REMAKE", "DEFINITIVE EDITION"};
    static const char* const kNewDescKeys[] = {"NEW ", "NUEVO", "LAUNCH", "LANZAMIENTO", "GFN THURSDAY"};
    // 1. Priorizar titulos recientes reales (ano 2025/2026, ediciones nuevas o texto de lanzamiento) con arte panoramico
    for (int i = 0; i < static_cast<int>(games.size()) && static_cast<int>(slides.size()) < kStoreHeroMaxSlides; ++i) {
        const auto& g = games[static_cast<size_t>(i)];
        if (g.heroImageUrl.empty()) continue;
        const std::string tUp = ToUpperAscii(g.title);
        const std::string dUp = ToUpperAscii(g.description);
        if (ContainsAny(tUp, kRecentYearKeys, sizeof(kRecentYearKeys) / sizeof(kRecentYearKeys[0])) ||
            ContainsAny(dUp, kNewDescKeys, sizeof(kNewDescKeys) / sizeof(kNewDescKeys[0]))) {
            addIfNew(i);
        }
    }
    // 2. Completar con destacados populares / F2P de grandes publishers con arte panoramico (evitar solo indices 0..5 alfabeticos)
    for (int i = 0; i < static_cast<int>(games.size()) && static_cast<int>(slides.size()) < kStoreHeroMaxSlides; ++i) {
        const auto& g = games[static_cast<size_t>(i)];
        if (!g.heroImageUrl.empty() && (g.isTopSeller || g.isFreeToPlay) && i >= 10) {
            addIfNew(i);
        }
    }
    // 3. Completar con destacados con arte panoramico
    for (int i = 0; i < static_cast<int>(games.size()) && static_cast<int>(slides.size()) < kStoreHeroMaxSlides; ++i) {
        const auto& g = games[static_cast<size_t>(i)];
        if (!g.heroImageUrl.empty()) {
            addIfNew(i);
        }
    }
    // 4. Respaldo con primeros titulos disponibles (incluso si aun no tienen arte)
    for (int i = 0; i < static_cast<int>(games.size()) && static_cast<int>(slides.size()) < kStoreHeroMaxSlides; ++i) {
        addIfNew(i);
    }
    return slides;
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
    for (const auto& s : item.availableStores) {
        if (ToUpperAscii(s).find(qUp) != std::string::npos) return true;
    }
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

    const int heroMax = std::min(kStoreHeroMaxSlides, std::max(0, gameCount));
    st.heroCount = heroMax;
    st.heroIndex = (heroMax > 0) ? std::clamp(st.heroIndex, 0, heroMax - 1) : 0;

    if (gameCount <= 0) {
        st.selectedIndex = 0;
        st.scrollRow = 0;
        if (st.focusZone == StoreFocusZone::Hero) st.focusZone = StoreFocusZone::Categories;
        return;
    }

    st.selectedIndex = std::clamp(st.selectedIndex, 0, gameCount - 1);
    const int totalRows = (gameCount + kStoreGridCols - 1) / kStoreGridCols;
    const int selRow = st.selectedIndex / kStoreGridCols;

    if (!st.searchQuery.empty()) {
        if (st.focusZone == StoreFocusZone::Hero) st.focusZone = StoreFocusZone::Grid;
        const int maxScrollRow = std::max(0, totalRows - kStoreGridVisibleRows);
        st.scrollRow = std::clamp(st.scrollRow, 0, maxScrollRow);
        if (selRow < st.scrollRow) st.scrollRow = selRow;
        else if (selRow >= st.scrollRow + kStoreGridVisibleRows) st.scrollRow = selRow - kStoreGridVisibleRows + 1;
    } else {
        // En scrollRow == 0 se muestra el banner + 2 filas; al bajar a fila >= 2 se oculta el banner y se muestran hasta 3 filas.
        if (selRow <= 1 && st.scrollRow == 0) {
            st.scrollRow = 0;
        } else {
            const int maxScrollRow = (totalRows <= 2) ? 0 : std::max(1, totalRows - kStoreGridVisibleRows);
            if (selRow == 0) st.scrollRow = 0;
            else if (selRow < st.scrollRow) st.scrollRow = selRow;
            else {
                const int vis = (st.scrollRow == 0) ? 2 : kStoreGridVisibleRows;
                if (selRow >= st.scrollRow + vis) {
                    st.scrollRow = std::max(1, selRow - kStoreGridVisibleRows + 1);
                }
            }
            st.scrollRow = std::clamp(st.scrollRow, 0, maxScrollRow);
        }
        if (st.scrollRow > 0 && st.focusZone == StoreFocusZone::Hero) {
            st.focusZone = StoreFocusZone::Grid;
        }
    }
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
    if (st.focusZone == StoreFocusZone::Hero) {
        const int hc = std::min(kStoreHeroMaxSlides, std::max(0, gameCount));
        if (hc > 0) {
            st.heroCount = hc;
            st.heroIndex = (st.heroIndex + step + hc) % hc;
        }
        return cmd;
    }
    if (st.focusZone == StoreFocusZone::Categories) {
        constexpr int kCats = static_cast<int>(StoreCategory::Count);
        st.categoryCursor = (st.categoryCursor + step + kCats) % kCats;
        st.activeCategory = static_cast<StoreCategory>(st.categoryCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        st.heroIndex = 0;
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

    const bool heroAvailable = ShouldShowStoreHero(st, gameCount);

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
            if (heroAvailable) {
                st.focusZone = StoreFocusZone::Hero;
            } else {
                st.focusZone = StoreFocusZone::TopBar;
                st.topBarSelection = static_cast<int>(UiTab::Store);
            }
        } else if (st.focusZone == StoreFocusZone::Hero) {
            st.focusZone = StoreFocusZone::TopBar;
            st.topBarSelection = static_cast<int>(UiTab::Store);
        }
    } else {
        if (st.focusZone == StoreFocusZone::TopBar) {
            if (heroAvailable) {
                st.focusZone = StoreFocusZone::Hero;
            } else {
                st.focusZone = StoreFocusZone::Categories;
                st.categoryCursor = static_cast<int>(st.activeCategory);
            }
        } else if (st.focusZone == StoreFocusZone::Hero) {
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
        // v1.26.12: Solo lanzar desde el modal QR si el juego ya pertenece a la biblioteca del usuario
        if (st.qrModalItem.linked && st.signedIn && st.qrModalItem.hasLaunchId && st.qrModalItem.catalogIndex >= 0) {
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
            st.focusZone = ShouldShowStoreHero(st, static_cast<int>(games.size()))
                               ? StoreFocusZone::Hero
                               : StoreFocusZone::Grid;
            cmd.kind = StoreCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == StoreFocusZone::Hero) {
        const auto slides = BuildStoreHeroSlides(games);
        if (!slides.empty()) {
            const int sIdx = std::clamp(st.heroIndex, 0, static_cast<int>(slides.size()) - 1);
            const int gIdx = slides[static_cast<size_t>(sIdx)];
            cmd.kind = StoreCommandKind::OpenGameDetail;
            cmd.catalogIndex = games[static_cast<size_t>(gIdx)].catalogIndex;
        }
        return cmd;
    }

    if (st.focusZone == StoreFocusZone::Categories) {
        st.activeCategory = static_cast<StoreCategory>(st.categoryCursor);
        st.selectedIndex = 0;
        st.scrollRow = 0;
        st.heroIndex = 0;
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
        cmd.kind = StoreCommandKind::OpenGameDetail;
        cmd.catalogIndex = item.catalogIndex;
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
    st.heroIndex = 0;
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
    const int heroRad = std::max(10, sy(theme::kHeroRadius));
    const bool hasSearch = !st.searchQuery.empty();
    const bool showHero = ShouldShowStoreHero(st, static_cast<int>(games.size()));

    // =========================================================================
    // Banner destacado estilo GeForce NOW (v1.26.12)
    // =========================================================================
    if (showHero) {
        layout.heroGameIndices = BuildStoreHeroSlides(games);
        const int slideCount = static_cast<int>(layout.heroGameIndices.size());
        const int activeSlide = (slideCount > 0) ? std::clamp(st.heroIndex, 0, slideCount - 1) : 0;
        const auto& heroGame = games[static_cast<size_t>(layout.heroGameIndices[static_cast<size_t>(activeSlide)])];

        const int heroH = sy(480);
        layout.heroRect = Rect{marginX, layout.topBar.barRect.bottom() + sy(12), contentW, heroH};
        const bool heroFocused = (st.focusZone == StoreFocusZone::Hero && !st.profileMenuOpen && !st.qrModalOpen);

        if (heroFocused) {
            canvas.DrawRoundedGlow(layout.heroRect, heroRad, std::max(5, sx(10)), theme::kLimeGlow);
        }

        std::shared_ptr<const RgbaImage> heroImg;
        if (imageCache) {
            const std::string& hUrl = !heroGame.heroImageUrl.empty() ? heroGame.heroImageUrl : heroGame.imageUrl;
            if (!hUrl.empty()) {
                heroImg = imageCache->RequestHeroDebounced(hUrl, nowMs, 60);
                if (!heroImg && !heroGame.imageUrl.empty()) {
                    heroImg = imageCache->RequestStoreCover(heroGame.imageUrl, true);
                }
            }
        }

        if (heroImg && heroImg->valid()) {
            canvas.BlitImageCover(*heroImg, layout.heroRect, heroRad, 255);
        } else {
            canvas.FillRoundedGradientV(layout.heroRect, heroRad, Rgba{24, 32, 42, 255}, Rgba{12, 16, 22, 255});
        }

        // Degradado oscuro suave a lo ancho completo y abajo para evitar cortes visibles
        canvas.PushClip(layout.heroRect);
        canvas.FillGradientH(layout.heroRect, Rgba{8, 11, 15, 240}, Rgba{8, 11, 15, 0});
        canvas.FillGradientV(Rect{layout.heroRect.x, layout.heroRect.bottom() - sy(110), layout.heroRect.w, sy(110)},
                             Rgba{8, 11, 15, 0}, Rgba{8, 11, 15, 220});
        canvas.PopClip();

        // Contenido izquierdo del banner: insignia destacado, titulo grande, tienda + etiqueta, boton verde VER DETALLES
        const int hlX = layout.heroRect.x + sx(48);
        const int hlMaxW = (layout.heroRect.w * 48) / 100;
        int hy = layout.heroRect.y + (heroH - sy(196)) / 2;

        const char* featTag = heroGame.isFreeToPlay
                                  ? (en ? "FEATURED  •  FREE TO PLAY" : "DESTACADO  •  GRATUITO")
                                  : (heroGame.isNewRelease
                                         ? (en ? "NEW ON GEFORCE NOW" : "NUEVO EN GEFORCE NOW")
                                         : (en ? "FEATURED ON GEFORCE NOW" : "DESTACADO EN GEFORCE NOW"));
        const int tagPx = std::max(11, sy(13));
        font.DrawText(canvas, hlX, hy, featTag, tagPx, theme::kLime);
        hy += tagPx + sy(12);

        const int titlePx = std::max(24, sy(42));
        font.DrawTextEllipsis(canvas, hlX, hy, hlMaxW, heroGame.title.c_str(), titlePx, theme::kTextPrimary);
        hy += titlePx + sy(14);

        // Tienda (con logo) + genero o estado
        const int metaPx = std::max(12, sy(16));
        const int sLogoS = std::max(15, sy(18));
        DrawStoreLogo(canvas, Rect{hlX, hy, sLogoS, sLogoS}, ParseStoreLogo(heroGame.store), theme::kTextPrimary);
        std::string metaStr = ShortStoreLabel(heroGame.store);
        if (heroGame.availableStores.size() > 1) {
            metaStr += " +" + std::to_string(heroGame.availableStores.size() - 1);
        }
        if (!heroGame.genresText.empty()) {
            metaStr += "   •   " + heroGame.genresText;
        } else if (!heroGame.publisher.empty()) {
            metaStr += "   •   " + heroGame.publisher;
        }
        font.DrawTextEllipsis(canvas, hlX + sLogoS + sx(10), hy + (sLogoS - metaPx) / 2,
                              hlMaxW - sLogoS - sx(10), metaStr.c_str(), metaPx, theme::kTextSecondary);
        hy += sLogoS + sy(22);

        // Boton verde lima VER DETALLES (como en la captura oficial de GeForce NOW)
        const char* btnLbl = en ? "VIEW DETAILS" : "VER DETALLES";
        const int btnPx = std::max(13, sy(17));
        const int btnW = std::max(sx(186), font.MeasureText(btnLbl, btnPx).width + sx(52));
        const int btnH = sy(44);
        layout.heroPrimaryBtnRect = Rect{hlX, std::min(hy, layout.heroRect.bottom() - btnH - sy(38)), btnW, btnH};
        if (heroFocused) {
            canvas.DrawRoundedGlow(layout.heroPrimaryBtnRect, sy(8), std::max(4, sx(7)), theme::kLimeGlow);
        }
        canvas.FillRoundedRect(layout.heroPrimaryBtnRect, sy(8), theme::kLime);
        if (heroFocused) {
            canvas.DrawRoundedRectOutline(layout.heroPrimaryBtnRect, sy(8), 2, Rgba{255, 255, 255, 225});
        }
        font.DrawText(canvas, layout.heroPrimaryBtnRect.x + layout.heroPrimaryBtnRect.w / 2,
                      layout.heroPrimaryBtnRect.y + (btnH - btnPx) / 2,
                      btnLbl, btnPx, theme::kTextOnLime, TextAlign::Center);

        // Boton circular lateral derecho '>' para pasar al siguiente destacado
        if (slideCount > 1) {
            const int arrowS = std::max(32, sy(42));
            layout.heroNextBtnRect = Rect{
                layout.heroRect.right() - sx(24) - arrowS,
                layout.heroRect.y + (heroH - arrowS) / 2,
                arrowS, arrowS
            };
            const float acx = static_cast<float>(layout.heroNextBtnRect.x) + static_cast<float>(arrowS) * 0.5f;
            const float acy = static_cast<float>(layout.heroNextBtnRect.y) + static_cast<float>(arrowS) * 0.5f;
            canvas.FillCircle(acx, acy, static_cast<float>(arrowS) * 0.5f, Rgba{14, 18, 24, 210});
            canvas.DrawCircleOutline(acx, acy, static_cast<float>(arrowS) * 0.5f - 1.0f, 1.4f,
                                     heroFocused ? theme::kLime : theme::kBorderStrong);
            const int chS = std::max(14, arrowS / 2);
            DrawNavIcon(canvas, Rect{layout.heroNextBtnRect.x + (arrowS - chS) / 2,
                                     layout.heroNextBtnRect.y + (arrowS - chS) / 2, chS, chS},
                        NavIcon::ChevronRight, theme::kTextPrimary);

            // Puntos indicadores centrados abajo (punto verde lima activo + puntos grises)
            const int dotR = std::max(4, sy(5));
            const int dotGap = sx(14);
            const int totalDotsW = slideCount * (dotR * 2) + (slideCount - 1) * dotGap;
            int dx = layout.heroRect.x + (layout.heroRect.w - totalDotsW) / 2;
            const int dy = layout.heroRect.bottom() - sy(18);
            layout.heroDotRects.clear();
            for (int i = 0; i < slideCount; ++i) {
                const bool act = (i == activeSlide);
                const float dcx = static_cast<float>(dx + dotR);
                const float dcy = static_cast<float>(dy);
                canvas.FillCircle(dcx, dcy, act ? static_cast<float>(dotR) * 1.25f : static_cast<float>(dotR),
                                  act ? theme::kLime : Rgba{150, 162, 176, 170});
                layout.heroDotRects.push_back(Rect{dx - 4, dy - dotR - 4, dotR * 2 + 8, dotR * 2 + 8});
                dx += dotR * 2 + dotGap;
            }
        }

        canvas.DrawRoundedRectOutline(layout.heroRect, heroRad, heroFocused ? 3 : 1,
                                      heroFocused ? theme::kLime : theme::kBorderSubtle);
    } else {
        layout.heroRect = Rect{marginX, layout.topBar.barRect.bottom(), contentW, 0};
    }

    // =========================================================================
    // Fila de categorias + barra de busqueda integrada
    // =========================================================================
    const int catRowY = layout.heroRect.bottom() + sy(14);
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

    const int spH = catH;
    const int spPx = std::max(11, sy(15));
    int rightEdge = W - marginX;
    char countBuf[64];
    if (st.liveSearching) {
        std::snprintf(countBuf, sizeof(countBuf), en ? "Searching..." : "Buscando...");
    } else if (!games.empty()) {
        std::snprintf(countBuf, sizeof(countBuf), "%d / %zu",
                      std::clamp(st.selectedIndex, 0, static_cast<int>(games.size()) - 1) + 1,
                      games.size());
    } else {
        std::snprintf(countBuf, sizeof(countBuf), "0");
    }
    const int cntW = font.MeasureText(countBuf, catFontPx).width;
    font.DrawText(canvas, rightEdge, catRowY + (catH - catFontPx) / 2, countBuf, catFontPx,
                  st.liveSearching ? theme::kLime : theme::kTextMuted, TextAlign::Right);
    rightEdge -= cntW + sx(16);

    if (hasSearch) {
        const char* clrLbl = en ? "[O] Clear" : "[O] Limpiar";
        const int clrW = font.MeasureText(clrLbl, spPx).width + sx(22);
        layout.clearSearchRect = Rect{rightEdge - clrW, catRowY, clrW, spH};
        canvas.FillRoundedRect(layout.clearSearchRect, spH / 2, Rgba{18, 24, 30, 232});
        canvas.DrawRoundedRectOutline(layout.clearSearchRect, spH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.clearSearchRect.x + clrW / 2, layout.clearSearchRect.y + (spH - spPx) / 2,
                      clrLbl, spPx, theme::kTextSecondary, TextAlign::Center);
        rightEdge = layout.clearSearchRect.x - sx(8);

        const int spW = std::min(sx(270), std::max(sx(140), rightEdge - cx - sx(10)));
        layout.searchPillRect = Rect{rightEdge - spW, catRowY, spW, spH};
        canvas.FillRoundedRect(layout.searchPillRect, spH / 2, Rgba{14, 22, 12, 238});
        canvas.DrawRoundedRectOutline(layout.searchPillRect, spH / 2, 2, theme::kLime);
        const int icS = std::max(14, sy(17));
        DrawNavIcon(canvas, Rect{layout.searchPillRect.x + sx(12), layout.searchPillRect.y + (spH - icS) / 2, icS, icS},
                    NavIcon::Search, theme::kLime);
        const std::string qLabel = "[△] \"" + st.searchQuery + "\"";
        font.DrawTextEllipsis(canvas, layout.searchPillRect.x + sx(12) + icS + sx(8),
                              layout.searchPillRect.y + (spH - spPx) / 2,
                              spW - icS - sx(28), qLabel.c_str(), spPx, theme::kTextPrimary);
    } else {
        const char* ph = en ? "[△] Search..." : "[△] Buscar...";
        const int spW = std::min(sx(210), std::max(sx(130), rightEdge - cx - sx(10)));
        if (rightEdge - spW > cx + sx(6)) {
            layout.searchPillRect = Rect{rightEdge - spW, catRowY, spW, spH};
            canvas.FillRoundedRect(layout.searchPillRect, spH / 2, Rgba{15, 20, 26, 224});
            canvas.DrawRoundedRectOutline(layout.searchPillRect, spH / 2, 1, theme::kBorderStrong);
            const int icS = std::max(14, sy(17));
            DrawNavIcon(canvas, Rect{layout.searchPillRect.x + sx(12), layout.searchPillRect.y + (spH - icS) / 2, icS, icS},
                        NavIcon::Search, theme::kLime);
            font.DrawTextEllipsis(canvas, layout.searchPillRect.x + sx(12) + icS + sx(8),
                                  layout.searchPillRect.y + (spH - spPx) / 2,
                                  spW - icS - sx(26), ph, spPx, theme::kTextSecondary);
        }
    }

    // =========================================================================
    // Cuadricula de portadas (6 columnas x 2 filas con banner, 6x3 al bajar/buscar)
    // =========================================================================
    const int gridTop = catRowY + catH + sy(14);
    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};
    const int gridAvailH = std::max(120, layout.footerRect.y - gridTop - sy(10));
    layout.gridRect = Rect{marginX, gridTop, contentW, gridAvailH};

    const int visRows = EffectiveStoreVisibleRows(st, static_cast<int>(games.size()));
    const int gapX = sx(20);
    const int gapY = sy(14);
    const int cardW = (contentW - gapX * (kStoreGridCols - 1)) / kStoreGridCols;
    const int titleSpace = sy(24);
    const int rowH = (gridAvailH - gapY * (visRows - 1)) / visRows;
    const int cardH = std::max(sy(108), rowH - titleSpace);
    const int cardRad = std::max(8, sy(12));

    if (!games.empty()) {
        const int totalCount = static_cast<int>(games.size());
        const int startIdx = std::clamp(st.scrollRow * kStoreGridCols, 0, std::max(0, totalCount - 1));
        const int maxVisible = kStoreGridCols * visRows;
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
            // Tamano fijo (cardW x cardH) tambien al enfocar para mantener ruta rapida 1:1 memcpy en BlitImageCover.
            const Rect r{baseX, baseY, cardW, cardH};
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
                const int initPx = std::max(20, sy(34));
                font.DrawText(canvas, r.x + r.w / 2, r.y + r.h / 2 - initPx / 2,
                              init.c_str(), initPx, isFocused ? theme::kLime : theme::kBorderStrong,
                              TextAlign::Center);
            }

            // Logo de tienda + etiqueta + iconos de mando/teclado
            std::string stShort = ShortStoreLabel(item.store);
            if (item.availableStores.size() > 1) {
                stShort += " +" + std::to_string(item.availableStores.size() - 1);
            }
            const int tagPx = std::max(9, sy(11));
            const int tagH = sy(22);
            const int logoS = std::max(12, sy(14));
            const bool hasPad = (item.supportedControls & kUiControlGamepad) != 0;
            const bool hasKbm = (item.supportedControls & kUiControlKeyboardMouse) != 0;
            const int ctrlIc = std::max(11, sy(14));
            const int ctrlCount = (hasPad ? 1 : 0) + (hasKbm ? 1 : 0);
            const int ctrlPillW = (ctrlCount > 0) ? (sx(8) + ctrlCount * ctrlIc + (ctrlCount > 1 ? sx(4) : 0)) : 0;
            const int maxTagW = std::max(sx(40), r.w - sx(16) - (ctrlPillW > 0 ? (ctrlPillW + sx(5)) : 0));
            const int tagW = std::min(sx(8) + logoS + sx(4) + font.MeasureText(stShort.c_str(), tagPx).width + sx(8), maxTagW);
            const Rect tagR{r.x + sx(8), r.bottom() - tagH - sy(8), tagW, tagH};
            canvas.FillRoundedRect(tagR, 5, Rgba{11, 14, 18, 224});
            DrawStoreLogo(canvas, Rect{tagR.x + sx(4), tagR.y + (tagH - logoS) / 2, logoS, logoS},
                          ParseStoreLogo(item.store), theme::kTextPrimary);
            if (tagR.w > logoS + sx(16)) {
                font.DrawTextEllipsis(canvas, tagR.x + sx(4) + logoS + sx(4), tagR.y + (tagH - tagPx) / 2,
                                      tagR.w - logoS - sx(12), stShort.c_str(), tagPx, theme::kTextSecondary);
            }
            if (ctrlPillW > 0) {
                const Rect cR{tagR.right() + sx(5), tagR.y, ctrlPillW, tagH};
                canvas.FillRoundedRect(cR, 5, Rgba{11, 14, 18, 224});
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
                canvas.FillRoundedRect(oR, 5, Rgba{22, 42, 12, 232});
                canvas.DrawRoundedRectOutline(oR, 5, 1, theme::kLime);
                font.DrawText(canvas, oR.x + oR.w / 2, oR.y + (tagH - tagPx) / 2,
                              own, tagPx, theme::kLime, TextAlign::Center);
            } else if (item.isFreeToPlay) {
                const char* fr = en ? "FREE" : "GRATIS";
                const int fw = font.MeasureText(fr, tagPx).width + sx(12);
                const Rect fR{r.x + sx(8), r.y + sy(8), fw, tagH};
                canvas.FillRoundedRect(fR, 5, Rgba{16, 48, 30, 232});
                canvas.DrawRoundedRectOutline(fR, 5, 1, theme::kOnline);
                font.DrawText(canvas, fR.x + fR.w / 2, fR.y + (tagH - tagPx) / 2,
                              fr, tagPx, theme::kOnline, TextAlign::Center);
            }

            const char* tierTxt = RequiredTierBadgeText(item.minTier);
            int rightEdge = r.right() - sx(8);
            if (tierTxt && tierTxt[0] != '\0') {
                const bool isUlt = (MembershipTierRank(item.minTier) >= 2);
                const int tPx = std::max(8, sy(10));
                const int tw = font.MeasureText(tierTxt, tPx).width + sx(12);
                const Rect tR{rightEdge - tw, r.y + sy(8), tw, tagH};
                const Rgba tBg = isUlt ? Rgba{42, 18, 66, 235} : Rgba{14, 38, 62, 235};
                const Rgba tFg = isUlt ? Rgba{206, 130, 255, 255} : Rgba{86, 196, 255, 255};
                canvas.FillRoundedRect(tR, 5, tBg);
                canvas.DrawRoundedRectOutline(tR, 5, 1, tFg);
                font.DrawText(canvas, tR.x + tR.w / 2, tR.y + (tagH - tPx) / 2,
                              tierTxt, tPx, tFg, TextAlign::Center);
                rightEdge = tR.x - sx(5);
            }

            if (item.favorite) {
                const int favS = std::max(20, sy(24));
                const Rect favR{rightEdge - favS, r.y + sy(8), favS, favS};
                canvas.FillCircle(static_cast<float>(favR.x) + static_cast<float>(favS) * 0.5f,
                                  static_cast<float>(favR.y) + static_cast<float>(favS) * 0.5f,
                                  static_cast<float>(favS) * 0.5f, Rgba{11, 14, 18, 215});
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
        if (totalRows > visRows) {
            const int sbX = W - marginX + sx(16);
            const int sbW = std::max(4, sx(5));
            const int sbH = gridAvailH - sy(12);
            canvas.FillRoundedRect(Rect{sbX, gridTop, sbW, sbH}, sbW / 2, theme::kSurfaceElevated);
            const int thumbH = std::max(sy(36), (sbH * visRows) / totalRows);
            const int maxScroll = std::max(1, totalRows - visRows);
            const int thumbY = gridTop + ((sbH - thumbH) * std::min(st.scrollRow, maxScroll)) / maxScroll;
            canvas.FillRoundedRect(Rect{sbX, thumbY, sbW, thumbH}, sbW / 2, theme::kLime);
        }
    } else {
        const Rect emptyBox{marginX, gridTop, contentW, std::min(sy(220), gridAvailH)};
        canvas.FillRoundedRect(emptyBox, heroRad, theme::kSurface);
        canvas.DrawRoundedRectOutline(emptyBox, heroRad, 1, theme::kBorderSubtle);
        const char* msg = (st.catalogLoading || st.liveSearching)
                              ? (st.liveSearching
                                     ? (en ? "Searching GeForce NOW catalog..." : "Buscando en el catálogo de GeForce NOW...")
                                     : (en ? "Loading GeForce NOW Store catalog..." : "Descargando catálogo completo de la Tienda..."))
                              : (st.catalogError
                                     ? (en ? "Could not load Store catalog. Press X to retry."
                                           : "No se pudo cargar la Tienda. Pulsa X para reintentar.")
                                     : (!st.searchQuery.empty()
                                            ? (en ? "No games match your search. Press △ to edit or O to clear."
                                                  : "Sin resultados para tu búsqueda. Pulsa △ para editar o O para limpiar.")
                                            : (en ? "No games found in this category. Press □ to switch category."
                                                  : "No hay títulos en esta categoría. Pulsa □ para cambiar de categoría.")));
        const int msgPx = std::max(15, sy(21));
        font.DrawText(canvas, emptyBox.x + emptyBox.w / 2,
                      emptyBox.y + emptyBox.h / 2 - msgPx / 2 - ((st.catalogLoading || st.liveSearching) ? sy(14) : 0),
                      msg, msgPx, theme::kTextSecondary, TextAlign::Center);
        if (st.catalogLoading || st.liveSearching) {
            // Barra unidireccional continua sin rebote
            const int bw = sx(360);
            const int bh = std::max(5, sy(6));
            const Rect bg{emptyBox.x + (emptyBox.w - bw) / 2, emptyBox.y + emptyBox.h / 2 + sy(22), bw, bh};
            canvas.FillRoundedRect(bg, bh / 2, theme::kSurfaceElevated);
            const int sw = bw / 3;
            const int span = bw + sw;
            const int ox = static_cast<int>((nowMs / 3u) % static_cast<uint32_t>(span)) - sw;
            canvas.PushClip(bg);
            canvas.FillRoundedRect(Rect{bg.x + ox, bg.y, sw, bh}, bh / 2, theme::kLime);
            canvas.PopClip();
        }
    }

    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, "Detalles"},
        {PadGlyph::Triangle, st.searchQuery.empty() ? "Buscar" : "Editar búsqueda"},
        {PadGlyph::Square, "Categoría"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, "Details"},
        {PadGlyph::Triangle, st.searchQuery.empty() ? "Search" : "Edit Search"},
        {PadGlyph::Square, "Category"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — TIENDA v" + (st.appVersion.empty() ? std::string("1.29") : st.appVersion);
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

        const int stPillW = font.MeasureText(storeLabel.c_str(), std::max(12, sy(16))).width + sx(48);
        const Rect stPill{leftX, modal.y + padY + sy(76), stPillW, sy(34)};
        canvas.FillRoundedRect(stPill, stPill.h / 2, StoreBadgeBg(st.qrModalItem.store));
        canvas.DrawRoundedRectOutline(stPill, stPill.h / 2, 1, theme::kBorderStrong);
        DrawStoreLogo(canvas, Rect{stPill.x + sx(12), stPill.y + (stPill.h - sy(18)) / 2, sy(18), sy(18)},
                      ParseStoreLogo(st.qrModalItem.store), theme::kTextPrimary);
        font.DrawText(canvas, stPill.x + sx(36), stPill.y + (stPill.h - std::max(12, sy(16))) / 2,
                      storeLabel.c_str(), std::max(12, sy(16)), theme::kTextPrimary);

        const std::string desc = en
            ? ("You don't own this game in your GeForce NOW library. Scan the QR code to acquire it on " +
               storeLabel + " and sync your library to play.")
            : ("No posees este juego en tu biblioteca. Escanea el código QR para adquirirlo en " +
               storeLabel + " y sincroniza tu cuenta para jugarlo.");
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
        layout.qrCloseBtnRect = Rect{leftX, footY - btnH / 2, sx(190), btnH};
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

    // Clics en el banner destacado (flecha siguiente, puntos o boton VER DETALLES)
    if (!layout.heroNextBtnRect.empty() && layout.heroNextBtnRect.contains(x, y) && !layout.heroGameIndices.empty()) {
        st.focusZone = StoreFocusZone::Hero;
        const int n = static_cast<int>(layout.heroGameIndices.size());
        st.heroIndex = (st.heroIndex + 1) % n;
        return cmd;
    }
    for (size_t i = 0; i < layout.heroDotRects.size(); ++i) {
        if (layout.heroDotRects[i].contains(x, y)) {
            st.focusZone = StoreFocusZone::Hero;
            st.heroIndex = static_cast<int>(i);
            return cmd;
        }
    }
    if (!layout.heroPrimaryBtnRect.empty() && layout.heroPrimaryBtnRect.contains(x, y) && !layout.heroGameIndices.empty()) {
        st.focusZone = StoreFocusZone::Hero;
        return StoreActivate(st, games);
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

    for (size_t i = 0; i < layout.categoryRects.size(); ++i) {
        if (layout.categoryRects[i].contains(x, y)) {
            st.activeCategory = static_cast<StoreCategory>(i);
            st.categoryCursor = static_cast<int>(i);
            st.selectedIndex = 0;
            st.scrollRow = 0;
            st.heroIndex = 0;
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
