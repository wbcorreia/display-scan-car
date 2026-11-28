#pragma once

/**
 * Vehicle Profile: Fiat Idea Essence Sublime 2014
 * Engine: 1.6 16V E.torQ (Magneti Marelli IAW 7GF)
 * Transmission: Dualogic (5-speed automated manual)
 */

namespace VehicleConfig {
    constexpr const char* VEHICLE_NAME = "Fiat Idea Essence 1.6 E.torQ";

    // Tachometer limits
    constexpr int RPM_MAX          = 8000;
    constexpr int RPM_WHITE_START  = 4000;
    constexpr int RPM_REDLINE_WARN = 5500;
    constexpr int RPM_REDLINE      = 6500;

    // Coolant temperature thresholds (°C)
    constexpr float COOLANT_MIN_BAR  = 40.0f;
    constexpr float COOLANT_MAX_BAR  = 120.0f;
    constexpr float COOLANT_WARN_C   = 102.0f;

    // Battery voltage thresholds (V)
    constexpr float BATT_LOW_V       = 11.8f;
    constexpr float BATT_HIGH_V      = 15.0f;

    // Estimated Dualogic (C510 5-speed) gear ratios + final drive
    // Used to infer engaged gear from RPM & vehicle speed when TCU PID is unavailable.
    // Tune TIRE_CIRCUMFERENCE_M if using non-stock wheels (stock 195/60 R15 ~ 1.932 m).
    constexpr float TIRE_CIRCUMFERENCE_M = 1.932f;
    constexpr float FINAL_DRIVE_RATIO    = 4.067f;
    constexpr float GEAR_RATIOS[5]       = { 3.909f, 2.238f, 1.520f, 1.156f, 0.919f };
    constexpr float GEAR_MATCH_TOLERANCE = 0.25f; // 25% tolerance so closest gear 1..5 always matches
}
