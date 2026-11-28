/* SPDX-License-Identifier: GPL-3.0-only */
#include "ui_settings_view.hpp"

#include <algorithm>
#include <cstdio>

namespace p4n::ui {

namespace {

const char* SettingItemTitle(SettingItemId id, int language) {
    const bool en = (language == 1);
    switch (id) {
    case SettingItemId::Resolution:     return en ? "Stream Resolution" : "Resolución del stream";
    case SettingItemId::Fps:            return en ? "Streaming Frame Rate" : "FPS de transmisión";
    case SettingItemId::Bitrate:        return en ? "Bitrate Limit" : "Límite de bitrate";
    case SettingItemId::ImageQuality:   return en ? "Image Quality Mode" : "Modo de calidad de imagen";
    case SettingItemId::Decoder:        return en ? "Video Decoder" : "Decodificador de vídeo";
    case SettingItemId::Sharpness:      return en ? "Sharpness Boost" : "Realce de nitidez";
    case SettingItemId::UiLanguage:     return en ? "Interface Language" : "Idioma de la interfaz";
    case SettingItemId::GameLanguage:   return en ? "In-Game Language" : "Idioma dentro del juego";
    case SettingItemId::AudioBufferMs:  return en ? "Audio Buffer" : "Buffer de audio";
    case SettingItemId::Region:         return en ? "GeForce NOW Server Region" : "Región de GeForce NOW";
    case SettingItemId::SpeedTest:      return en ? "Internet Speed Test" : "Prueba de velocidad de internet";
    case SettingItemId::ConnectionTest: return en ? "Service Reachability Test" : "Prueba de conexión al servicio";
    case SettingItemId::InputDevice:    return en ? "Input Device" : "Dispositivo de entrada";
    case SettingItemId::RememberLogin:  return en ? "Keep Me Signed In" : "Mantener sesión iniciada";
    case SettingItemId::AccountLogin:   return en ? "GeForce NOW Account" : "Cuenta de GeForce NOW";
    case SettingItemId::ControllerTest: return en ? "DualShock 4 Tester" : "Probador de mando DualShock 4";
    case SettingItemId::BetaNotice:     return en ? "Beta Version Notice" : "Aviso de versión beta";
    case SettingItemId::AboutApp:       return en ? "About Play 4 Now" : "Información de Play 4 Now";
    default: return "";
    }
}

const char* SettingItemDescription(SettingItemId id, int language) {
    const bool en = (language == 1);
    switch (id) {
    case SettingItemId::Resolution:
        return en ? "Native 1080p uses Videodec2 HW + 3-stripe SSE2 + direct VideoOut."
                  : "1080p nativo usa Videodec2 HW + SSE2 de 3 franjas + VideoOut directo.";
    case SettingItemId::Fps:
        return en ? "60 FPS for maximum smoothness, or 30 FPS for extra stability."
                  : "60 FPS para máxima fluidez o 30 FPS si prefieres mayor margen.";
    case SettingItemId::Bitrate:
        return en ? "Safe 25–35 Mbps window tuned for GeForce NOW congestion control."
                  : "Ventana segura 25–35 Mbps ajustada al control de congestión de GFN.";
    case SettingItemId::ImageQuality:
        return en ? "Original prioritizes sharpness; Adaptive balances motion and packet loss."
                  : "Original prioriza nitidez; Adaptive equilibra movimiento y pérdida de red.";
    case SettingItemId::Decoder:
        return en ? "Auto selects PS4 hardware Videodec2 and falls back to FFmpeg if needed."
                  : "Auto elige Videodec2 por hardware de PS4 con respaldo automático a FFmpeg.";
    case SettingItemId::Sharpness:
        return en ? "Subtle luma boost when the stream drops below native display resolution."
                  : "Realce de luminancia cuando el servidor reduce la resolución dinámica.";
    case SettingItemId::UiLanguage:
        return en ? "Changes all menus, tabs and hints between Spanish and English."
                  : "Cambia todos los menús, pestañas y ayudas entre Español e Inglés.";
    case SettingItemId::GameLanguage:
        return en ? "Requested language for cloud games that support regional locales."
                  : "Idioma solicitado a GeForce NOW para los juegos compatibles.";
    case SettingItemId::AudioBufferMs:
        return en ? "Lower reduces latency (20 ms); higher absorbs Wi-Fi jitter (up to 80 ms)."
                  : "Menor valor reduce latencia (20 ms); mayor valor absorbe cortes (hasta 80 ms).";
    case SettingItemId::Region:
        return en ? "Press X to open the server picker and measure live RTT to NVIDIA regions."
                  : "Pulsa X para abrir el selector y medir la latencia RTT de cada servidor.";
    case SettingItemId::SpeedTest:
        return en ? "Downloads a 20 MB test payload from Cloudflare to estimate throughput."
                  : "Descarga una muestra de 20 MB desde Cloudflare para estimar tu ancho de banda.";
    case SettingItemId::ConnectionTest:
        return en ? "Verifies HTTPS/TLS reachability against GeForce NOW services."
                  : "Comprueba la conectividad HTTPS/TLS frente a los servidores de GeForce NOW.";
    case SettingItemId::InputDevice:
        return en ? "Select whether streams accept DualShock 4, USB keyboard/mouse, or both."
                  : "Elige si las partidas usan DualShock 4, teclado/ratón USB o ambos a la vez.";
    case SettingItemId::RememberLogin:
        return en ? "Stores your NVIDIA tokens in an encrypted local vault on this PS4."
                  : "Guarda tu sesión de NVIDIA en una bóveda cifrada local de esta PS4.";
    case SettingItemId::AccountLogin:
        return en ? "Sign in via NVIDIA QR code, review status or sign out."
                  : "Inicia sesión con código QR de NVIDIA, consulta el estado o cierra sesión.";
    case SettingItemId::ControllerTest:
        return en ? "Inspect DualShock 4 sticks, triggers and run resting-center calibration."
                  : "Comprueba sticks, gatillos y ejecuta la calibración de reposo del mando.";
    case SettingItemId::BetaNotice:
        return en ? "Reopen the experimental beta build disclaimer."
                  : "Vuelve a leer el aviso importante de esta compilación beta.";
    case SettingItemId::AboutApp:
        return en ? "Credits, GPL-3.0 details and project QR links."
                  : "Créditos, arquitectura GPL-3.0 y enlaces QR del proyecto.";
    default: return "";
    }
}

std::string FormatSettingValue(SettingItemId id, const SettingsValues& v, bool signedIn, const std::string& userName) {
    const bool en = (v.language == 1);
    char buf[96]{};
    switch (id) {
    case SettingItemId::Resolution:
        if (v.resolution == 0) return en ? "Auto (720p)" : "Automática (720p)";
        if (v.resolution == 1) return "720p (1280x720)";
        return "1080p (1920x1080)";
    case SettingItemId::Fps:
        return (v.fps == 30) ? "30 FPS" : "60 FPS";
    case SettingItemId::Bitrate:
        if (v.networkMode == 0) {
            std::snprintf(buf, sizeof(buf), en ? "%d Mbps (Low-net cap)" : "%d Mbps (Red lenta)", v.bitrate);
            return buf;
        }
        std::snprintf(buf, sizeof(buf), "%d Mbps", v.bitrate);
        return buf;
    case SettingItemId::ImageQuality: {
        static const char* const kEs[3] = {"Original (Máx. nitidez)", "Clarity (Suavizado)", "Adaptive (Equilibrio)"};
        static const char* const kEn[3] = {"Original (Max Sharpness)", "Clarity (Balanced)", "Adaptive (Smoothness)"};
        const int q = std::clamp(v.imageQualityMode, 0, 2);
        return en ? kEn[q] : kEs[q];
    }
    case SettingItemId::Decoder:
        if (v.decoderMode == 1) return "Hardware (Videodec2)";
        if (v.decoderMode == 2) return "Software (FFmpeg)";
        return "Auto (Videodec2)";
    case SettingItemId::Sharpness: {
        static const char* const kEs[4] = {"Desactivado", "Suave", "Medio", "Alto"};
        static const char* const kEn[4] = {"Off", "Low", "Medium", "High"};
        const int s = std::clamp(v.sharpnessLevel, 0, 3);
        return en ? kEn[s] : kEs[s];
    }
    case SettingItemId::UiLanguage:
        return (v.language == 1) ? "English" : "Español";
    case SettingItemId::GameLanguage: {
        static const char* const kLangs[8] = {
            "English (US)", "Español (ES)", "Español (MX)", "Français",
            "Deutsch", "Italiano", "Português (BR)", "日本語"
        };
        return kLangs[std::clamp(v.gameLanguage, 0, 7)];
    }
    case SettingItemId::AudioBufferMs:
        std::snprintf(buf, sizeof(buf), "%d ms", std::clamp(v.audioBufferMs, 20, 80));
        return buf;
    case SettingItemId::Region:
        if (v.regionState == 1) return en ? "Measuring regions..." : "Midiendo regiones...";
        if (!v.regionLabel.empty()) return v.regionLabel;
        return en ? "Automatic (NVIDIA)" : "Automática (NVIDIA)";
    case SettingItemId::SpeedTest:
        if (v.speedTestState == 1) return en ? "Measuring..." : "Midiendo...";
        if (v.speedTestState == 2) {
            std::snprintf(buf, sizeof(buf), "%d.%d Mbps", v.speedTestMbps10 / 10, v.speedTestMbps10 % 10);
            return buf;
        }
        if (v.speedTestState == 3) {
            if (v.speedTestHttpStatus > 0) {
                std::snprintf(buf, sizeof(buf), "HTTP %d", v.speedTestHttpStatus);
                return buf;
            }
            return en ? "Failed — Press X" : "Error — Pulsa X";
        }
        return en ? "Run Test [X]" : "Medir ahora [X]";
    case SettingItemId::ConnectionTest:
        return en ? "Open Diagnostic [X]" : "Abrir prueba [X]";
    case SettingItemId::InputDevice:
        if (v.inputDevice == 0) return en ? "Controller Only" : "Solo mando";
        if (v.inputDevice == 1) return en ? "Keyboard & Mouse" : "Teclado y ratón";
        return en ? "Controller + KB/Mouse" : "Mando + Teclado/Ratón";
    case SettingItemId::RememberLogin:
        return v.rememberLogin ? (en ? "Enabled" : "Activado") : (en ? "Disabled" : "Desactivado");
    case SettingItemId::AccountLogin:
        if (signedIn) return !userName.empty() ? userName : (en ? "Connected" : "Conectado");
        return en ? "Sign In (QR) [X]" : "Iniciar sesión [X]";
    case SettingItemId::ControllerTest:
        return en ? "Open Tester [X]" : "Abrir probador [X]";
    case SettingItemId::BetaNotice:
        return en ? "Read Notice [X]" : "Ver aviso [X]";
    case SettingItemId::AboutApp:
        return en ? "Open Info [X]" : "Ver información [X]";
    default:
        return "";
    }
}

NavIcon BlockIcon(SettingsBlock b) {
    switch (b) {
    case SettingsBlock::Video:           return NavIcon::Play;
    case SettingsBlock::AudioLang:       return NavIcon::Settings;
    case SettingsBlock::Network:         return NavIcon::Check;
    case SettingsBlock::ControlsAccount: return NavIcon::Profile;
    default:                             return NavIcon::Settings;
    }
}

}  // namespace

const char* SettingsBlockLabel(SettingsBlock block, int language) {
    static const char* const kEs[4] = {
        "Vídeo y rendimiento", "Audio e idioma", "Red y región", "Controles y cuenta"
    };
    static const char* const kEn[4] = {
        "Video & Performance", "Audio & Language", "Network & Region", "Controls & Account"
    };
    const int idx = std::clamp(static_cast<int>(block), 0, static_cast<int>(SettingsBlock::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

const char* SettingsBlockSubtitle(SettingsBlock block, int language) {
    static const char* const kEs[4] = {
        "Resolución, FPS, bitrate y decodificador",
        "Idioma de menús, juegos y buffer de audio",
        "Servidores NVIDIA, RTT y velocidad",
        "DualShock 4, sesión guardada e info"
    };
    static const char* const kEn[4] = {
        "Resolution, FPS, bitrate & decoder",
        "Interface, game locale & audio buffer",
        "NVIDIA servers, RTT & speed test",
        "DualShock 4, saved login & app info"
    };
    const int idx = std::clamp(static_cast<int>(block), 0, static_cast<int>(SettingsBlock::Count) - 1);
    return (language == 1) ? kEn[idx] : kEs[idx];
}

std::vector<SettingItemId> BuildSettingsBlockItems(SettingsBlock block) {
    switch (block) {
    case SettingsBlock::Video:
        return {
            SettingItemId::Resolution,
            SettingItemId::Fps,
            SettingItemId::Bitrate,
            SettingItemId::ImageQuality,
            SettingItemId::Decoder,
            SettingItemId::Sharpness,
        };
    case SettingsBlock::AudioLang:
        return {
            SettingItemId::UiLanguage,
            SettingItemId::GameLanguage,
            SettingItemId::AudioBufferMs,
        };
    case SettingsBlock::Network:
        return {
            SettingItemId::Region,
            SettingItemId::SpeedTest,
            SettingItemId::ConnectionTest,
        };
    case SettingsBlock::ControlsAccount:
        return {
            SettingItemId::InputDevice,
            SettingItemId::RememberLogin,
            SettingItemId::AccountLogin,
            SettingItemId::ControllerTest,
            SettingItemId::BetaNotice,
            SettingItemId::AboutApp,
        };
    default:
        return {};
    }
}

bool SettingItemIsAdjustable(SettingItemId id) {
    switch (id) {
    case SettingItemId::Resolution:
    case SettingItemId::Fps:
    case SettingItemId::Bitrate:
    case SettingItemId::ImageQuality:
    case SettingItemId::Decoder:
    case SettingItemId::Sharpness:
    case SettingItemId::UiLanguage:
    case SettingItemId::GameLanguage:
    case SettingItemId::AudioBufferMs:
    case SettingItemId::InputDevice:
    case SettingItemId::RememberLogin:
        return true;
    default:
        return false;
    }
}

std::string FormatRegionPingText(int pingMs, int language) {
    if (pingMs > 0 && pingMs <= 9999) {
        char b[32];
        std::snprintf(b, sizeof(b), "%d ms", pingMs);
        return b;
    }
    return (language == 1) ? "-- ms" : "-- ms";
}

void ClampSettingsState(SettingsViewState& st, int regionCount) {
    st.topBarSelection = std::clamp(st.topBarSelection, 0, 4);
    const int blkIdx = std::clamp(static_cast<int>(st.activeBlock), 0, static_cast<int>(SettingsBlock::Count) - 1);
    st.activeBlock = static_cast<SettingsBlock>(blkIdx);

    const auto items = BuildSettingsBlockItems(st.activeBlock);
    st.selectedItem = items.empty() ? 0 : std::clamp(st.selectedItem, 0, static_cast<int>(items.size()) - 1);

    const auto actions = BuildProfileMenuActions(st.signedIn);
    st.profileSelection = actions.empty() ? 0 : std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);

    const int totalRegionRows = 1 + std::max(0, regionCount);
    st.regionSelection = std::clamp(st.regionSelection, 0, totalRegionRows - 1);
    const int maxScroll = std::max(0, totalRegionRows - kSettingsVisibleRegionRows);
    st.regionScroll = std::clamp(st.regionScroll, 0, maxScroll);
    if (st.regionSelection < st.regionScroll) st.regionScroll = st.regionSelection;
    else if (st.regionSelection >= st.regionScroll + kSettingsVisibleRegionRows) {
        st.regionScroll = st.regionSelection - kSettingsVisibleRegionRows + 1;
    }
}

void SettingsToggleProfileMenu(SettingsViewState& st) {
    if (st.regionPickerOpen) st.regionPickerOpen = false;
    st.profileMenuOpen = !st.profileMenuOpen;
    if (st.profileMenuOpen) {
        st.focusZone = SettingsFocusZone::ProfileMenu;
        st.profileSelection = 0;
    } else {
        st.focusZone = SettingsFocusZone::Items;
    }
}

void SettingsOpenRegionPicker(SettingsViewState& st,
                              const std::string& currentRegionUrl,
                              const std::vector<SettingsRegionEntry>& regions) {
    st.profileMenuOpen = false;
    st.regionPickerOpen = true;
    st.focusZone = SettingsFocusZone::RegionPicker;
    st.regionSelection = 0;
    if (!currentRegionUrl.empty() && currentRegionUrl != "Auto") {
        for (size_t i = 0; i < regions.size(); ++i) {
            if (regions[i].url == currentRegionUrl) {
                st.regionSelection = static_cast<int>(i) + 1;
                break;
            }
        }
    }
    ClampSettingsState(st, static_cast<int>(regions.size()));
}

SettingsCommand SettingsMoveVertical(SettingsViewState& st, int regionCount, int dir) {
    SettingsCommand cmd{};
    if (dir == 0) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.regionPickerOpen) {
        const int total = 1 + std::max(0, regionCount);
        st.regionSelection = (st.regionSelection + step + total) % total;
        ClampSettingsState(st, regionCount);
        return cmd;
    }

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int n = static_cast<int>(actions.size());
            st.profileSelection = (st.profileSelection + step + n) % n;
        }
        return cmd;
    }

