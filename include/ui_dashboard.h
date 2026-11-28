#pragma once

#include "telemetry.h"

#ifndef UNIT_TEST_HOST
#include <U8g2lib.h>
#include <Arduino_GFX_Library.h>

enum class TouchAction : uint8_t {
    NONE = 0,
    NEXT_SCREEN,
    PREV_SCREEN,
    CYCLE_BRIGHTNESS,
    CYCLE_BACKGROUND,
    TOGGLE_SOURCE,
    CLEAR_DTCS,
    RESET_TRIP
};

class DashboardUI {
public:
    bool begin();
    void renderSplash(float progress01, const char* statusText);
    void render(const TelemetryData& data, ScreenId screen);
    void setBrightness(uint8_t level);
    void cycleBrightness();
    void cycleBackground();

    TouchAction pollTouch(ScreenId currentScreen);

private:
    Arduino_DataBus* _bus    = nullptr;
    Arduino_GFX*     _panel  = nullptr;
    Arduino_Canvas*  _canvas = nullptr;

    // Brightness & background presets (persisted in NVS)
    uint8_t  _brightnessIdx    = 0;
    uint32_t _brightToastUntil = 0;
    uint8_t  _bgIdx            = 0;
    uint32_t _bgToastUntil     = 0;
    uint32_t _lastTapReleaseMs = 0;
    int8_t   _selectedDtcIdx   = -1;

    // Swipe & tap gesture tracking
    bool     _touchActive    = false;
    bool     _swipeTriggered = false;
    int16_t  _startX         = 0;
    int16_t  _startY         = 0;
    int16_t  _lastX          = 0;
    int16_t  _lastY          = 0;
    uint32_t _lastActionMs   = 0;

    bool readTouchPoint(int16_t& x, int16_t& y);

    // Shared drawing helpers
    void drawPureBlackGrid();
    void drawCardFrame(int x, int y, int w, int h, uint16_t borderColor);
    void drawArcSegment(int cx, int cy, int rOuter, int rInner,
                        float startDeg, float endDeg, uint16_t color);
    void drawCenteredText(const char* text, int cx, int baselineY,
                          const uint8_t* font, uint16_t color);
    void drawRightAlignedText(const char* text, int rightX, int baselineY,
                              const uint8_t* font, uint16_t color);

    // Screen 2 & 3: Main Dashboard (Normal + Alert mode)
    void renderDashboard(const TelemetryData& data);
    void drawTurnSignals(bool left, bool right);
    void drawRpmGauge(int rpm, bool redAlert);
    void drawSpeedReadout(int speedKmh);
    void drawCenterColumn(const TelemetryData& data, bool tempAlert);
    void drawRightCards(const TelemetryData& data, bool tempAlert);

    // Screen 4: Diagnostics & Detailed Temperatures
    void renderDiagnostics(const TelemetryData& data);

    // Screen 5: Trip Computer
    void renderTripComputer(const TelemetryData& data);
};
#endif
