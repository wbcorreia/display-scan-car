#include "simulator.h"
#include "elm327_parser.h"
#include "vehicle_fiat_idea.h"

#include <cmath>

namespace Simulator {

void step(TelemetryData& data, uint32_t nowMs) {
    // 20-second repeating cycle:
    //  0..1.5s   : Idle in Neutral
    //  1.5..12s  : Normal acceleration 1->5 (Tela 2 normal)
    //  12..16s   : High RPM / High Temp alert demo (Tela 3 redline & 114°C)
    //  16..20s   : Coasting down
    const float t = static_cast<float>(nowMs % 20000) / 1000.0f;

    int gear = 1;
    float speed = 0.0f;
    float throttle = 0.0f;
    float coolant = 92.0f;
    int rpm = 820;

    if (t < 1.5f) {
        gear = 0;
        speed = 0.0f;
        throttle = 12.0f;
        data.driveMode = DualogicMode::MODE_N;
        rpm = 820 + static_cast<int>(25.0f * std::sin(t * 4.0f));
    } else if (t < 12.0f) {
        data.driveMode = DualogicMode::MODE_D;
        float driveT = t - 1.5f;
        speed = driveT * 9.5f;
        throttle = 38.0f + 25.0f * std::sin(driveT * 0.6f);

        if (speed < 24.0f)      gear = 1;
        else if (speed < 45.0f) gear = 2;
        else if (speed < 68.0f) gear = 3;
        else if (speed < 92.0f) gear = 4;
        else                    gear = 5;

        const float ratio = VehicleConfig::GEAR_RATIOS[gear - 1];
        rpm = static_cast<int>(
            (speed * 1000.0f * VehicleConfig::FINAL_DRIVE_RATIO * ratio) /
            (VehicleConfig::TIRE_CIRCUMFERENCE_M * 60.0f)
        );
    } else if (t < 16.0f) {
        // Alert demo (redline + high coolant temp)
        data.driveMode = DualogicMode::MODE_M;
        gear = 3;
        speed = 88.0f;
        rpm = 6800 + static_cast<int>(400.0f * std::sin((t - 12.0f) * 3.0f));
        throttle = 85.0f;
        coolant = 114.0f;
    } else {
        data.driveMode = DualogicMode::MODE_D;
        float decelT = t - 16.0f;
        speed = std::fmax(0.0f, 88.0f - decelT * 22.0f);
        throttle = 10.0f;
        gear = (speed > 45.0f) ? 3 : (speed > 18.0f ? 2 : 0);
        if (gear > 0) {
            const float ratio = VehicleConfig::GEAR_RATIOS[gear - 1];
            rpm = static_cast<int>(
                (speed * 1000.0f * VehicleConfig::FINAL_DRIVE_RATIO * ratio) /
                (VehicleConfig::TIRE_CIRCUMFERENCE_M * 60.0f)
            );
        } else {
            rpm = 850;
        }
    }

    data.rpm            = rpm;
    data.speedKmh       = static_cast<int>(speed + 0.5f);
    data.gear           = gear;
    data.throttlePct    = throttle;
    data.coolantTempC   = coolant;
    data.batteryVoltage = 14.1f;
    data.intakeTempC    = 42.0f + 1.0f * std::cos(t * 0.3f);
    data.stftPct        = 1.4f * std::sin(t * 1.1f);
    data.ltftPct        = -2.8f;

    data.mapKpa         = 34.0f + throttle * 0.65f;
    data.engineLoadPct  = 18.0f + throttle * 0.78f;
    data.o2PreV         = 0.45f + 0.35f * std::sin(t * 3.0f);
    data.o2PostV        = 0.68f + 0.03f * std::sin(t * 0.5f);

    data.milOn          = (coolant >= VehicleConfig::COOLANT_WARN_C);
    data.airbagOn       = false;
    data.turnLeft       = (static_cast<int>(t * 2.0f) % 8 == 0);
    data.turnRight      = false;

    // Sample DTCs for Diagnostics screen (seeded when entering Demo mode)
    static uint32_t lastSimMs = 0;
    bool justEnteredSim = (lastSimMs == 0 || (nowMs > lastSimMs && nowMs - lastSimMs > 2000));
    lastSimMs = nowMs;
    if (justEnteredSim && data.dtcs.empty() && data.dtcCount == 0) {
        data.dtcs = {
            { "P0340", "Sensor de Fase (CMP)" },
            { "P0171", "Mistura Pobre (Banco 1)" },
            { "P0300", "Falha Ignicao Aleatoria" }
        };
        data.dtcCount = static_cast<int>(data.dtcs.size());
    }

    // Trip computer simulation (Metric BR: km/L, km, km/h)
    data.tripTimeSec         = nowMs / 1000 + (2 * 3600 + 35 * 60);
    data.avgConsumptionKmL   = 10.2f + 0.5f * std::sin(t * 0.3f);
    data.rangeKm             = 320.0f;
    data.avgSpeedKmh         = 68.0f;
    data.lastUpdateMs        = nowMs;
}

} // namespace Simulator