    if (st.focusZone == SettingsFocusZone::TopBar) {
        if (step > 0) {
            st.focusZone = SettingsFocusZone::Items;
            st.selectedItem = 0;
        }
        return cmd;
    }

    if (st.focusZone == SettingsFocusZone::Blocks) {
        const int nBlocks = static_cast<int>(SettingsBlock::Count);
        const int cur = static_cast<int>(st.activeBlock);
        if (step < 0 && cur == 0) {
            st.focusZone = SettingsFocusZone::TopBar;
            st.topBarSelection = static_cast<int>(UiTab::Settings);
            return cmd;
        }
        const int next = std::clamp(cur + step, 0, nBlocks - 1);
        st.activeBlock = static_cast<SettingsBlock>(next);
        st.selectedItem = 0;
        return cmd;
    }

    // Items zone
    const auto items = BuildSettingsBlockItems(st.activeBlock);
    if (items.empty()) return cmd;
    const int n = static_cast<int>(items.size());
    if (step < 0 && st.selectedItem == 0) {
        st.focusZone = SettingsFocusZone::TopBar;
        st.topBarSelection = static_cast<int>(UiTab::Settings);
        return cmd;
    }
    st.selectedItem = std::clamp(st.selectedItem + step, 0, n - 1);
    return cmd;
}

