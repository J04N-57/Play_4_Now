/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Motor de apuntado por giroscopio DualShock 4 (v1.26.11)
 *
 * Algoritmo Player-Space + seguimiento de postura SO(3) en lazo cerrado +
 * inversion de curva de stick adaptados de PSBox Cloud Gaming
 * (src/input/gyro.{h,cpp}, Copyright (C) 2026 RafaelNGP, GPL-3.0-or-later).
 *
 * Caracteristicas:
 *   - Solo modo Mantener sobre cualquier boton/gatillo asignable (L2 por defecto).
 *   - Proyeccion Player-Space con la gravedad real del acelerometro (s.up[3]),
 *     desacoplando el pitch local (0.8x) para eliminar deriva diagonal.
 *   - Lazo cerrado SO(3) (anchor / rebase al mover el pulgar / reset al soltar)
 *     con suavizado exponencial invariante a dt (tau = 5.8 ms) y smoothstep C1.
 *   - Inversion exacta de zona muerta y curva del juego (Lineal / Suave / Exponencial / Shooter ADS).
 *   - Calibracion en reposo basada en varianza (con 350 ms de asentamiento tras soltar X).
 *   - Salida dual: Joystick derecho (mezcla aditiva + clamp radial) o Raton 1:1.
 */
#pragma once

#include <cstdint>

namespace p4n::gyro {

enum class GyroButtonId : int {
    L2 = 0,
    R2 = 1,
    L1 = 2,
    R1 = 3,
    L3 = 4,
    R3 = 5,
    DpadUp = 6,
    DpadDown = 7,
    DpadLeft = 8,
    DpadRight = 9,
    Square = 10,
    Triangle = 11,
    Cross = 12,
    Touchpad = 13,
    Count = 14,
};

enum class GyroOutputMode : int {
    RightStick = 0,  // Emulacion aditiva sobre el joystick derecho (maxima compatibilidad + aim assist)
    Mouse      = 1,  // Deltas directos de raton 1:1 (send_mouse_move)
    Count      = 2,
};

// Curvas de respuesta del stick del juego (presets calibrados de PSBox Cloud Gaming):
//   Linear = 12% zona muerta, exp 1.0 | Low (Suave, defecto) = 15%, exp 1.5
//   Medium (Exponencial) = 20%, exp 2.0 | High (Shooter/ADS) = 15%, exp 2.4
enum class GyroAccelMode : int {
    Linear = 0,
    Low    = 1,
    Medium = 2,
    High   = 3,
    Count  = 4,
};

// Combina eje horizontal (Player-Space Combinado / Yaw / Roll) e inversion vertical Y.
enum class GyroAxisMode : int {
    Combined       = 0,  // Player-Space proyectado por gravedad (Yaw+Roll natural, por defecto)
    YawOnly        = 1,  // Giro en plano horizontal
    RollOnly       = 2,  // Inclinacion tipo volante
    CombinedInvY   = 3,
    YawOnlyInvY    = 4,
    RollOnlyInvY   = 5,
    Count          = 6,
};

struct GyroConfig {
    bool enabled = false;
    GyroButtonId button = GyroButtonId::L2;
    GyroOutputMode outputMode = GyroOutputMode::RightStick;
    int sensitivityPct = 100;  // 20..300 (%) — 100% equivale a nivel 5 de PSBox (baseScale 0.80)
    GyroAccelMode accelMode = GyroAccelMode::Low;
    GyroAxisMode axisMode = GyroAxisMode::Combined;
    float biasX = 0.0f;        // rad/s en reposo (pitch)
    float biasY = 0.0f;        // rad/s en reposo (yaw)
    float biasZ = 0.0f;        // rad/s en reposo (roll)

    bool operator==(const GyroConfig& o) const;
    bool operator!=(const GyroConfig& o) const { return !(*this == o); }
};

struct GyroFilterState {
    float x = 0.0f;
    float y = 0.0f;
    float up[3] = {0.0f, 1.0f, 0.0f};      // Vertical de la habitacion estimada por gravedad (tau = 2s)
    float baseUp[3] = {0.0f, 1.0f, 0.0f};  // Vertical de referencia al anclar postura
    bool upInitialized = false;
    bool baseUpInitialized = false;
    bool aimingActive = false;
    float softQuat[4] = {0.0f, 0.0f, 0.0f, 1.0f};  // Cuaternion SO(3) integrado en software (x,y,z,w)
    float targetAngle[2] = {0.0f, 0.0f};           // Angulo objetivo acumulado [yaw, pitch] (rad)
    float injected[2] = {0.0f, 0.0f};              // Desplazamiento efectivo ya inyectado [x, y]
    float mouseAccumX = 0.0f;
    float mouseAccumY = 0.0f;
    float pauseCooldownSec = 0.0f;  // Cooldown (~120 ms) tras mover stick derecho o raton
    float resumeRampSec = 0.0f;     // Rampa suave de reentrada (0 -> 60 ms)
    bool resumeRamping = false;     // true mientras sube suavemente la ganancia tras pausa
    bool wasActive = false;

