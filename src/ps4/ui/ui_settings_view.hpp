/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Vista modular de Configuración por bloques (Fase 4, v1.21)
 *
 * Organiza todos los ajustes de Play 4 Now en 4 bloques temáticos sobre el
 * lienzo PSBox en RAM (1920x1080 / 1280x720) con barra superior fija, menú
 * desplegable de Perfil unificado, barra de guardado y selector modal de región
 * con latencia RTT saneada.
 */
#pragma once

#include "ui_canvas.hpp"
#include "ui_font.hpp"
#include "ui_pad_icons.hpp"
#include "ui_profile_menu.hpp"
#include "ui_topbar.hpp"
#include "../gyro_aim.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace p4n::ui {

enum class SettingsBlock : int {
    Video           = 0,  // Resolución, FPS, Bitrate, Calidad, Decodificador, Nitidez
    AudioLang       = 1,  // Idioma interfaz, Idioma del juego, Buffer de audio
    Network         = 2,  // Región GFN, Velocidad Cloudflare, Prueba de conexión
    ControlsAccount = 3,  // Dispositivo entrada, Mantener sesión, Cuenta, Mando, Aviso, Acerca de
    Gyro            = 4,  // Apuntado por giroscopio DualShock 4 (v1.26.9)
    Count           = 5,
};

enum class SettingsFocusZone : int {
    TopBar       = 0,
    Blocks       = 1,
    Items        = 2,
    ProfileMenu  = 3,
    RegionPicker = 4,
};

enum class SettingItemId : int {
    // Bloque 0: Vídeo y rendimiento
    Resolution = 0,
    Fps,
    Bitrate,
    ImageQuality,
    Decoder,
    Sharpness,

    // Bloque 1: Audio e idioma
    UiLanguage,
    GameLanguage,
    AudioBufferMs,

    // Bloque 2: Red y región
    Region,
    SpeedTest,

    // Bloque 3: Controles y cuenta
    InputDevice,
    RememberLogin,
    AccountLogin,
    CheckUpdates,
    AboutApp,

    // Bloque 4: Giroscopio DualShock 4 (v1.26.9)
    GyroEnabled,
    GyroActivationButton,
    GyroOutputMode,
    GyroSensitivity,
    GyroAcceleration,
    GyroAxisMode,
    GyroCalibrate,

    Count,
};

struct SettingsRegionEntry {
    std::string name;
    std::string url;
    int pingMs = -1;  // -1 = sin medición o inalcanzable (nunca valores Orbis negativos)
};

struct SettingsValues {
    int language = 0;           // 0 = ES, 1 = EN
    int inputDevice = 2;        // 0 = mando, 1 = teclado/ratón, 2 = ambos
    int resolution = 1;         // 0 = Auto, 1 = 720p, 2 = 1080p
    int fps = 60;               // 30 / 60
    int bitrate = 25;           // 25 / 30 / 35
    int networkMode = 1;        // 0 = baja latencia (cap 15), 1 = normal
    int imageQualityMode = 0;   // 0 = Original, 1 = Clarity, 2 = Adaptive
    int audioBufferMs = 40;     // 20..80 ms
    int gameLanguage = 0;       // 0..7
    int decoderMode = 0;        // 0 = Auto, 1 = Hardware VDEC2, 2 = Software FFmpeg
    int sharpnessLevel = 0;     // 0..3
    bool rememberLogin = false;

    std::string streamRegion = "Auto";
    std::string regionLabel;
    int regionState = 0;        // 0 idle, 1 loading, 2 ready, 3 error

    int speedTestState = 0;     // 0 idle, 1 running, 2 ok, 3 error
    int speedTestMbps10 = 0;
    int speedTestHttpStatus = 0;

    int updateCheckState = 0;   // 0 idle, 1 checking, 2 update_available, 3 up_to_date, 4 error
    std::string latestVersion;

    // Giroscopio DualShock 4 (v1.26.9)
    bool gyroEnabled = false;
    p4n::gyro::GyroButtonId gyroButton = p4n::gyro::GyroButtonId::L2;
    p4n::gyro::GyroOutputMode gyroOutputMode = p4n::gyro::GyroOutputMode::RightStick;
    int gyroSensitivityPct = 100;
    p4n::gyro::GyroAccelMode gyroAccelMode = p4n::gyro::GyroAccelMode::Low;
    p4n::gyro::GyroAxisMode gyroAxisMode = p4n::gyro::GyroAxisMode::Combined;
    bool gyroListeningButton = false;
    bool gyroCalibrating = false;
    int gyroCalibProgressPct = 0;
    int gyroLiveMotionPct = 0;
    int gyroCalibResult = 0;    // 0 neutro, 1 calibrado OK, -1 reintentar
    bool gyroHasBias = false;

