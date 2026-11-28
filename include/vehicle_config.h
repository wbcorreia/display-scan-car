#pragma once

/**
 * Vehicle Profile: Volkswagen up! Take 1.0 MPI TotalFlex (Brazil)
 * Engine: 1.0 12V 3-cylinder EA211 (999 cc)
 * Transmission: MQ200 5-speed Manual
 */

namespace VehicleConfig {
    constexpr const char* VEHICLE_NAME = "VW up! Take 1.0 MPI";

    // Engine displacement (L) & reference tank volume (L) for Speed-Density consumption
    constexpr float ENGINE_DISPLACEMENT_L = 0.999f;
    constexpr float TANK_REF_L            = 42.0f;

    // Tachometer limits
    constexpr int RPM_MAX          = 8000;
    constexpr int RPM_WHITE_START  = 3800;
    constexpr int RPM_REDLINE_WARN = 5500;
    constexpr int RPM_REDLINE      = 6300;

    // Coolant temperature thresholds (°C) - EA211 runs slightly warmer
    constexpr float COOLANT_MIN_BAR  = 40.0f;
    constexpr float COOLANT_MAX_BAR  = 125.0f;
    constexpr float COOLANT_WARN_C   = 108.0f;

    // Battery voltage thresholds (V)
    constexpr float BATT_LOW_V       = 11.8f;
    constexpr float BATT_HIGH_V      = 15.0f;

    // VW up! Take 1.0 MPI (MQ200 5-speed manual) gear ratios + final drive
    // Stock tire 175/70 R14 -> circumference ~ 1.886 m
    constexpr float TIRE_CIRCUMFERENCE_M = 1.886f;
    constexpr float FINAL_DRIVE_RATIO    = 4.813f;
    constexpr float GEAR_RATIOS[5]       = { 3.643f, 1.955f, 1.276f, 0.959f, 0.776f };
    constexpr float GEAR_MATCH_TOLERANCE = 0.25f;
}