    void Reset() {
        x = 0.0f;
        y = 0.0f;
        up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f;
        baseUp[0] = 0.0f; baseUp[1] = 1.0f; baseUp[2] = 0.0f;
        upInitialized = false;
        baseUpInitialized = false;
        aimingActive = false;
        softQuat[0] = 0.0f; softQuat[1] = 0.0f; softQuat[2] = 0.0f; softQuat[3] = 1.0f;
        targetAngle[0] = 0.0f; targetAngle[1] = 0.0f;
        injected[0] = 0.0f; injected[1] = 0.0f;
        mouseAccumX = 0.0f;
        mouseAccumY = 0.0f;
        pauseCooldownSec = 0.0f;
        resumeRampSec = 0.0f;
        resumeRamping = false;
        wasActive = false;
    }
};

struct GyroOutput {
    bool active = false;
    bool pausedByManualInput = false;  // Pausa momentanea por movimiento de stick derecho o raton
    float outRx = 0.0f;        // Joystick derecho final [-1, 1]
    float outRy = 0.0f;        // Joystick derecho final [-1, 1]
    float gyroX = 0.0f;        // Aporte puro del giroscopio antes de sumar al pulgar
    float gyroY = 0.0f;
    int16_t mouseDx = 0;       // Delta de raton X (solo en GyroOutputMode::Mouse)
    int16_t mouseDy = 0;       // Delta de raton Y (solo en GyroOutputMode::Mouse)
};

// Rutina de calibracion en reposo (~1,5 s tras 350 ms de asentamiento) con comprobacion de varianza (PSBox).
struct GyroCalibrator {
    bool running = false;
    uint32_t startedMs = 0;
    uint32_t settleMs = 350;   // Descarta vibracion al soltar X tras pulsar Calibrar
    uint32_t durationMs = 1500;
    int samples = 0;
    double sumX = 0.0;
    double sumY = 0.0;
    double sumZ = 0.0;
    double sumSqX = 0.0;
    double sumSqY = 0.0;
    double sumSqZ = 0.0;
    float maxVariance = 0.0f;
    float peakMotionRadS = 0.0f;
    int liveMotionPct = 0;     // 0..100% para indicador visual en Configuracion
    int progressPct = 0;       // 0..100%
    int lastResult = 0;        // 0 = nunca/neutro, 1 = calibrado OK, -1 = mando en movimiento / error

    void Start(uint32_t nowMs, uint32_t durMs = 1500, uint32_t warmUpMs = 350);
    void Cancel();
    // Devuelve true al completar la calibracion y escribe biasX/Y/Z en outCfg si fue valida.
    bool Update(uint32_t nowMs, float velX, float velY, float velZ, GyroConfig& outCfg);
};

// Etiquetas localizadas (0 = Espanol, 1 = English)
const char* GyroButtonLabel(GyroButtonId id, int language);
const char* GyroOutputModeLabel(GyroOutputMode mode, int language);
const char* GyroAccelModeLabel(GyroAccelMode mode, int language);
const char* GyroAxisModeLabel(GyroAxisMode mode, int language);

// Comprueba si el boton/gatillo de activacion configurado esta mantenido (mascaras OrbisPadButton).
bool IsGyroButtonHeld(GyroButtonId id, uint32_t orbisButtons, uint8_t l2Analog, uint8_t r2Analog);

// Para modo escucha en Configuracion: detecta el primer boton/gatillo asignable presionado.
// Circulo (0x2000) y Options (0x0008) quedan reservados para cancelar sin cambios.
bool DetectPressedGyroButton(uint32_t orbisButtons, uint8_t l2Analog, uint8_t r2Analog,
                             GyroButtonId& outId);

// Convierte una muestra de velocidad angular (rad/s) y acelerometro opcional (G) en stick derecho o raton.
// `accel` puede ser nullptr (asume mando plano {0, 1, 0}).
// Si el stick derecho supera el umbral manual o `externalMouseMoved` es true, pausa el giroscopio
// durante ~120 ms tras cesar el movimiento y reanuda suavemente en ~60 ms para evitar saltos de camara.
GyroOutput ProcessGyroSample(const GyroConfig& cfg,
                             GyroFilterState& state,
                             float rawVelX,
                             float rawVelY,
                             float rawVelZ,
                             float dtSec,
                             bool triggerHeld,
                             float baseRx,
                             float baseRy,
                             const float* accel = nullptr,
                             bool externalMouseMoved = false);

// Utilidades de serializacion entera segura (diezmilesimas de rad/s) para settings.cfg
int EncodeGyroBiasMrad10(float radPerSec);
float DecodeGyroBiasMrad10(int encoded);

}  // namespace p4n::gyro