    bool hasUnsavedChanges = false;
    int saveResult = 0;         // 0 neutral, >0 guardado, <0 error
};

struct SettingsViewState {
    int language = 0;
    bool signedIn = false;
    bool hasRecoverableSession = false;
    std::string userName;
    std::string userSubtitle;
    std::string linkedSummary;
    std::string appVersion;

    SettingsFocusZone focusZone = SettingsFocusZone::Items;
    int topBarSelection = 2;  // UiTab::Settings
    SettingsBlock activeBlock = SettingsBlock::Video;
    int selectedItem = 0;

    bool profileMenuOpen = false;
    int profileSelection = 0;

    bool regionPickerOpen = false;
    int regionSelection = 0;  // 0 = Auto, 1..N = regions[i-1]
    int regionScroll = 0;
};

struct SettingsLayout {
    TopBarLayout topBar{};
    Rect sidebarRect{};
    std::array<Rect, static_cast<size_t>(SettingsBlock::Count)> blockRects{};
    Rect saveBtnRect{};
    Rect contentRect{};
    std::vector<Rect> itemRects;
    std::vector<SettingItemId> itemIds;
    Rect regionModalRect{};
    std::vector<Rect> regionRowRects;
    std::vector<int> regionRowIndices;
    Rect regionRetryBtnRect{};
    Rect regionCloseBtnRect{};
    ProfileMenuLayout profileMenu{};
    Rect footerRect{};
};

enum class SettingsCommandKind : int {
    None = 0,
    OpenTab,
    AdjustItem,
    OpenRegionPicker,
    CommitRegion,
    RetryRegionFetch,
    StartSpeedTest,
    OpenAccountLogin,
    CheckUpdates,
    OpenAbout,
    SaveSettings,
    DiscardAndLeave,
    ProfileMenuAction,
    StartGyroButtonListen,
    StartGyroCalibration,
};

struct SettingsCommand {
    SettingsCommandKind kind = SettingsCommandKind::None;
    UiTab tab = UiTab::Settings;
    SettingItemId item = SettingItemId::Resolution;
    int direction = 0;          // -1 o +1 para AdjustItem
    int regionIndex = 0;        // 0 = Auto, >=1 = regions[regionIndex-1]
    ProfileAction profileAction = ProfileAction::AccountLogin;
};

inline constexpr int kSettingsVisibleRegionRows = 7;

const char* SettingsBlockLabel(SettingsBlock block, int language);
const char* SettingsBlockSubtitle(SettingsBlock block, int language);
std::vector<SettingItemId> BuildSettingsBlockItems(SettingsBlock block);
bool SettingItemIsAdjustable(SettingItemId id);
std::string FormatRegionPingText(int pingMs, int language);
bool IsNewerReleaseTag(const std::string& remoteTag, const std::string& currentVersion);

void ClampSettingsState(SettingsViewState& st, int regionCount);
void SettingsToggleProfileMenu(SettingsViewState& st);
void SettingsOpenRegionPicker(SettingsViewState& st, const std::string& currentRegionUrl,
                              const std::vector<SettingsRegionEntry>& regions);

SettingsCommand SettingsMoveVertical(SettingsViewState& st, int regionCount, int dir);
SettingsCommand SettingsMoveHorizontal(SettingsViewState& st, int dir);
SettingsCommand SettingsActivate(SettingsViewState& st, int regionCount);
SettingsCommand SettingsCancel(SettingsViewState& st);

SettingsLayout DrawSettingsView(Canvas& canvas,
                                const FontRenderer& font,
                                const SettingsViewState& st,
                                const SettingsValues& vals,
                                const std::vector<SettingsRegionEntry>& regions,
                                const RgbaImage* brandLogo,
                                uint32_t nowMs);

SettingsCommand SettingsHandleClick(SettingsViewState& st,
                                    const SettingsLayout& layout,
                                    int regionCount,
                                    int x, int y);

}  // namespace p4n::ui