SettingsCommand SettingsMoveHorizontal(SettingsViewState& st, int dir) {
    SettingsCommand cmd{};
    if (dir == 0 || st.profileMenuOpen || st.regionPickerOpen) return cmd;
    const int step = (dir > 0) ? 1 : -1;

    if (st.focusZone == SettingsFocusZone::TopBar) {
        st.topBarSelection = (st.topBarSelection + step + 5) % 5;
        return cmd;
    }

    if (st.focusZone == SettingsFocusZone::Blocks) {
        if (step > 0) {
            st.focusZone = SettingsFocusZone::Items;
            st.selectedItem = 0;
        }
        return cmd;
    }

    // Items zone: si el ajuste es modificable con ◀▶ lo ajusta; si no, ◀ salta a la barra de bloques.
    const auto items = BuildSettingsBlockItems(st.activeBlock);
    if (!items.empty()) {
        const SettingItemId id = items[static_cast<size_t>(std::clamp(st.selectedItem, 0, static_cast<int>(items.size()) - 1))];
        if (SettingItemIsAdjustable(id)) {
            cmd.kind = SettingsCommandKind::AdjustItem;
            cmd.item = id;
            cmd.direction = step;
            return cmd;
        }
        if (step < 0) {
            st.focusZone = SettingsFocusZone::Blocks;
        }
    }
    return cmd;
}

