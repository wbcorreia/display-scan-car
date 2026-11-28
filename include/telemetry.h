#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

enum class DualogicMode : uint8_t {
    MODE_N = 0,
    MODE_D,
    MODE_M,
    MODE_R
};

enum class DataSource : uint8_t {
    SIMULATOR = 0,
    BLE_ELM327,
    WIFI_ELM327,
    UART_ELM327
};

enum class ScreenId : uint8_t {
    SPLASH = 0,
    DASHBOARD,
    DIAGNOSTICS,
    TRIP_COMPUTER
};

enum class DtcClearStatus : uint8_t {
    NONE = 0,
    PENDING,
    SUCCESS,
    FAILED
};

struct DtcEntry {
    char code[8];
    char description[48];
};

struct TelemetryData {
    // Core engine & vehicle (-1 / NAN = no data received yet -> displays "--")
    int   rpm            = -1;
    int   speedKmh       = -1;
    float coolantTempC   = NAN;
    float batteryVoltage = NAN;
    float throttlePct    = NAN;
    float intakeTempC    = NAN;
    float mapKpa         = NAN;   // Manifold Absolute Pressure (PID 010B)
    float engineLoadPct  = NAN;   // Calculated Engine Load (PID 0104)
    float stftPct        = NAN;
    float ltftPct        = NAN;

    // Extended sensors (Diagnostics screen)
    float o2PreV         = NAN;   // Sonda Lambda Pre-Catalisador (PID 0114)
    float o2PostV        = NAN;   // Sonda Lambda Pos-Catalisador (PID 0115)

    // Transmission
    int          gear      = 0;   // 0 = Neutral, 1..5 = Forward, -1 = Reverse
    DualogicMode driveMode = DualogicMode::MODE_N;

    // Warnings & indicators
    bool milOn     = false;
    bool airbagOn  = false;
    int  dtcCount  = 0;
    bool turnLeft  = false;
    bool turnRight = false;
    std::vector<DtcEntry> dtcs;
    DtcClearStatus dtcClearStatus    = DtcClearStatus::NONE;
    uint32_t       dtcClearFeedbackMs = 0;

    // Trip computer (Metric BR: km/L, km, km/h)
    float    avgConsumptionKmL = NAN;
    float    rangeKm           = NAN;
    float    tripDistanceKm    = 0.0f;
    float    tripFuelLiters    = 0.0f;
    uint32_t tripTimeSec       = 0;
    uint32_t totalTimeSec      = 0;
    float    avgSpeedKmh       = NAN;

    // Connection state
    bool       connected       = false;
    bool       simulatorActive = false;
    DataSource source          = DataSource::BLE_ELM327;
    uint32_t   lastUpdateMs    = 0;
};
