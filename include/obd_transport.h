#pragma once

#include "telemetry.h"

enum class ObdLinkState : uint8_t {
    SIMULATOR = 0,
    SCANNING,
    CONNECTING,
    AT_INIT,
    READY
};

/**
 * Manages OBD-II data acquisition from:
 *  - BLE ELM327 (NimBLE, auto-scan for FFF0/FFE0/18F0 or OBD/ELM names)
 *  - Wi-Fi ELM327 (TCP 192.168.0.10:35000)
 *  - UART ELM327 / BT-Classic-to-UART bridge (Serial1)
 *  - Built-in bench simulator fallback
 */
class ObdTransport {
public:
    void begin(DataSource preferredSource);
    void loop(TelemetryData& data);

    void setSource(DataSource src);
    void setActiveScreen(ScreenId screen) { _activeScreen = screen; }
    DataSource   getSource() const { return _source; }
    ObdLinkState getState()  const { return _state; }
    const char*  getStatusText() const;

    // On-demand diagnostic commands (Mode 03 / Mode 04)
    void requestDtcs();
    void clearDtcs(TelemetryData& data);

private:
    DataSource   _source          = DataSource::SIMULATOR;
    ObdLinkState _state           = ObdLinkState::SIMULATOR;
    ScreenId     _activeScreen    = ScreenId::DASHBOARD;
    uint32_t     _lastPollMs      = 0;
    uint32_t     _lastStepMs      = 0;
    uint8_t      _pidIndex        = 0;
    uint8_t      _atStep          = 0;
    bool         _awaitingPrompt  = false;
    bool         _ecuSleeping     = false;
    bool         _pendingDtcRead  = false;
    bool         _pendingDtcClear = false;
    uint32_t     _lastTripTickMs  = 0;

    void stepAtInit();
    void pollNextPid();
    bool sendCommand(const char* cmd);
    bool tryConnectBle();
};