SettingsCommand SettingsActivate(SettingsViewState& st, int regionCount) {
    SettingsCommand cmd{};

    if (st.regionPickerOpen) {
        ClampSettingsState(st, regionCount);
        st.regionPickerOpen = false;
        st.focusZone = SettingsFocusZone::Items;
        cmd.kind = SettingsCommandKind::CommitRegion;
        cmd.regionIndex = st.regionSelection;
        return cmd;
    }

    if (st.profileMenuOpen) {
        const auto actions = BuildProfileMenuActions(st.signedIn);
        if (!actions.empty()) {
            const int idx = std::clamp(st.profileSelection, 0, static_cast<int>(actions.size()) - 1);
            st.profileMenuOpen = false;
            st.focusZone = SettingsFocusZone::Items;
            cmd.kind = SettingsCommandKind::ProfileMenuAction;
            cmd.profileAction = actions[static_cast<size_t>(idx)];
        }
        return cmd;
    }

    if (st.focusZone == SettingsFocusZone::TopBar) {
        if (st.topBarSelection == static_cast<int>(UiTab::Profile)) {
            SettingsToggleProfileMenu(st);
            return cmd;
        }
        cmd.kind = SettingsCommandKind::OpenTab;
        cmd.tab = static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 3));
        if (cmd.tab == UiTab::Settings) {
            st.focusZone = SettingsFocusZone::Items;
            cmd.kind = SettingsCommandKind::None;
        }
        return cmd;
    }

    if (st.focusZone == SettingsFocusZone::Blocks) {
        st.focusZone = SettingsFocusZone::Items;
        st.selectedItem = 0;
        return cmd;
    }

    const auto items = BuildSettingsBlockItems(st.activeBlock);
    if (items.empty()) return cmd;
    const SettingItemId id = items[static_cast<size_t>(std::clamp(st.selectedItem, 0, static_cast<int>(items.size()) - 1))];

    if (SettingItemIsAdjustable(id)) {
        cmd.kind = SettingsCommandKind::AdjustItem;
        cmd.item = id;
        cmd.direction = 1;
        return cmd;
    }
    switch (id) {
    case SettingItemId::Region:         cmd.kind = SettingsCommandKind::OpenRegionPicker; break;
    case SettingItemId::SpeedTest:      cmd.kind = SettingsCommandKind::StartSpeedTest; break;
    case SettingItemId::ConnectionTest: cmd.kind = SettingsCommandKind::OpenConnectionTest; break;
    case SettingItemId::AccountLogin:   cmd.kind = SettingsCommandKind::OpenAccountLogin; break;
    case SettingItemId::ControllerTest: cmd.kind = SettingsCommandKind::OpenControllerTest; break;
    case SettingItemId::BetaNotice:     cmd.kind = SettingsCommandKind::OpenBetaNotice; break;
    case SettingItemId::AboutApp:       cmd.kind = SettingsCommandKind::OpenAbout; break;
    default: break;
    }
    return cmd;
}

SettingsCommand SettingsCancel(SettingsViewState& st) {
    SettingsCommand cmd{};
    if (st.regionPickerOpen) {
        st.regionPickerOpen = false;
        st.focusZone = SettingsFocusZone::Items;
        return cmd;
    }
    if (st.profileMenuOpen) {
        st.profileMenuOpen = false;
        st.focusZone = SettingsFocusZone::Items;
        return cmd;
    }
    if (st.focusZone == SettingsFocusZone::Items) {
        st.focusZone = SettingsFocusZone::Blocks;
        return cmd;
    }
    if (st.focusZone == SettingsFocusZone::TopBar) {
        st.focusZone = SettingsFocusZone::Blocks;
        return cmd;
    }
    cmd.kind = SettingsCommandKind::DiscardAndLeave;
    return cmd;
}

