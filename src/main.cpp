#include <Arduino.h>
#include "board_jc3248w535.h"
#include "telemetry.h"
#include "obd_transport.h"
#include "ui_dashboard.h"

namespace {
    DashboardUI   ui;
    ObdTransport  obd;
    TelemetryData telemetry;

    ScreenId currentScreen = ScreenId::DASHBOARD;
    uint32_t lastFrameMs   = 0;
    constexpr uint32_t FRAME_INTERVAL_MS = 33; // ~30 FPS
} // namespace

void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println("[IdeaDash] Starting JC3248W535 Display Scan Car...");

    if (!ui.begin()) {
        Serial.println("[IdeaDash] ERROR: Failed to initialize AXS15231B display!");
        while (true) {
            delay(1000);
        }
    }

    // Connect automatically to BLE ELM327 ("OBDII", 0xFFF0, passkey 8888)
    obd.begin(DataSource::BLE_ELM327);
    Serial.println("[IdeaDash] BLE ELM327 auto-connect active (0xFFF0, passkey 8888)");

    // Tela 1: Animated Fiat Idea boot splash (~2.2s) showing real OBD status
    for (int step = 0; step <= 20; ++step) {
        float progress = static_cast<float>(step) / 20.0f;
        const char* status = (step < 10)
            ? obd.getStatusText()
            : "PERFIL: FIAT IDEA 1.6 E.TORQ";
        ui.renderSplash(progress, status);
        delay(100);
    }
}

void loop() {
    obd.loop(telemetry);

    TouchAction action = ui.pollTouch(currentScreen);
    switch (action) {
        case TouchAction::NEXT_SCREEN:
            if (currentScreen == ScreenId::DASHBOARD)          currentScreen = ScreenId::TRIP_COMPUTER;
            else if (currentScreen == ScreenId::TRIP_COMPUTER) currentScreen = ScreenId::DIAGNOSTICS;
            else                                               currentScreen = ScreenId::DASHBOARD;
            obd.setActiveScreen(currentScreen);
            if (currentScreen == ScreenId::DIAGNOSTICS) {
                obd.requestDtcs();
            }
            break;

        case TouchAction::PREV_SCREEN:
            if (currentScreen == ScreenId::DIAGNOSTICS)        currentScreen = ScreenId::TRIP_COMPUTER;
            else if (currentScreen == ScreenId::TRIP_COMPUTER) currentScreen = ScreenId::DASHBOARD;
            else                                               currentScreen = ScreenId::DIAGNOSTICS;
            obd.setActiveScreen(currentScreen);
            if (currentScreen == ScreenId::DIAGNOSTICS) {
                obd.requestDtcs();
            }
            break;

        case TouchAction::CYCLE_BRIGHTNESS:
            ui.cycleBrightness();
            break;

        case TouchAction::CYCLE_BACKGROUND:
            ui.cycleBackground();
            break;

        case TouchAction::TOGGLE_SOURCE: {
            DataSource next = (obd.getSource() == DataSource::SIMULATOR)
                ? DataSource::BLE_ELM327
                : DataSource::SIMULATOR;
            telemetry = TelemetryData{};
            obd.setSource(next);
            Serial.printf("[IdeaDash] Switched mode -> %s\n",
                          next == DataSource::SIMULATOR ? "DEMO" : "OBD-II BLE");
            break;
        }

        case TouchAction::CLEAR_DTCS:
            obd.clearDtcs(telemetry);
            break;

        case TouchAction::RESET_TRIP:
            telemetry.tripDistanceKm = 0.0f;
            telemetry.tripFuelLiters = 0.0f;
            telemetry.tripTimeSec    = 0;
            telemetry.avgConsumptionKmL = NAN;
            telemetry.rangeKm           = NAN;
            telemetry.avgSpeedKmh       = NAN;
            break;

        default:
            break;
    }

    const uint32_t now = millis();
    if (now - lastFrameMs >= FRAME_INTERVAL_MS) {
        lastFrameMs = now;
        ui.render(telemetry, currentScreen);
    }
}
