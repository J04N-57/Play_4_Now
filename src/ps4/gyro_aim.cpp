/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * Play 4 Now — Motor de apuntado por giroscopio DualShock 4 (v1.26.11)
 * Algoritmo Player-Space, lazo cerrado SO(3) y curva inversa de stick adaptados
 * de PSBox Cloud Gaming (src/input/gyro.cpp, Copyright (C) 2026 RafaelNGP, GPL-3.0-or-later).
 */
#include "gyro_aim.hpp"

#include <algorithm>
#include <cmath>
#include <math.h>

namespace p4n::gyro {

namespace {

// Mascaras exactas de <orbis/_types/pad.h> (definidas aqui tambien para compilacion en host PC)
constexpr uint32_t kBtnL3       = 0x0002u;
constexpr uint32_t kBtnR3       = 0x0004u;
constexpr uint32_t kBtnUp       = 0x0010u;
constexpr uint32_t kBtnRight    = 0x0020u;
constexpr uint32_t kBtnDown     = 0x0040u;
constexpr uint32_t kBtnLeft     = 0x0080u;
constexpr uint32_t kBtnL2       = 0x0100u;
constexpr uint32_t kBtnR2       = 0x0200u;
constexpr uint32_t kBtnL1       = 0x0400u;
constexpr uint32_t kBtnR1       = 0x0800u;
constexpr uint32_t kBtnTriangle = 0x1000u;
constexpr uint32_t kBtnCross    = 0x4000u;
constexpr uint32_t kBtnSquare   = 0x8000u;
constexpr uint32_t kBtnTouchpad = 0x100000u;

constexpr float kStickPauseThreshold    = 0.12f;   // Umbral del joystick derecho para pausar el giroscopio
constexpr float kManualPauseCooldownSec = 0.120f;  // ~120 ms de espera tras soltar stick / detener raton
constexpr float kManualResumeRampSec    = 0.060f;  // ~60 ms de rampa suave 0->1 al retomar el giroscopio

struct StickCurveParams {
    float start;     // Zona muerta interna del juego (0.12 .. 0.20)
    float exponent;  // Exponente de la curva del stick del juego (1.0 .. 2.4)
};

StickCurveParams GetStickCurveParams(GyroAccelMode mode) {
    // Presets calibrados de PSBox Cloud Gaming (src/input/gyro.h kGyroPresets)
    switch (mode) {
    case GyroAccelMode::Linear: return {0.12f, 1.0f};  // Linear (12%, 1.0)
    case GyroAccelMode::Low:    return {0.15f, 1.5f};  // Smooth (15%, 1.5) — defecto natural
    case GyroAccelMode::Medium: return {0.20f, 2.0f};  // Exponential (20%, 2.0)
    case GyroAccelMode::High:   return {0.15f, 2.4f};  // Shooter / ADS (15%, 2.4 — Fortnite/RE/CoD)
    default:                    return {0.15f, 1.5f};
    }
}

// Inversion exacta de la curva de stick del juego (PSBox responseLevel / responseSpeed):
// Dado una velocidad de camara deseada `v` en [0..1], devuelve la deflexion de stick que la produce.
float ResponseLevel(float v, float start, float exponent) {
    if (v >= 1.0f) return 1.0f;
    if (v <= 0.0f) return start;
    return start + (1.0f - start) * (exponent == 1.0f ? v : powf(v, 1.0f / exponent));
}

float ResponseSpeed(float level, float start, float exponent) {
    if (level <= start) return 0.0f;
    const float u = std::min<float>(1.0f, (level - start) / (1.0f - start));
    return exponent == 1.0f ? u : powf(u, exponent);
}

// Smoothstep C1 de PSBox: elimina el ruido estacionario de la IMU sin escalon brusco.
constexpr float kNoiseMin = 0.0105f;
constexpr float kNoiseMax = 0.0220f;

float SmoothDeadband(float v) {
    const float av = fabsf(v);
    if (av <= kNoiseMin) return 0.0f;
    if (av >= kNoiseMax) return v;
    const float t = (av - kNoiseMin) / (kNoiseMax - kNoiseMin);
    const float blend = t * t * (3.0f - 2.0f * t);
    return v * blend;
}

bool NormalizeAccelUp(const float* accel, float outUp[3]) {
    if (!accel) return false;
    if (!std::isfinite(accel[0]) || !std::isfinite(accel[1]) || !std::isfinite(accel[2])) return false;
    const float m = sqrtf(accel[0] * accel[0] + accel[1] * accel[1] + accel[2] * accel[2]);
    if (m <= 0.5f || m >= 1.5f) return false;
    const float invM = 1.0f / m;
    outUp[0] = accel[0] * invM;
    outUp[1] = accel[1] * invM;
    outUp[2] = accel[2] * invM;
    return true;
}

void AnchorPosture(GyroFilterState& s, const float* accel) {
    s.aimingActive = true;
    float upNow[3];
    if (NormalizeAccelUp(accel, upNow)) {
        for (int i = 0; i < 3; ++i) {
            s.up[i] = upNow[i];
            s.baseUp[i] = upNow[i];
        }
        s.upInitialized = true;
        s.baseUpInitialized = true;
    } else {
        const float n = sqrtf(s.up[0] * s.up[0] + s.up[1] * s.up[1] + s.up[2] * s.up[2]);
        if (n > 1e-3f) {
            const float invN = 1.0f / n;
            for (int i = 0; i < 3; ++i) s.baseUp[i] = s.up[i] * invN;
        } else {
            s.baseUp[0] = 0.0f; s.baseUp[1] = 1.0f; s.baseUp[2] = 0.0f;
        }
        s.baseUpInitialized = s.upInitialized;
    }
    s.softQuat[0] = s.softQuat[1] = s.softQuat[2] = 0.0f;
    s.softQuat[3] = 1.0f;
    s.targetAngle[0] = 0.0f;
    s.targetAngle[1] = 0.0f;
    s.injected[0] = 0.0f;
    s.injected[1] = 0.0f;
    s.x = 0.0f;
    s.y = 0.0f;
}

}  // namespace

bool GyroConfig::operator==(const GyroConfig& o) const {
    return enabled == o.enabled &&
           button == o.button &&
           outputMode == o.outputMode &&
           sensitivityPct == o.sensitivityPct &&
           accelMode == o.accelMode &&
           axisMode == o.axisMode &&
           EncodeGyroBiasMrad10(biasX) == EncodeGyroBiasMrad10(o.biasX) &&
           EncodeGyroBiasMrad10(biasY) == EncodeGyroBiasMrad10(o.biasY) &&
           EncodeGyroBiasMrad10(biasZ) == EncodeGyroBiasMrad10(o.biasZ);
}

const char* GyroButtonLabel(GyroButtonId id, int language) {
    const bool en = (language == 1);
    switch (id) {
    case GyroButtonId::L2:        return en ? "L2 (Aim)" : "L2 (Apuntar)";
    case GyroButtonId::R2:        return "R2";
    case GyroButtonId::L1:        return "L1";
    case GyroButtonId::R1:        return "R1";
    case GyroButtonId::L3:        return "L3";
    case GyroButtonId::R3:        return "R3";
    case GyroButtonId::DpadUp:    return en ? "D-Pad Up" : "Cruceta Arriba";
    case GyroButtonId::DpadDown:  return en ? "D-Pad Down" : "Cruceta Abajo";
    case GyroButtonId::DpadLeft:  return en ? "D-Pad Left" : "Cruceta Izq.";
    case GyroButtonId::DpadRight: return en ? "D-Pad Right" : "Cruceta Der.";
    case GyroButtonId::Square:    return en ? "Square []" : "Cuadrado []";
    case GyroButtonId::Triangle:  return en ? "Triangle ^" : "Triángulo ^";
    case GyroButtonId::Cross:     return en ? "Cross X" : "Equis X";
    case GyroButtonId::Touchpad:  return en ? "Touchpad Click" : "Panel táctil";
    default:                      return "L2";
    }
}

const char* GyroOutputModeLabel(GyroOutputMode mode, int language) {
    const bool en = (language == 1);
    return (mode == GyroOutputMode::Mouse)
               ? (en ? "Mouse (1:1)" : "Ratón (1:1)")
               : (en ? "Right Stick" : "Joystick derecho");
}

const char* GyroAccelModeLabel(GyroAccelMode mode, int language) {
    const bool en = (language == 1);
    switch (mode) {
    case GyroAccelMode::Linear: return en ? "Linear (12% · 1.0)" : "Lineal (12% · 1.0)";
    case GyroAccelMode::Low:    return en ? "Smooth (15% · 1.5)" : "Suave (15% · 1.5)";
    case GyroAccelMode::Medium: return en ? "Exponential (20% · 2.0)" : "Exponencial (20% · 2.0)";
    case GyroAccelMode::High:   return en ? "Shooter ADS (15% · 2.4)" : "Shooter ADS (15% · 2.4)";
    default:                    return en ? "Smooth (15% · 1.5)" : "Suave (15% · 1.5)";
    }
}

const char* GyroAxisModeLabel(GyroAxisMode mode, int language) {
    const bool en = (language == 1);
    switch (mode) {
    case GyroAxisMode::Combined:     return en ? "Player Space (Natural)" : "Espacio real (Natural)";
    case GyroAxisMode::YawOnly:      return en ? "Yaw (Flat Turn)" : "Yaw (Giro plano)";
    case GyroAxisMode::RollOnly:     return en ? "Roll (Tilt Wheel)" : "Roll (Volante)";
    case GyroAxisMode::CombinedInvY: return en ? "Player Space · Inv. Y" : "Espacio real · Inv. Y";
    case GyroAxisMode::YawOnlyInvY:  return en ? "Yaw · Inv. Y" : "Yaw · Inv. Y";
    case GyroAxisMode::RollOnlyInvY: return en ? "Roll · Inv. Y" : "Roll · Inv. Y";
    default:                         return en ? "Player Space (Natural)" : "Espacio real (Natural)";
    }
}

bool IsGyroButtonHeld(GyroButtonId id, uint32_t orbisButtons, uint8_t l2Analog, uint8_t r2Analog) {
    switch (id) {
    case GyroButtonId::L2:        return (l2Analog >= 30u) || ((orbisButtons & kBtnL2) != 0u);
    case GyroButtonId::R2:        return (r2Analog >= 30u) || ((orbisButtons & kBtnR2) != 0u);
    case GyroButtonId::L1:        return (orbisButtons & kBtnL1) != 0u;
    case GyroButtonId::R1:        return (orbisButtons & kBtnR1) != 0u;
    case GyroButtonId::L3:        return (orbisButtons & kBtnL3) != 0u;
    case GyroButtonId::R3:        return (orbisButtons & kBtnR3) != 0u;
    case GyroButtonId::DpadUp:    return (orbisButtons & kBtnUp) != 0u;
    case GyroButtonId::DpadDown:  return (orbisButtons & kBtnDown) != 0u;
    case GyroButtonId::DpadLeft:  return (orbisButtons & kBtnLeft) != 0u;
    case GyroButtonId::DpadRight: return (orbisButtons & kBtnRight) != 0u;
    case GyroButtonId::Square:    return (orbisButtons & kBtnSquare) != 0u;
    case GyroButtonId::Triangle:  return (orbisButtons & kBtnTriangle) != 0u;
    case GyroButtonId::Cross:     return (orbisButtons & kBtnCross) != 0u;
    case GyroButtonId::Touchpad:  return (orbisButtons & kBtnTouchpad) != 0u;
    default:                      return false;
    }
}

bool DetectPressedGyroButton(uint32_t orbisButtons, uint8_t l2Analog, uint8_t r2Analog,
                             GyroButtonId& outId) {
    if (l2Analog >= 96u || (orbisButtons & kBtnL2) != 0u) { outId = GyroButtonId::L2; return true; }
    if (r2Analog >= 96u || (orbisButtons & kBtnR2) != 0u) { outId = GyroButtonId::R2; return true; }
    if ((orbisButtons & kBtnL1) != 0u)       { outId = GyroButtonId::L1; return true; }
    if ((orbisButtons & kBtnR1) != 0u)       { outId = GyroButtonId::R1; return true; }
    if ((orbisButtons & kBtnL3) != 0u)       { outId = GyroButtonId::L3; return true; }
    if ((orbisButtons & kBtnR3) != 0u)       { outId = GyroButtonId::R3; return true; }
    if ((orbisButtons & kBtnUp) != 0u)       { outId = GyroButtonId::DpadUp; return true; }
    if ((orbisButtons & kBtnDown) != 0u)     { outId = GyroButtonId::DpadDown; return true; }
    if ((orbisButtons & kBtnLeft) != 0u)     { outId = GyroButtonId::DpadLeft; return true; }
    if ((orbisButtons & kBtnRight) != 0u)    { outId = GyroButtonId::DpadRight; return true; }
    if ((orbisButtons & kBtnSquare) != 0u)   { outId = GyroButtonId::Square; return true; }
    if ((orbisButtons & kBtnTriangle) != 0u) { outId = GyroButtonId::Triangle; return true; }
    if ((orbisButtons & kBtnCross) != 0u)    { outId = GyroButtonId::Cross; return true; }
    if ((orbisButtons & kBtnTouchpad) != 0u) { outId = GyroButtonId::Touchpad; return true; }
    return false;
}

GyroOutput ProcessGyroSample(const GyroConfig& cfg,
                             GyroFilterState& state,
                             float rawVelX,
                             float rawVelY,
                             float rawVelZ,
                             float dtSec,
                             bool triggerHeld,
                             float baseRx,
                             float baseRy,
                             const float* accel,
                             bool externalMouseMoved) {
    GyroOutput out{};
    out.outRx = std::clamp(baseRx, -1.0f, 1.0f);
    out.outRy = std::clamp(baseRy, -1.0f, 1.0f);

    if (!std::isfinite(rawVelX) || !std::isfinite(rawVelY) || !std::isfinite(rawVelZ)) {
        return out;
    }

    const float dt = (dtSec > 0.0f && std::isfinite(dtSec))
                         ? std::clamp(dtSec, 0.0005f, 0.050f)
                         : 0.008f;

    // 1. Mantener actualizada la estimacion de vertical de la habitacion (gravedad, tau = 2s)
    //    incluso antes de pulsar L2, para que al apuntar el ancla ya sea instantanea y exacta.
    float accUp[3];
    if (NormalizeAccelUp(accel, accUp)) {
        if (!state.upInitialized) {
            for (int i = 0; i < 3; ++i) state.up[i] = accUp[i];
            state.upInitialized = true;
            if (!state.baseUpInitialized) {
                for (int i = 0; i < 3; ++i) state.baseUp[i] = accUp[i];
                state.baseUpInitialized = true;
            }
        } else {
            const float alphaUp = 1.0f - expf(-dt / 2.0f);
            for (int i = 0; i < 3; ++i) state.up[i] += (accUp[i] - state.up[i]) * alphaUp;
        }
        const float n = sqrtf(state.up[0] * state.up[0] + state.up[1] * state.up[1] + state.up[2] * state.up[2]);
        if (n > 1e-3f) {
            const float invN = 1.0f / n;
            for (float& u : state.up) u *= invN;
        }
    }

    if (!cfg.enabled || !triggerHeld) {
        if (state.wasActive || state.aimingActive || state.pauseCooldownSec > 0.0f || state.resumeRamping) {
            // Resetear postura y pausa, pero conservar `up` ya convergido por gravedad
            state.aimingActive = false;
            state.wasActive = false;
            state.x = 0.0f;
            state.y = 0.0f;
            state.softQuat[0] = state.softQuat[1] = state.softQuat[2] = 0.0f;
            state.softQuat[3] = 1.0f;
            state.targetAngle[0] = state.targetAngle[1] = 0.0f;
            state.injected[0] = state.injected[1] = 0.0f;
            state.mouseAccumX = 0.0f;
            state.mouseAccumY = 0.0f;
            state.pauseCooldownSec = 0.0f;
            state.resumeRampSec = 0.0f;
            state.resumeRamping = false;
        }
        return out;
    }

    // Pausa momentanea al mover el joystick derecho o un raton externo (USB / touchpad).
    // Evita el doble salto de zona muerta y las peleas de camara entre pulgar/raton y giroscopio.
    const bool manualStickMoving = (hypotf(baseRx, baseRy) > kStickPauseThreshold);
    if (manualStickMoving || externalMouseMoved) {
        state.pauseCooldownSec = kManualPauseCooldownSec;
        state.resumeRampSec = 0.0f;
        state.resumeRamping = true;
        state.wasActive = true;
        AnchorPosture(state, accel);
        state.x = 0.0f;
        state.y = 0.0f;
        state.mouseAccumX = 0.0f;
        state.mouseAccumY = 0.0f;
        out.active = false;
        out.pausedByManualInput = true;
        return out;
    }
    if (state.pauseCooldownSec > 0.0f) {
        state.pauseCooldownSec = std::max<float>(0.0f, state.pauseCooldownSec - dt);
        state.wasActive = true;
        // Re-anclar continuamente durante el cooldown para que al reanudar no haya error acumulado
        AnchorPosture(state, accel);
        state.x = 0.0f;
        state.y = 0.0f;
        state.mouseAccumX = 0.0f;
        state.mouseAccumY = 0.0f;
        out.active = false;
        out.pausedByManualInput = true;
        return out;
    }

    // Ganancia de reentrada suave (smoothstep C1 de 0 -> 1 en ~60 ms tras finalizar el cooldown)
    float resumeGain = 1.0f;
    if (state.resumeRamping) {
        state.resumeRampSec += dt;
        if (state.resumeRampSec >= kManualResumeRampSec) {
            state.resumeRampSec = kManualResumeRampSec;
            state.resumeRamping = false;
            resumeGain = 1.0f;
        } else {
            const float u = std::clamp(state.resumeRampSec / kManualResumeRampSec, 0.0f, 1.0f);
            resumeGain = u * u * (3.0f - 2.0f * u);
        }
    }

    out.active = true;
    state.wasActive = true;

    // 2. Resta de deriva calibrada (bias)
    const float w[3] = {
        rawVelX - cfg.biasX,
        rawVelY - cfg.biasY,
        rawVelZ - cfg.biasZ,
    };

    const int modeInt = std::clamp(static_cast<int>(cfg.axisMode), 0, static_cast<int>(GyroAxisMode::Count) - 1);
    const bool invertY = (modeInt >= 3);
    const int horizMode = modeInt % 3;

    // 3. Velocidad angular en Espacio de Jugador (PSBox / JSL / Steam Input):
    //    - Modo Combinado: proyecta yaw+roll sobre la vertical real de la habitacion (s.up)
    //      sin mezclar nunca pitch (w[0]), evitando deriva diagonal al inclinar el mando.
    float yaw = 0.0f;
    if (horizMode == 0) {
        const float wWorldProj = w[1] * state.up[1] + w[2] * state.up[2];
        const float yzMag = sqrtf(w[1] * w[1] + w[2] * w[2]);
        yaw = wWorldProj;
        if (yzMag > 1e-5f) {
            const float rollContrib = w[2] * (1.0f - fabsf(state.up[2]));
            const float combinedTurn = wWorldProj + rollContrib;
            const float maxAllowed = std::max<float>(yzMag, fabsf(wWorldProj));
            yaw = copysignf(std::min<float>(fabsf(combinedTurn) * 1.4142f, maxAllowed), combinedTurn);
        }
    } else if (horizMode == 1) {
        yaw = w[1];
    } else {
        yaw = w[2];
    }
    const float pitchRate = w[0];

    // 4. Escala base equivalente a PSBox (nivel 5 = 0.80 a 100%, ratio vertical natural 0.80)
    const float sensScale = static_cast<float>(std::clamp(cfg.sensitivityPct, 20, 300)) / 100.0f;
    constexpr float kYawScale = 1.0f;
    constexpr float kPitchScale = 0.80f;

    // -------------------------------------------------------------------------
    // Rama A: Salida de Raton 1:1 (send_mouse_move) con Player-Space + smoothstep C1
    // -------------------------------------------------------------------------
    if (cfg.outputMode == GyroOutputMode::Mouse) {
        const float cleanYaw = SmoothDeadband(yaw);
        const float cleanPitch = SmoothDeadband(pitchRate);
        const float targetX = -cleanYaw * sensScale * kYawScale * resumeGain;
        const float targetY = (invertY ? cleanPitch : -cleanPitch) * sensScale * kPitchScale * resumeGain;

        const float ease = 1.0f - expf(-dt / 0.0040f);
        state.x += (targetX - state.x) * ease;
        state.y += (targetY - state.y) * ease;

        constexpr float kCountsPerRad = 360.0f;
        state.mouseAccumX += state.x * dt * kCountsPerRad;
        state.mouseAccumY += state.y * dt * kCountsPerRad;
        const int dx = static_cast<int>(truncf(state.mouseAccumX));
        const int dy = static_cast<int>(truncf(state.mouseAccumY));
        state.mouseAccumX -= static_cast<float>(dx);
        state.mouseAccumY -= static_cast<float>(dy);
        out.mouseDx = static_cast<int16_t>(std::clamp(dx, -320, 320));
        out.mouseDy = static_cast<int16_t>(std::clamp(dy, -240, 240));
        return out;
    }

    // -------------------------------------------------------------------------
    // Rama B: Joystick derecho con lazo cerrado SO(3) + inversion de curva (PSBox)
    // -------------------------------------------------------------------------
    if (!state.aimingActive) {
        AnchorPosture(state, accel);
    }

    const float baseScale = 0.80f * sensScale;
    const float tx_ff = (fabsf(yaw) < kNoiseMin) ? 0.0f : (-yaw * baseScale * kYawScale * resumeGain);
    const float ty_ff = (fabsf(pitchRate) < kNoiseMin) ? 0.0f : (-pitchRate * baseScale * kPitchScale * resumeGain);

    // Integracion SO(3) en software con smoothstep C1 y ganancia de reentrada suave
    const float wg[3] = {
        SmoothDeadband(w[0]) * resumeGain,
        SmoothDeadband(w[1]) * resumeGain,
        SmoothDeadband(w[2]) * resumeGain,
    };
    const float wMag = sqrtf(wg[0] * wg[0] + wg[1] * wg[1] + wg[2] * wg[2]);
    const float dPhi = wMag * dt;
    if (dPhi > 1e-7f) {
        const float half = 0.5f * dPhi;
        const float invW = sinf(half) / wMag;
        const float dx = wg[0] * invW, dy = wg[1] * invW, dz = wg[2] * invW, dw = cosf(half);
        const float sw = state.softQuat[3], sx = state.softQuat[0], sy = state.softQuat[1], sz = state.softQuat[2];
        const float nw = sw * dw - sx * dx - sy * dy - sz * dz;
        const float nx = sw * dx + sx * dw + sy * dz - sz * dy;
        const float ny = sw * dy - sx * dz + sy * dw + sz * dx;
        const float nz = sw * dz + sx * dy - sy * dx + sz * dw;
        const float qn = sqrtf(nx * nx + ny * ny + nz * nz + nw * nw);
        if (qn > 1e-6f) {
            const float invQ = 1.0f / qn;
            state.softQuat[0] = nx * invQ;
            state.softQuat[1] = ny * invQ;
            state.softQuat[2] = nz * invQ;
            state.softQuat[3] = nw * invQ;
        }
    }

    float xr = state.softQuat[0], yr = state.softQuat[1], zr = state.softQuat[2], wr = state.softQuat[3];
    if (wr < 0.0f) {
        wr = -wr; xr = -xr; yr = -yr; zr = -zr;
    }

    // Vector de rotacion en algebra de Lie: r = theta * eje en el marco anclado
    const float v = sqrtf(xr * xr + yr * yr + zr * zr);
    const float angScale = (v > 1e-6f) ? (2.0f * atan2f(v, wr) / v) : 2.0f;
    const float rxAng = xr * angScale;
    const float ryAng = yr * angScale;
    const float rzAng = zr * angScale;

    if (horizMode == 0) {
        const float uy = state.baseUp[1], uz = state.baseUp[2];
        const float rTurn = ryAng * uy + rzAng * uz;
        const float rzMag = sqrtf(ryAng * ryAng + rzAng * rzAng);
        if (rzMag > 1e-6f) {
            const float rRollExtra = rzAng * (1.0f - fabsf(uz));
            const float rCombined = rTurn + rRollExtra;
            state.targetAngle[0] = copysignf(std::min<float>(fabsf(rCombined), rzMag), rCombined);
        } else {
            state.targetAngle[0] = rTurn;
        }
    } else if (horizMode == 1) {
        state.targetAngle[0] = ryAng;
    } else {
        state.targetAngle[0] = rzAng;
    }
    state.targetAngle[1] = rxAng;

    const float targetInjectedX = -state.targetAngle[0] * baseScale * kYawScale;
    const float targetInjectedY = -state.targetAngle[1] * baseScale * kPitchScale;

    const float errX = std::clamp(targetInjectedX - state.injected[0], -0.4f, 0.4f);
    const float errY = std::clamp(targetInjectedY - state.injected[1], -0.4f, 0.4f);

    const float kp = std::min<float>(16.0f, 0.45f / dt);
    const float tx = tx_ff + kp * errX;
    const float ty = ty_ff + kp * errY;

    const StickCurveParams curve = GetStickCurveParams(cfg.accelMode);
    if (tx_ff == 0.0f && ty_ff == 0.0f && hypotf(errX, errY) < 5e-5f) {
        state.x = state.y = 0.0f;
        return out;
    }

    // Suavizado exponencial invariante a dt (tau = 5.8 ms, exacto de PSBox)
    const float ease = 1.0f - expf(-dt / 0.0058f);
    state.x += (tx - state.x) * ease;
    state.y += (ty - state.y) * ease;

    const float m = hypotf(state.x, state.y);
    float gx = 0.0f;
    float gy = 0.0f;
    if (m >= 5e-5f) {
        // Elevar mas alla de la zona muerta e invertir la curva del stick del juego
        const float lifted = ResponseLevel(std::min<float>(1.0f, m), curve.start, curve.exponent);
        gx = (state.x / m) * lifted;
        gy = (state.y / m) * lifted;

        // Integrar SOLO el desplazamiento efectivo por encima de la zona muerta en state.injected
        const float outMag = hypotf(gx, gy);
        if (outMag > curve.start) {
            const float effMag = ResponseSpeed(outMag, curve.start, curve.exponent);
            state.injected[0] += (gx / outMag) * effMag * dt;
            state.injected[1] += (gy / outMag) * effMag * dt;
        }
    }

    if (invertY) gy = -gy;
    out.gyroX = gx;
    out.gyroY = gy;

    // Mezcla aditiva con el pulgar + clamp radial (preserva angulos diagonales, igual que PSBox)
    float sumX = baseRx + gx;
    float sumY = baseRy + gy;
    const float sumMag = hypotf(sumX, sumY);
    if (sumMag > 1.0f) {
        sumX /= sumMag;
        sumY /= sumMag;
    }
    out.outRx = sumX;
    out.outRy = sumY;
    return out;
}

void GyroCalibrator::Start(uint32_t nowMs, uint32_t durMs, uint32_t warmUpMs) {
    running = true;
    startedMs = nowMs;
    settleMs = warmUpMs;
    durationMs = std::max<uint32_t>(400u, durMs);
    samples = 0;
    sumX = sumY = sumZ = 0.0;
    sumSqX = sumSqY = sumSqZ = 0.0;
    maxVariance = 0.0f;
    peakMotionRadS = 0.0f;
    liveMotionPct = 0;
    progressPct = 0;
    lastResult = 0;
}

void GyroCalibrator::Cancel() {
    running = false;
    progressPct = 0;
    liveMotionPct = 0;
}

bool GyroCalibrator::Update(uint32_t nowMs, float velX, float velY, float velZ, GyroConfig& outCfg) {
    if (!running) return false;
    if (!std::isfinite(velX) || !std::isfinite(velY) || !std::isfinite(velZ)) {
        running = false;
        lastResult = -1;
        return true;
    }

    const float mag = sqrtf(velX * velX + velY * velY + velZ * velZ);
    liveMotionPct = std::clamp(static_cast<int>(lroundf((mag / 0.60f) * 100.0f)), 0, 100);

    const uint32_t elapsed = nowMs - startedMs;
    const uint32_t totalMs = settleMs + durationMs;
    progressPct = std::clamp(static_cast<int>((elapsed * 100u) / std::max<uint32_t>(1u, totalMs)), 0, 100);

    // Ignorar los primeros settleMs (350 ms) para no contaminar al soltar X
    if (elapsed >= settleMs) {
        if (mag > peakMotionRadS) peakMotionRadS = mag;
        sumX += static_cast<double>(velX);
        sumY += static_cast<double>(velY);
        sumZ += static_cast<double>(velZ);
        sumSqX += static_cast<double>(velX) * static_cast<double>(velX);
        sumSqY += static_cast<double>(velY) * static_cast<double>(velY);
        sumSqZ += static_cast<double>(velZ) * static_cast<double>(velZ);
        ++samples;
    }

    if (elapsed < totalMs) {
        return false;
    }

    running = false;
    progressPct = 100;
    if (samples < 10) {
        lastResult = -1;
        return true;
    }

    // Validacion de quietud basada en varianza (PSBox: maxVar <= 0.0025 rad^2/s^2, ~0.05 rad/s std)
    const double inv = 1.0 / static_cast<double>(samples);
    const double meanX = sumX * inv, meanY = sumY * inv, meanZ = sumZ * inv;
    const double varX = std::max<double>(0.0, (sumSqX * inv) - (meanX * meanX));
    const double varY = std::max<double>(0.0, (sumSqY * inv) - (meanY * meanY));
    const double varZ = std::max<double>(0.0, (sumSqZ * inv) - (meanZ * meanZ));
    maxVariance = static_cast<float>(std::max<double>(varX, std::max<double>(varY, varZ)));

    if (maxVariance > 0.0025f || peakMotionRadS > 0.85f) {
        lastResult = -1;
        return true;
    }

    outCfg.biasX = std::clamp(static_cast<float>(meanX), -0.5f, 0.5f);
    outCfg.biasY = std::clamp(static_cast<float>(meanY), -0.5f, 0.5f);
    outCfg.biasZ = std::clamp(static_cast<float>(meanZ), -0.5f, 0.5f);
    lastResult = 1;
    return true;
}

int EncodeGyroBiasMrad10(float radPerSec) {
    const float clamped = std::clamp(radPerSec, -1.0f, 1.0f);
    return static_cast<int>(lroundf(clamped * 10000.0f));
}

float DecodeGyroBiasMrad10(int encoded) {
    const int clamped = std::clamp(encoded, -10000, 10000);
    return static_cast<float>(clamped) / 10000.0f;
}

}  // namespace p4n::gyro