SettingsLayout DrawSettingsView(Canvas& canvas,
                                const FontRenderer& font,
                                const SettingsViewState& st,
                                const SettingsValues& vals,
                                const std::vector<SettingsRegionEntry>& regions,
                                const RgbaImage* brandLogo,
                                uint32_t nowMs) {
    SettingsLayout layout{};
    const int W = canvas.Width();
    const int H = canvas.Height();
    const auto sx = [W](int v) { return theme::ScaleX(v, W); };
    const auto sy = [H](int v) { return theme::ScaleY(v, H); };
    const bool en = (st.language == 1);

    canvas.FillCachedMatteBackground(theme::kBgBase, Rgba{8, 11, 14, 255});

    // 1. Barra superior unificada
    TopBarState tb{};
    tb.activeTab = (st.focusZone == SettingsFocusZone::TopBar)
                       ? static_cast<UiTab>(std::clamp(st.topBarSelection, 0, 4))
                       : UiTab::Settings;
    tb.topBarFocused = (st.focusZone == SettingsFocusZone::TopBar);
    tb.profileMenuOpen = st.profileMenuOpen;
    tb.signedIn = st.signedIn;
    tb.hasRecoverableSession = st.hasRecoverableSession;
    tb.language = st.language;
    tb.userName = st.userName;
    layout.topBar = DrawTopBar(canvas, font, tb, brandLogo);

    const int marginX = sx(theme::kMarginX);
    const int footerH = sy(theme::kFooterHeight);
    layout.footerRect = Rect{0, H - footerH, W, footerH};

    const int bodyTop = layout.topBar.barRect.bottom() + sy(24);
    const int bodyH = layout.footerRect.y - bodyTop - sy(22);
    const int sidebarW = sx(440);
    const int gapX = sx(28);
    const int contentW = W - marginX * 2 - sidebarW - gapX;

    layout.sidebarRect = Rect{marginX, bodyTop, sidebarW, bodyH};
    layout.contentRect = Rect{marginX + sidebarW + gapX, bodyTop, contentW, bodyH};

    // 2. Panel lateral izquierdo: 4 bloques temáticos + estado/botón Guardar
    const int panelRad = std::max(10, sy(16));
    canvas.FillRoundedRect(layout.sidebarRect, panelRad, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.sidebarRect, panelRad, 1, theme::kBorderSubtle);

    const int sidePadX = sx(22);
    const int sideTitleY = layout.sidebarRect.y + sy(22);
    canvas.FillRoundedRect(Rect{layout.sidebarRect.x + sidePadX, sideTitleY + sy(4), std::max(4, sx(5)), sy(26)}, 2, theme::kLime);
    font.DrawText(canvas, layout.sidebarRect.x + sidePadX + sx(16), sideTitleY,
                  en ? "Settings" : "Configuración", std::max(20, sy(30)), theme::kTextPrimary);
    font.DrawTextEllipsis(canvas, layout.sidebarRect.x + sidePadX, sideTitleY + sy(40),
                          sidebarW - sidePadX * 2,
                          en ? "Select a section to adjust stream, audio or network."
                             : "Elige un bloque para ajustar vídeo, audio, red o cuenta.",
                          std::max(12, sy(15)), theme::kTextMuted);

    const int blockStartY = sideTitleY + sy(78);
    const int blockH = sy(94);
    const int blockGap = sy(14);
    const int blockRad = std::max(8, sy(12));
    const int blkTitlePx = std::max(15, sy(20));
    const int blkSubPx = std::max(11, sy(14));
    const int blkIconS = std::max(18, sy(24));

    for (int i = 0; i < static_cast<int>(SettingsBlock::Count); ++i) {
        const auto blk = static_cast<SettingsBlock>(i);
        const Rect br{layout.sidebarRect.x + sidePadX,
                      blockStartY + i * (blockH + blockGap),
                      sidebarW - sidePadX * 2,
                      blockH};
        layout.blockRects[static_cast<size_t>(i)] = br;

        const bool isActive = (st.activeBlock == blk);
        const bool isFocused = (st.focusZone == SettingsFocusZone::Blocks && isActive &&
                                !st.profileMenuOpen && !st.regionPickerOpen);
        if (isFocused) {
            canvas.DrawRoundedGlow(br, blockRad, std::max(4, sx(7)), theme::kLimeGlow);
            canvas.FillRoundedRect(br, blockRad, theme::kLimeSoftFill);
            canvas.DrawRoundedRectOutline(br, blockRad, 2, theme::kLime);
        } else if (isActive) {
            canvas.FillRoundedRect(br, blockRad, theme::kSurfaceElevated);
            canvas.DrawRoundedRectOutline(br, blockRad, 1, theme::kLime);
        } else {
            canvas.FillRoundedRect(br, blockRad, Rgba{17, 22, 28, 255});
            canvas.DrawRoundedRectOutline(br, blockRad, 1, theme::kBorderSubtle);
        }

        if (isActive) {
            canvas.FillRoundedRect(Rect{br.x + sx(4), br.y + sy(14), std::max(4, sx(5)), br.h - sy(28)},
                                   3, theme::kLime);
        }

        const int icX = br.x + sx(20);
        const int icY = br.y + (br.h - blkIconS) / 2;
        DrawNavIcon(canvas, Rect{icX, icY, blkIconS, blkIconS}, BlockIcon(blk),
                    isActive ? theme::kLime : theme::kTextMuted);

        const int tx = icX + blkIconS + sx(16);
        const int tw = br.right() - tx - sx(16);
        font.DrawTextEllipsis(canvas, tx, br.y + sy(18), tw,
                              SettingsBlockLabel(blk, st.language), blkTitlePx,
                              isActive ? theme::kTextPrimary : theme::kTextSecondary);
        font.DrawTextEllipsis(canvas, tx, br.y + sy(50), tw,
                              SettingsBlockSubtitle(blk, st.language), blkSubPx,
                              isActive ? theme::kTextSecondary : theme::kTextMuted);
    }

    // Tarjeta de estado / botón Guardar cambios al pie de la barra lateral
    const int saveH = sy(64);
    layout.saveBtnRect = Rect{layout.sidebarRect.x + sidePadX,
                              layout.sidebarRect.bottom() - saveH - sy(20),
                              sidebarW - sidePadX * 2,
                              saveH};
    const int saveRad = std::max(10, sy(14));
    if (vals.saveResult < 0) {
        canvas.FillRoundedRect(layout.saveBtnRect, saveRad, Rgba{56, 22, 24, 255});
        canvas.DrawRoundedRectOutline(layout.saveBtnRect, saveRad, 2, theme::kDanger);
    } else if (vals.hasUnsavedChanges) {
        canvas.FillRoundedRect(layout.saveBtnRect, saveRad, theme::kLime);
        canvas.DrawRoundedRectOutline(layout.saveBtnRect, saveRad, 2, theme::kLimeBright);
    } else if (vals.saveResult > 0) {
        canvas.FillRoundedRect(layout.saveBtnRect, saveRad, Rgba{22, 48, 22, 255});
        canvas.DrawRoundedRectOutline(layout.saveBtnRect, saveRad, 1, theme::kOnline);
    } else {
        canvas.FillRoundedRect(layout.saveBtnRect, saveRad, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(layout.saveBtnRect, saveRad, 1, theme::kBorderStrong);
    }
    const char* saveTxt = (vals.saveResult < 0)
                              ? (en ? "Save Failed — Press □" : "Error al guardar — Pulsa □")
                              : (vals.hasUnsavedChanges
                                     ? (en ? "[□] Save Changes" : "[□] Guardar cambios")
                                     : (vals.saveResult > 0
                                            ? (en ? "Settings Saved" : "Configuración guardada")
                                            : (en ? "[□] Save Settings" : "[□] Guardar ajustes")));
    const Rgba saveFg = vals.hasUnsavedChanges ? theme::kTextOnLime
                                               : (vals.saveResult < 0 ? theme::kDanger
                                                                      : (vals.saveResult > 0 ? theme::kOnline : theme::kTextPrimary));
    const int savePx = std::max(14, sy(19));
    font.DrawText(canvas, layout.saveBtnRect.x + layout.saveBtnRect.w / 2,
                  layout.saveBtnRect.y + (saveH - savePx) / 2,
                  saveTxt, savePx, saveFg, TextAlign::Center);

    // 3. Panel derecho: cabecera del bloque + tarjetas de ajuste
    canvas.FillRoundedRect(layout.contentRect, panelRad, theme::kSurface);
    canvas.DrawRoundedRectOutline(layout.contentRect, panelRad, 1, theme::kBorderSubtle);

    const int cPadX = sx(32);
    const int hdrY = layout.contentRect.y + sy(24);
    font.DrawText(canvas, layout.contentRect.x + cPadX, hdrY,
                  SettingsBlockLabel(st.activeBlock, st.language),
                  std::max(22, sy(32)), theme::kTextPrimary);
    font.DrawTextEllipsis(canvas, layout.contentRect.x + cPadX, hdrY + sy(42),
                          layout.contentRect.w - cPadX * 2,
                          SettingsBlockSubtitle(st.activeBlock, st.language),
                          std::max(13, sy(17)), theme::kTextSecondary);

    // Resumen de perfil activo a la derecha de la cabecera del bloque
    char profileChip[96];
    const char* resShort = (vals.resolution == 2) ? "1080p" : "720p";
    std::snprintf(profileChip, sizeof(profileChip), "%s • %d FPS • %d Mbps", resShort, vals.fps, vals.bitrate);
    const int chipPx = std::max(12, sy(15));
    const int chipW = font.MeasureText(profileChip, chipPx).width + sx(24);
    const int chipH = sy(32);
    const Rect chipR{layout.contentRect.right() - cPadX - chipW, hdrY + sy(6), chipW, chipH};
    canvas.FillRoundedRect(chipR, chipH / 2, theme::kLimeSoftFill);
    canvas.DrawRoundedRectOutline(chipR, chipH / 2, 1, theme::kLime);
    font.DrawText(canvas, chipR.x + chipR.w / 2, chipR.y + (chipH - chipPx) / 2,
                  profileChip, chipPx, theme::kLime, TextAlign::Center);

    const int divY = hdrY + sy(78);
    canvas.FillRect(Rect{layout.contentRect.x + cPadX, divY, layout.contentRect.w - cPadX * 2, 1}, theme::kDivider);

    const auto items = BuildSettingsBlockItems(st.activeBlock);
    layout.itemIds = items;
    layout.itemRects.resize(items.size());

    const int rowsTop = divY + sy(18);
    const int rowsAvailH = layout.contentRect.bottom() - rowsTop - sy(22);
    const int rowGap = sy(14);
    const int maxRows = std::max(1, static_cast<int>(items.size()));
    const int rowH = std::min(sy(104), std::max(sy(68), (rowsAvailH - rowGap * (maxRows - 1)) / maxRows));
    const int rowRad = std::max(8, sy(12));
    const int rowW = layout.contentRect.w - cPadX * 2;
    const int titlePx = std::max(15, sy(21));
    const int descPx = std::max(12, sy(15));
    const int valPx = std::max(14, sy(18));

    for (size_t i = 0; i < items.size(); ++i) {
        const SettingItemId id = items[i];
        const Rect rr{layout.contentRect.x + cPadX,
                      rowsTop + static_cast<int>(i) * (rowH + rowGap),
                      rowW,
                      rowH};
        layout.itemRects[i] = rr;

        const bool focused = (st.focusZone == SettingsFocusZone::Items &&
                              static_cast<int>(i) == st.selectedItem &&
                              !st.profileMenuOpen && !st.regionPickerOpen);
        if (focused) {
            canvas.DrawRoundedGlow(rr, rowRad, std::max(4, sx(7)), theme::kLimeGlow);
            canvas.FillRoundedRect(rr, rowRad, theme::kSurfaceHover);
            canvas.DrawRoundedRectOutline(rr, rowRad, 2, theme::kLime);
            canvas.FillRoundedRect(Rect{rr.x + sx(4), rr.y + sy(12), std::max(4, sx(5)), rr.h - sy(24)},
                                   3, theme::kLime);
        } else {
            canvas.FillRoundedRect(rr, rowRad, theme::kSurfaceElevated);
            canvas.DrawRoundedRectOutline(rr, rowRad, 1, theme::kBorderSubtle);
        }

        const int pillW = sx(344);
        const int pillH = std::min(sy(46), rr.h - sy(22));
        const Rect pillR{rr.right() - sx(20) - pillW, rr.y + (rr.h - pillH) / 2, pillW, pillH};

        const int labelX = rr.x + sx(24);
        const int labelMaxW = pillR.x - labelX - sx(24);
        const int titleY = rr.y + (rr.h >= sy(84) ? sy(18) : sy(12));
        font.DrawTextEllipsis(canvas, labelX, titleY, labelMaxW,
                              SettingItemTitle(id, st.language), titlePx,
                              focused ? theme::kTextPrimary : theme::kTextPrimary);
        font.DrawTextEllipsis(canvas, labelX, titleY + titlePx + sy(8), labelMaxW,
                              SettingItemDescription(id, st.language), descPx,
                              focused ? theme::kTextSecondary : theme::kTextMuted);

        const bool adjustable = SettingItemIsAdjustable(id);
        canvas.FillRoundedRect(pillR, pillH / 2, focused ? theme::kBgBase : Rgba{14, 18, 24, 255});
        canvas.DrawRoundedRectOutline(pillR, pillH / 2, 1, focused ? theme::kLime : theme::kBorderStrong);

        const std::string valStr = FormatSettingValue(id, vals, st.signedIn, st.userName);
        if (adjustable) {
            font.DrawText(canvas, pillR.x + sx(18), pillR.y + (pillH - valPx) / 2, "<", valPx,
                          focused ? theme::kLime : theme::kTextMuted, TextAlign::Center);
            font.DrawText(canvas, pillR.right() - sx(18), pillR.y + (pillH - valPx) / 2, ">", valPx,
                          focused ? theme::kLime : theme::kTextMuted, TextAlign::Center);
            font.DrawTextEllipsis(canvas, pillR.x + pillR.w / 2, pillR.y + (pillH - valPx) / 2,
                                  pillR.w - sx(56), valStr.c_str(), valPx,
                                  focused ? theme::kLimeBright : theme::kTextPrimary, TextAlign::Center);
        } else {
            font.DrawTextEllipsis(canvas, pillR.x + pillR.w / 2, pillR.y + (pillH - valPx) / 2,
                                  pillR.w - sx(28), valStr.c_str(), valPx,
                                  focused ? theme::kLime : theme::kTextSecondary, TextAlign::Center);
        }
    }

    // 4. Barra inferior de controles DualShock 4
    const FooterHint hintsEs[] = {
        {PadGlyph::Cross, "Cambiar / Abrir"},
        {PadGlyph::Square, "Guardar"},
        {PadGlyph::Circle, "Volver"},
        {PadGlyph::L1, "Pestañas"},
        {PadGlyph::Options, "Perfil"},
    };
    const FooterHint hintsEn[] = {
        {PadGlyph::Cross, "Change / Open"},
        {PadGlyph::Square, "Save"},
        {PadGlyph::Circle, "Back"},
        {PadGlyph::L1, "Tabs"},
        {PadGlyph::Options, "Profile"},
    };
    const std::string rightVer = "Play 4 Now — CONFIG v" + (st.appVersion.empty() ? std::string("1.21") : st.appVersion);
    DrawFooterHints(canvas, font, layout.footerRect, en ? hintsEn : hintsEs, 5, rightVer.c_str());

    // 5. Desplegable unificado de Perfil
    if (st.profileMenuOpen) {
        ProfileMenuState pm{};
        pm.language = st.language;
        pm.signedIn = st.signedIn;
        pm.hasRecoverableSession = st.hasRecoverableSession;
        pm.selectedIndex = st.profileSelection;
        pm.userName = st.userName;
        pm.userSubtitle = st.userSubtitle;
        pm.linkedSummary = st.linkedSummary;
        layout.profileMenu = DrawProfileDropdown(canvas, font, layout.topBar, pm);
    }

    // 6. Modal integrado de Selector de Región con RTT saneado
    if (st.regionPickerOpen) {
        canvas.FillRect(Rect{0, 0, W, H}, theme::kOverlayScrim);
        const int mw = sx(1040);
        const int mh = sy(650);
        const Rect modal{(W - mw) / 2, (H - mh) / 2, mw, mh};
        layout.regionModalRect = modal;
        const int mRad = std::max(12, sy(18));

        canvas.FillRoundedRect(Rect{modal.x + 6, modal.y + 8, mw, mh}, mRad, Rgba{0, 0, 0, 165});
        canvas.FillRoundedRect(modal, mRad, theme::kSurfaceElevated);
        canvas.DrawRoundedRectOutline(modal, mRad, 2, theme::kLime);
        canvas.FillRoundedRect(Rect{modal.x + sx(28), modal.y + sy(4), mw - sx(56), std::max(3, sy(4))}, 2, theme::kLime);

        const int mPadX = sx(34);
        const int mPadY = sy(28);
        font.DrawText(canvas, modal.x + mPadX, modal.y + mPadY,
                      en ? "SELECT GEFORCE NOW REGION" : "SELECCIONAR REGIÓN DE GEFORCE NOW",
                      std::max(18, sy(26)), theme::kTextPrimary);
        const char* statusLine =
            (vals.regionState == 1)
                ? (en ? "Querying NVIDIA servers and measuring live HTTPS connect RTT..."
                      : "Consultando servidores de NVIDIA y midiendo latencia RTT en vivo...")
                : ((vals.regionState == 3)
                       ? (en ? "Could not reach region list. Sign in or press □ to retry."
                             : "No se pudo medir la lista. Inicia sesión o pulsa □ para reintentar.")
                       : (en ? "Sorted by measured connect RTT (lower is faster)."
                             : "Ordenado por latencia RTT medida (menor es más rápido)."));
        font.DrawTextEllipsis(canvas, modal.x + mPadX, modal.y + mPadY + sy(36),
                              mw - mPadX * 2, statusLine, std::max(12, sy(16)),
                              (vals.regionState == 3) ? theme::kWarning : theme::kTextSecondary);

        // Lista desplazable de regiones (0 = Auto, 1..N = regions[i-1])
        const int totalRows = 1 + static_cast<int>(regions.size());
        const int visible = std::min(kSettingsVisibleRegionRows, totalRows);
        const int start = std::clamp(st.regionScroll, 0, std::max(0, totalRows - visible));
        const int listTop = modal.y + mPadY + sy(78);
        const int rH = sy(56);
        const int rGap = sy(8);
        const int rPx = std::max(14, sy(19));

        layout.regionRowRects.resize(static_cast<size_t>(visible));
        layout.regionRowIndices.resize(static_cast<size_t>(visible));
        for (int slot = 0; slot < visible; ++slot) {
            const int idx = start + slot;
            const Rect rr{modal.x + mPadX, listTop + slot * (rH + rGap), mw - mPadX * 2, rH};
            layout.regionRowRects[static_cast<size_t>(slot)] = rr;
            layout.regionRowIndices[static_cast<size_t>(slot)] = idx;

            const bool sel = (idx == st.regionSelection);
            const bool isCurrent = (idx == 0 && vals.streamRegion == "Auto") ||
                                   (idx > 0 && static_cast<size_t>(idx - 1) < regions.size() &&
                                    regions[static_cast<size_t>(idx - 1)].url == vals.streamRegion);

            canvas.FillRoundedRect(rr, sy(10), sel ? theme::kLimeSoftFill : theme::kSurface);
            canvas.DrawRoundedRectOutline(rr, sy(10), sel ? 2 : 1,
                                          sel ? theme::kLime : (isCurrent ? theme::kBorderStrong : theme::kBorderSubtle));
            if (sel) {
                canvas.FillRoundedRect(Rect{rr.x + sx(4), rr.y + sy(10), std::max(3, sx(4)), rr.h - sy(20)}, 2, theme::kLime);
            }

            if (idx == 0) {
                font.DrawText(canvas, rr.x + sx(22), rr.y + (rH - rPx) / 2,
                              en ? "Automatic  (NVIDIA picks best server)" : "Automática  (NVIDIA elige el mejor servidor)",
                              rPx, sel ? theme::kTextPrimary : theme::kTextSecondary);
                font.DrawText(canvas, rr.right() - sx(22), rr.y + (rH - rPx) / 2,
                              "AUTO", std::max(12, sy(16)), theme::kLime, TextAlign::Right);
            } else {
                const auto& reg = regions[static_cast<size_t>(idx - 1)];
                font.DrawTextEllipsis(canvas, rr.x + sx(22), rr.y + (rH - rPx) / 2,
                                      rr.w - sx(200), reg.name.c_str(), rPx,
                                      sel ? theme::kTextPrimary : theme::kTextSecondary);
                const std::string pingTxt = FormatRegionPingText(reg.pingMs, st.language);
                const Rgba pingCol = (reg.pingMs > 0 && reg.pingMs < 65)
                                         ? theme::kOnline
                                         : ((reg.pingMs >= 65 && reg.pingMs < 130)
                                                ? theme::kWarning
                                                : ((reg.pingMs >= 130 && reg.pingMs <= 9999)
                                                       ? theme::kDanger
                                                       : theme::kTextMuted));
                const int pW = font.MeasureText(pingTxt.c_str(), std::max(12, sy(16))).width + sx(24);
                const int pH = sy(32);
                const Rect pR{rr.right() - sx(18) - pW, rr.y + (rH - pH) / 2, pW, pH};
                canvas.FillRoundedRect(pR, pH / 2, Rgba{14, 18, 24, 255});
                canvas.DrawRoundedRectOutline(pR, pH / 2, 1, pingCol);
                font.DrawText(canvas, pR.x + pR.w / 2, pR.y + (pH - std::max(12, sy(16))) / 2,
                              pingTxt.c_str(), std::max(12, sy(16)), pingCol, TextAlign::Center);
            }
        }

        // Barra animada mientras mide regiones
        if (vals.regionState == 1) {
            const int barY = modal.bottom() - sy(92);
            const int barH = std::max(5, sy(7));
            const Rect track{modal.x + mPadX, barY, mw - mPadX * 2, barH};
            canvas.FillRoundedRect(track, barH / 2, theme::kSurface);
            const int segW = std::max(sx(120), track.w / 4);
            const int travel = std::max(1, track.w - segW);
            const int phase = static_cast<int>((nowMs / 4u) % static_cast<uint32_t>(2 * travel));
            const int segX = track.x + (phase <= travel ? phase : 2 * travel - phase);
            canvas.FillRoundedRect(Rect{segX, barY, segW, barH}, barH / 2, theme::kLime);
        }

        // Botones del pie del modal
        const int btnY = modal.bottom() - sy(64);
        const int btnH = sy(42);
        const int btnPx = std::max(13, sy(17));
        layout.regionRetryBtnRect = Rect{modal.x + mPadX, btnY, sx(236), btnH};
        canvas.FillRoundedRect(layout.regionRetryBtnRect, btnH / 2, theme::kSurface);
        canvas.DrawRoundedRectOutline(layout.regionRetryBtnRect, btnH / 2, 1, theme::kBorderStrong);
        font.DrawText(canvas, layout.regionRetryBtnRect.x + layout.regionRetryBtnRect.w / 2,
                      btnY + (btnH - btnPx) / 2,
                      en ? "[□] Measure Again" : "[□] Medir de nuevo", btnPx, theme::kTextPrimary, TextAlign::Center);

        layout.regionCloseBtnRect = Rect{modal.right() - mPadX - sx(196), btnY, sx(196), btnH};
        canvas.FillRoundedRect(layout.regionCloseBtnRect, btnH / 2, theme::kLime);
        font.DrawText(canvas, layout.regionCloseBtnRect.x + layout.regionCloseBtnRect.w / 2,
                      btnY + (btnH - btnPx) / 2,
                      en ? "[X] Apply  |  [O]" : "[X] Aplicar  |  [O]", btnPx, theme::kTextOnLime, TextAlign::Center);
    }

    return layout;
}

SettingsCommand SettingsHandleClick(SettingsViewState& st,
                                    const SettingsLayout& layout,
                                    int regionCount,
                                    int x, int y) {
    SettingsCommand cmd{};

    if (st.regionPickerOpen) {
        if (layout.regionRetryBtnRect.contains(x, y)) {
            cmd.kind = SettingsCommandKind::RetryRegionFetch;
            return cmd;
        }
        for (size_t i = 0; i < layout.regionRowRects.size() && i < layout.regionRowIndices.size(); ++i) {
            if (layout.regionRowRects[i].contains(x, y)) {
                st.regionSelection = layout.regionRowIndices[i];
                st.regionPickerOpen = false;
                st.focusZone = SettingsFocusZone::Items;
                cmd.kind = SettingsCommandKind::CommitRegion;
                cmd.regionIndex = st.regionSelection;
                return cmd;
            }
        }
        if (layout.regionCloseBtnRect.contains(x, y) || !layout.regionModalRect.contains(x, y)) {
            st.regionPickerOpen = false;
            st.focusZone = SettingsFocusZone::Items;
        }
        return cmd;
    }

    if (st.profileMenuOpen) {
        const int hit = HitTestProfileDropdown(layout.profileMenu, x, y);
        if (hit >= 0) {
            st.profileSelection = hit;
            st.profileMenuOpen = false;
            st.focusZone = SettingsFocusZone::Items;
            cmd.kind = SettingsCommandKind::ProfileMenuAction;
            cmd.profileAction = layout.profileMenu.itemActions[static_cast<size_t>(hit)];
            return cmd;
        }
        st.profileMenuOpen = false;
        st.focusZone = SettingsFocusZone::Items;
        return cmd;
    }

    const int topHit = HitTestTopBar(layout.topBar, x, y);
    if (topHit >= 0) {
        st.topBarSelection = topHit;
        if (topHit == static_cast<int>(UiTab::Profile)) {
            SettingsToggleProfileMenu(st);
            return cmd;
        }
        if (topHit != static_cast<int>(UiTab::Settings)) {
            cmd.kind = SettingsCommandKind::OpenTab;
            cmd.tab = static_cast<UiTab>(topHit);
        }
        return cmd;
    }

    if (layout.saveBtnRect.contains(x, y)) {
        cmd.kind = SettingsCommandKind::SaveSettings;
        return cmd;
    }

    for (size_t i = 0; i < layout.blockRects.size(); ++i) {
        if (layout.blockRects[i].contains(x, y)) {
            st.activeBlock = static_cast<SettingsBlock>(i);
            st.selectedItem = 0;
            st.focusZone = SettingsFocusZone::Items;
            return cmd;
        }
    }

    for (size_t i = 0; i < layout.itemRects.size() && i < layout.itemIds.size(); ++i) {
        if (layout.itemRects[i].contains(x, y)) {
            st.focusZone = SettingsFocusZone::Items;
            st.selectedItem = static_cast<int>(i);
            const SettingItemId id = layout.itemIds[i];
            if (SettingItemIsAdjustable(id)) {
                const int mid = layout.itemRects[i].right() - (layout.itemRects[i].w / 4);
                cmd.kind = SettingsCommandKind::AdjustItem;
                cmd.item = id;
                cmd.direction = (x < mid) ? -1 : 1;
                return cmd;
            }
            return SettingsActivate(st, regionCount);
        }
    }

    return cmd;
}

}  // namespace p4n::ui
