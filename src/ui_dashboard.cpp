#include "ui_dashboard.h"

#ifndef UNIT_TEST_HOST
#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "board_jc3248w535.h"
#include "vehicle_fiat_idea.h"
#include "dtc_lookup.h"
#include "fiat_logo.h"
#include "bg_carbon.h"
#include "bg_carbon_pure.h"
#include "bg_carbon_pure_italia.h"

namespace {
    // Dark cockpit palette: pure black edges + subtle carbon/glow + elevated slate cards
    constexpr uint16_t COL_BG         = 0x0000; // #000000 Pure Black
    constexpr uint16_t COL_GRID       = 0x0861; // #0C1014 Subtle grid
    constexpr uint16_t COL_CARD_BG    = 0x08C4; // #0E1722 Elevated dark navy-slate
    constexpr uint16_t COL_CARD_EDGE  = 0x29CA; // #2A3950 Crisp card border
    constexpr uint16_t COL_TRACK_DIM  = 0x18E4; // #181E28 Dim track
    constexpr uint16_t COL_CYAN       = 0x073F; // #00E5FF
    constexpr uint16_t COL_CYAN_DIM   = 0x0390; // #007280
    constexpr uint16_t COL_RED        = 0xF9A4; // #FF3322
    constexpr uint16_t COL_RED_DARK   = 0x6000; // #600000
    constexpr uint16_t COL_FIAT_RED   = 0xB800; // #B80000
    constexpr uint16_t COL_AMBER      = 0xF524; // #F5A623
    constexpr uint16_t COL_GREEN      = 0x2F2B; // #2CE65C
    constexpr uint16_t COL_WHITE      = 0xFFFF;
    constexpr uint16_t COL_SILVER     = 0xC618; // #C0C4C8
    constexpr uint16_t COL_MUTED      = 0x8452; // #828A96

    constexpr float DEG2RAD = 0.017453292519943295f;

    void formatThousands(int val, char* buf, size_t len) {
        if (val >= 1000) {
            std::snprintf(buf, len, "%d,%03d", val / 1000, val % 1000);
        } else {
            std::snprintf(buf, len, "%d", val);
        }
    }

    void formatDuration(uint32_t totalSec, char* buf, size_t len) {
        uint32_t h = totalSec / 3600;
        uint32_t m = (totalSec % 3600) / 60;
        std::snprintf(buf, len, "%uh %02um", static_cast<unsigned>(h), static_cast<unsigned>(m));
    }

    inline uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
        if (alpha == 0)   return bg;
        if (alpha == 255) return fg;
        uint32_t inv = 255 - alpha;
        uint32_t r = (((fg >> 11) & 0x1F) * alpha + ((bg >> 11) & 0x1F) * inv) / 255;
        uint32_t g = (((fg >> 5)  & 0x3F) * alpha + ((bg >> 5)  & 0x3F) * inv) / 255;
        uint32_t b = (( fg        & 0x1F) * alpha + ( bg        & 0x1F) * inv) / 255;
        return static_cast<uint16_t>((r << 11) | (g << 5) | b);
    }

    // 2x supersampled offscreen canvas for anti-aliased U8g2 text rendering
    class SmoothText2x : public Arduino_GFX {
    public:
        static constexpr int16_t MAX_W = 420;
        static constexpr int16_t MAX_H = 110;

        SmoothText2x() : Arduino_GFX(MAX_W, MAX_H) {
            _buf = static_cast<uint8_t*>(ps_malloc(MAX_W * MAX_H));
            if (!_buf) _buf = static_cast<uint8_t*>(malloc(MAX_W * MAX_H));
        }

        bool begin(int32_t = GFX_NOT_DEFINED) override { return _buf != nullptr; }

        void writePixelPreclipped(int16_t x, int16_t y, uint16_t color) override {
            if (_buf && x >= 0 && x < MAX_W && y >= 0 && y < MAX_H) {
                _buf[y * MAX_W + x] = (color != 0) ? 1 : 0;
            }
        }

        void clearBox(int16_t w, int16_t h) {
            if (!_buf) return;
            int16_t cw = std::min(w, MAX_W);
            int16_t ch = std::min(h, MAX_H);
            for (int16_t y = 0; y < ch; ++y) {
                std::memset(_buf + y * MAX_W, 0, cw);
            }
        }

        void drawCenteredAA(Arduino_Canvas* dst, const char* text, int cx, int baselineY,
                            const uint8_t* font2x, uint16_t fg, uint16_t bg) {
            if (!_buf) return;
            setUTF8Print(true);
            setFont(font2x);
            int16_t x1, y1;
            uint16_t w2, h2;
            getTextBounds(text, 10, 80, &x1, &y1, &w2, &h2);
            int16_t boxW = std::min<int16_t>(MAX_W, static_cast<int16_t>(w2 + 24));
            int16_t boxH = MAX_H;
            clearBox(boxW, boxH);

            setTextColor(1);
            setCursor(10, 80);
            print(text);

            int dstW = (w2 + 1) / 2;
            int startDstX = cx - dstW / 2;
            int srcOriginX = x1;
            int srcBaselineY = 80;

            for (int sy = 0; sy < boxH - 1; sy += 2) {
                int dy = baselineY + (sy - srcBaselineY) / 2;
                if (dy < 0 || dy >= UI_HEIGHT) continue;
                for (int sx = srcOriginX & ~1; sx < std::min<int>(boxW - 1, srcOriginX + static_cast<int>(w2) + 4); sx += 2) {
                    uint8_t sum = _buf[sy * MAX_W + sx] +
                                  _buf[sy * MAX_W + sx + 1] +
                                  _buf[(sy + 1) * MAX_W + sx] +
                                  _buf[(sy + 1) * MAX_W + sx + 1];
                    if (sum == 0) continue;
                    int dx = startDstX + (sx - srcOriginX) / 2;
                    if (dx >= 0 && dx < UI_WIDTH) {
                        uint8_t alpha = static_cast<uint8_t>(sum * 63 + (sum == 4 ? 3 : 0));
                        dst->writePixelPreclipped(dx, dy, blend565(fg, bg, alpha));
                    }
                }
            }
        }

    private:
        uint8_t* _buf = nullptr;
    };

    SmoothText2x* g_smoothText = nullptr;
} // namespace

bool DashboardUI::begin() {
    pinMode(PIN_GFX_BL, OUTPUT);
    analogWrite(PIN_GFX_BL, 255);

    _bus = new Arduino_ESP32QSPI(
        PIN_QSPI_CS, PIN_QSPI_CLK,
        PIN_QSPI_D0, PIN_QSPI_D1, PIN_QSPI_D2, PIN_QSPI_D3
    );

    _panel = new Arduino_AXS15231B(
        _bus, GFX_NOT_DEFINED, 0, false, PANEL_NATIVE_W, PANEL_NATIVE_H
    );

    // Canvas in PSRAM with software rotation(1) -> 480x320 landscape
    _canvas = new Arduino_Canvas(PANEL_NATIVE_W, PANEL_NATIVE_H, _panel, 0, 0, 1);
    if (!_canvas->begin()) {
        return false;
    }

    _canvas->setUTF8Print(true);

    if (!g_smoothText) {
        g_smoothText = new SmoothText2x();
        g_smoothText->begin();
    }

    Preferences prefs;
    if (prefs.begin("ideadash", true)) {
        _bgIdx = prefs.getUChar("bg", 0) % 3;
        prefs.end();
    }

    // Initialize capacitive touch I2C at 400kHz (polling mode, no INT gating)
    Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL);
    Wire.setClock(400000);
    pinMode(PIN_TOUCH_INT, INPUT_PULLUP);
    pinMode(PIN_TOUCH_RST, OUTPUT);
    digitalWrite(PIN_TOUCH_RST, LOW);
    delay(50);
    digitalWrite(PIN_TOUCH_RST, HIGH);
    delay(120);

    _canvas->fillScreen(COL_BG);
    _canvas->flush();
    return true;
}

void DashboardUI::setBrightness(uint8_t level) {
    analogWrite(PIN_GFX_BL, level);
}

void DashboardUI::cycleBrightness() {
    static constexpr uint8_t LEVELS[3] = { 255, 115, 38 };
    _brightnessIdx = (_brightnessIdx + 1) % 3;
    setBrightness(LEVELS[_brightnessIdx]);
    _brightToastUntil = millis() + 1500;
    Serial.printf("[UI] Brightness preset -> %u (%u/255)\n", _brightnessIdx, LEVELS[_brightnessIdx]);
}

void DashboardUI::cycleBackground() {
    _bgIdx = (_bgIdx + 1) % 3;
    _bgToastUntil = millis() + 1500;
    Preferences prefs;
    if (prefs.begin("ideadash", false)) {
        prefs.putUChar("bg", _bgIdx);
        prefs.end();
    }
    Serial.printf("[UI] Background preset -> %u\n", _bgIdx);
}

bool DashboardUI::readTouchPoint(int16_t& x, int16_t& y) {
    static const uint8_t cmd[8] = {0xB5, 0xAB, 0xA5, 0x5A, 0x00, 0x00, 0x00, 0x08};
    Wire.beginTransmission(TOUCH_I2C_ADDR);
    Wire.write(cmd, sizeof(cmd));
    if (Wire.endTransmission(false) != 0) {
        return false;
    }

    uint8_t buf[8] = {0};
    if (Wire.requestFrom(TOUCH_I2C_ADDR, static_cast<uint8_t>(8)) != 8) {
        return false;
    }
    for (int i = 0; i < 8; ++i) {
        buf[i] = Wire.read();
    }

    uint8_t points = buf[1];
    if (points == 0 || points > 5) {
        return false;
    }

    int16_t rawX = ((buf[2] & 0x0F) << 8) | buf[3];
    int16_t rawY = ((buf[4] & 0x0F) << 8) | buf[5];
    if (rawX == 0 && rawY == 0) {
        return false;
    }

    // Map portrait (320x480) to landscape rotation(1) (480x320)
    x = rawY;
    y = (PANEL_NATIVE_W - 1) - rawX;
    if (x < 0) x = 0;
    if (x >= UI_WIDTH) x = UI_WIDTH - 1;
    if (y < 0) y = 0;
    if (y >= UI_HEIGHT) y = UI_HEIGHT - 1;
    return true;
}

TouchAction DashboardUI::pollTouch(ScreenId currentScreen) {
    int16_t tx = 0, ty = 0;
    bool pressed = readTouchPoint(tx, ty);
    uint32_t now = millis();

    if (pressed) {
        if (!_touchActive) {
            _touchActive    = true;
            _swipeTriggered = false;
            _startX = _lastX = tx;
            _startY = _lastY = ty;
        } else {
            _lastX = tx;
            _lastY = ty;

            if (!_swipeTriggered && (now - _lastActionMs > 300)) {
                int16_t dx = _lastX - _startX;
                int16_t dy = _lastY - _startY;
                if (std::abs(dy) >= 50 && std::abs(dy) > std::abs(dx)) {
                    _swipeTriggered = true;
                    _lastActionMs   = now;
                    Serial.printf("[Touch] Swipe VERTICAL (dy=%d) -> BRIGHTNESS\n", dy);
                    return TouchAction::CYCLE_BRIGHTNESS;
                }
                if (dx <= -55) {
                    _swipeTriggered = true;
                    _selectedDtcIdx = -1;
                    _lastActionMs   = now;
                    Serial.printf("[Touch] Swipe LEFT (dx=%d) -> NEXT\n", dx);
                    return TouchAction::NEXT_SCREEN;
                }
                if (dx >= 55) {
                    _swipeTriggered = true;
                    _selectedDtcIdx = -1;
                    _lastActionMs   = now;
                    Serial.printf("[Touch] Swipe RIGHT (dx=%d) -> PREV\n", dx);
                    return TouchAction::PREV_SCREEN;
                }
            }
        }
        return TouchAction::NONE;
    }

    // Finger released
    if (_touchActive) {
        _touchActive = false;
        if (_swipeTriggered || (now - _lastActionMs <= 250)) {
            return TouchAction::NONE;
        }

        int16_t dx = _lastX - _startX;
        int16_t dy = _lastY - _startY;
        if (std::abs(dx) < 25 && std::abs(dy) < 25) {
            _lastActionMs = now;
            Serial.printf("[Touch] Tap at (%d, %d)\n", _lastX, _lastY);

            if (currentScreen == ScreenId::DIAGNOSTICS) {
                if (_selectedDtcIdx >= 0) {
                    _selectedDtcIdx = -1;
                    return TouchAction::NONE;
                }
                if (_lastX < 240 && _lastY > 255) {
                    return TouchAction::CLEAR_DTCS;
                }
                if (_lastX >= 18 && _lastX <= 236 && _lastY >= 78 && _lastY < 258) {
                    _selectedDtcIdx = static_cast<int8_t>((_lastY - 78) / 60);
                    return TouchAction::NONE;
                }
            }
            if (currentScreen == ScreenId::TRIP_COMPUTER && _lastX >= 250 && _lastY >= 255) {
                if (_lastX < 324) {
                    return TouchAction::CYCLE_BACKGROUND;
                }
                if (_lastX < 395) {
                    return TouchAction::TOGGLE_SOURCE;
                }
                return TouchAction::RESET_TRIP;
            }
        }
    }

    return TouchAction::NONE;
}

void DashboardUI::drawCenteredText(const char* text, int cx, int baselineY,
                                   const uint8_t* font, uint16_t color) {
    _canvas->setFont(font);
    _canvas->setTextColor(color);
    int16_t x1, y1;
    uint16_t w, h;
    _canvas->getTextBounds(text, 0, baselineY, &x1, &y1, &w, &h);
    _canvas->setCursor(cx - static_cast<int>(w) / 2, baselineY);
    _canvas->print(text);
}

void DashboardUI::drawRightAlignedText(const char* text, int rightX, int baselineY,
                                       const uint8_t* font, uint16_t color) {
    _canvas->setFont(font);
    _canvas->setTextColor(color);
    int16_t x1, y1;
    uint16_t w, h;
    _canvas->getTextBounds(text, 0, baselineY, &x1, &y1, &w, &h);
    _canvas->setCursor(rightX - static_cast<int>(w), baselineY);
    _canvas->print(text);
}

void DashboardUI::drawPureBlackGrid() {
    uint16_t* fb = _canvas->getFramebuffer();
    if (!fb) {
        _canvas->fillScreen(COL_BG);
        return;
    }
    if (_bgIdx == 0) {
        std::memcpy(fb, BG_CARBON_BITMAP, sizeof(BG_CARBON_BITMAP));
    } else if (_bgIdx == 1) {
        std::memcpy(fb, BG_CARBON_PURE_BITMAP, sizeof(BG_CARBON_PURE_BITMAP));
    } else {
        std::memcpy(fb, BG_CARBON_PURE_ITALIA_BITMAP, sizeof(BG_CARBON_PURE_ITALIA_BITMAP));
    }
}

void DashboardUI::drawCardFrame(int x, int y, int w, int h, uint16_t borderColor) {
    _canvas->fillRoundRect(x, y, w, h, 6, COL_CARD_BG);
    _canvas->drawRoundRect(x, y, w, h, 6, borderColor);
}

void DashboardUI::drawArcSegment(int cx, int cy, int rOuter, int rInner,
                                 float startDeg, float endDeg, uint16_t color) {
    if (endDeg <= startDeg) return;

    const float rOutMin = static_cast<float>(rOuter) - 0.75f;
    const float rOutMax = static_cast<float>(rOuter) + 0.75f;
    const float rInMin  = static_cast<float>(rInner) - 0.75f;
    const float rInMax  = static_cast<float>(rInner) + 0.75f;

    const int minR2 = std::max(0, (rInner - 2) * (rInner - 2));
    const int maxR2 = (rOuter + 2) * (rOuter + 2);

    const int x0 = std::max(0, cx - rOuter - 2);
    const int x1 = std::min(UI_WIDTH - 1, cx + rOuter + 2);
    const int y0 = std::max(0, cy - rOuter - 2);
    const int y1 = std::min(UI_HEIGHT - 1, cy + rOuter + 2);

    const uint16_t bgCol = (color == COL_TRACK_DIM) ? COL_BG : COL_TRACK_DIM;
    constexpr float RAD2DEG = 57.29577951308232f;

    for (int py = y0; py <= y1; ++py) {
        int dy = py - cy;
        int dy2 = dy * dy;
        for (int px = x0; px <= x1; ++px) {
            int dx = px - cx;
            int r2 = dx * dx + dy2;
            if (r2 < minR2 || r2 > maxR2) continue;

            float deg = std::atan2(static_cast<float>(dy), static_cast<float>(dx)) * RAD2DEG;
            while (deg < startDeg - 1.5f) deg += 360.0f;
            while (deg >= startDeg + 360.0f) deg -= 360.0f;

            if (deg < startDeg - 1.5f || deg > endDeg + 1.5f) continue;

            float r = std::sqrt(static_cast<float>(r2));

            // Radial anti-aliasing (1.5px feather on inner & outer edges)
            float covR = 1.0f;
            if (r < rInMin || r > rOutMax) continue;
            if (r < rInMax)  covR = (r - rInMin) / 1.5f;
            else if (r > rOutMin) covR = (rOutMax - r) / 1.5f;

            // Angular anti-aliasing at arc caps
            float covA = 1.0f;
            if (deg < startDeg + 1.0f) {
                covA = std::fmax(0.0f, (deg - (startDeg - 1.0f)) * 0.5f);
            } else if (deg > endDeg - 1.0f) {
                covA = std::fmax(0.0f, ((endDeg + 1.0f) - deg) * 0.5f);
            }

            float cov = std::fmax(0.0f, std::fmin(1.0f, covR * covA));
            uint8_t alpha = static_cast<uint8_t>(cov * 255.0f);
            if (alpha > 0) {
                uint16_t base = (r > static_cast<float>(rOuter)) ? COL_BG : bgCol;
                _canvas->writePixelPreclipped(px, py, blend565(color, base, alpha));
            }
        }
    }
}

// ============================================================================
// TELA 1: SPLASH / INICIALIZACAO (FIAT IDEA)
// ============================================================================
void DashboardUI::renderSplash(float progress01, const char* statusText) {
    if (!_canvas) return;
    drawPureBlackGrid();

    const int cx = UI_WIDTH / 2;

    // Real Fiat emblem bitmap (112x112 RGB565, black corners transparent)
    _canvas->draw16bitRGBBitmapWithTranColor(
        cx - FIAT_LOGO_W / 2, 42,
        const_cast<uint16_t*>(FIAT_LOGO_BITMAP),
        0x0000, FIAT_LOGO_W, FIAT_LOGO_H
    );

    drawCenteredText("I D E A", cx, 186, u8g2_font_helvB18_tf, COL_SILVER);

    // Progress bar with grid texture
    constexpr int bx = 76;
    constexpr int by = 208;
    constexpr int bw = 328;
    constexpr int bh = 22;

    _canvas->drawRoundRect(bx - 2, by - 2, bw + 4, bh + 4, 12, COL_CYAN);
    _canvas->fillRoundRect(bx, by, bw, bh, 10, COL_CARD_BG);

    for (int gx = bx + 8; gx < bx + bw - 4; gx += 10) {
        _canvas->drawFastVLine(gx, by + 2, bh - 4, COL_GRID);
    }
    _canvas->drawFastHLine(bx + 4, by + bh / 2, bw - 8, COL_GRID);

    float clamped = std::fmax(0.0f, std::fmin(1.0f, progress01));
    int fillW = static_cast<int>((bw - 6) * clamped);
    if (fillW > 8) {
        _canvas->fillRoundRect(bx + 3, by + 3, fillW, bh - 6, 8, COL_CYAN);
    }

    drawCenteredText("INICIANDO SISTEMAS...", cx, 260, u8g2_font_helvR10_tf, COL_SILVER);
    drawCenteredText(statusText, cx, 282, u8g2_font_helvR10_tf, COL_MUTED);

    _canvas->flush();
}

// ============================================================================
// DISPATCHER
// ============================================================================
void DashboardUI::render(const TelemetryData& data, ScreenId screen) {
    if (!_canvas) return;

    switch (screen) {
        case ScreenId::DASHBOARD:
            renderDashboard(data);
            break;
        case ScreenId::DIAGNOSTICS:
            renderDiagnostics(data);
            break;
        case ScreenId::TRIP_COMPUTER:
            renderTripComputer(data);
            break;
        default:
            renderDashboard(data);
            break;
    }

    // DTC clear feedback toast (2.5s) or brightness/background toast overlay
    if (data.dtcClearStatus != DtcClearStatus::NONE &&
        (millis() - data.dtcClearFeedbackMs < 2500)) {
        uint16_t col = COL_CYAN;
        const char* msg = "APAGANDO CODIGOS...";
        if (data.dtcClearStatus == DtcClearStatus::SUCCESS) {
            col = COL_GREEN;
            msg = "CODIGOS APAGADOS COM SUCESSO!";
        } else if (data.dtcClearStatus == DtcClearStatus::FAILED) {
            col = COL_RED;
            msg = "FALHA! DESLIGUE O MOTOR (CHAVE ON)";
        }
        drawCardFrame(90, 8, 300, 26, col);
        drawCenteredText(msg, 240, 25, u8g2_font_helvB08_tf, COL_WHITE);
    } else if (millis() < _bgToastUntil) {
        static const char* BG_LABELS[3] = {
            "FUNDO: CARBONO + ITALIA",
            "FUNDO: CARBONO PURO",
            "FUNDO: CARBONO PURO + ITALIA"
        };
        drawCardFrame(115, 8, 250, 24, COL_CYAN);
        drawCenteredText(BG_LABELS[_bgIdx], 240, 24, u8g2_font_helvB08_tf, COL_WHITE);
    } else if (millis() < _brightToastUntil) {
        static const char* LABELS[3] = {
            "BRILHO: 100% (DIA)",
            "BRILHO: 45% (TARDE)",
            "BRILHO: 15% (NOITE)"
        };
        drawCardFrame(145, 8, 190, 24, COL_CYAN);
        drawCenteredText(LABELS[_brightnessIdx], 240, 24, u8g2_font_helvB08_tf, COL_WHITE);
    }

    _canvas->flush();
}

// ============================================================================
// TELA 2 & 3: DASHBOARD PRINCIPAL (NORMAL + ALERTA REDLINE/TEMPERATURA)
// ============================================================================
void DashboardUI::renderDashboard(const TelemetryData& data) {
    drawPureBlackGrid();

    const bool tempAlert = (!std::isnan(data.coolantTempC) &&
                            data.coolantTempC >= VehicleConfig::COOLANT_WARN_C);

    drawSpeedReadout(data.speedKmh);
    drawCenterColumn(data, tempAlert);
    drawRightCards(data, tempAlert);

    // Peripheral top shift-light bar above 5,500 RPM (flashes >= 6,300 RPM)
    if (data.rpm >= VehicleConfig::RPM_REDLINE_WARN) {
        float norm = static_cast<float>(data.rpm - VehicleConfig::RPM_REDLINE_WARN) /
                     static_cast<float>(VehicleConfig::RPM_REDLINE - VehicleConfig::RPM_REDLINE_WARN);
        norm = std::fmax(0.15f, std::fmin(1.0f, norm));
        bool flashOn = (data.rpm < 6300) || ((millis() / 90) % 2 == 0);
        if (flashOn) {
            int barW = static_cast<int>(UI_WIDTH * norm);
            uint16_t barCol = (data.rpm >= 6200) ? COL_RED : COL_AMBER;
            _canvas->fillRect((UI_WIDTH - barW) / 2, 0, barW, 4, barCol);
        }
    }

    // Subtle BLE/OBD connection status dot at top-left (green=data ok, amber=waiting)
    uint16_t linkCol = data.connected ? COL_GREEN : COL_AMBER;
    _canvas->fillCircle(12, 22, 4, linkCol);
}

void DashboardUI::drawTurnSignals(bool left, bool right) {
    uint16_t cL = left  ? COL_GREEN : COL_TRACK_DIM;
    uint16_t cR = right ? COL_GREEN : COL_TRACK_DIM;

    _canvas->fillTriangle(26, 22, 38, 14, 38, 30, cL);
    _canvas->fillRect(38, 18, 8, 8, cL);

    _canvas->fillTriangle(86, 22, 74, 14, 74, 30, cR);
    _canvas->fillRect(66, 18, 8, 8, cR);
}

void DashboardUI::drawRpmGauge(int rpm, bool redAlert) {
    constexpr int cx = 114;
    constexpr int cy = 164;
    constexpr int rOuter = 104;
    constexpr int rInner = 90;
    constexpr float startDeg = 135.0f;
    constexpr float sweepDeg = 270.0f;

    // Background track + outer subtle rim
    _canvas->drawCircle(cx, cy, rOuter + 5, redAlert ? COL_RED_DARK : COL_CARD_EDGE);
    drawArcSegment(cx, cy, rOuter, rInner, startDeg, startDeg + sweepDeg, COL_TRACK_DIM);

    float redStartDeg   = startDeg + sweepDeg * (static_cast<float>(VehicleConfig::RPM_REDLINE_WARN) / VehicleConfig::RPM_MAX);
    float whiteStartDeg = startDeg + sweepDeg * (static_cast<float>(VehicleConfig::RPM_WHITE_START) / VehicleConfig::RPM_MAX);
    drawArcSegment(cx, cy, rOuter + 2, rOuter, redStartDeg, startDeg + sweepDeg, COL_RED);

    int clampedRpm = std::max(0, std::min(rpm, VehicleConfig::RPM_MAX));
    float activeEndDeg = startDeg + sweepDeg * (static_cast<float>(clampedRpm) / VehicleConfig::RPM_MAX);

    if (activeEndDeg > startDeg) {
        float seg1End = std::fmin(activeEndDeg, whiteStartDeg);
        if (seg1End > startDeg) {
            drawArcSegment(cx, cy, rOuter, rInner, startDeg, seg1End, COL_CYAN);
        }
        if (activeEndDeg > whiteStartDeg) {
            float seg2End = std::fmin(activeEndDeg, redStartDeg);
            if (seg2End > whiteStartDeg) {
                drawArcSegment(cx, cy, rOuter, rInner, whiteStartDeg, seg2End, COL_WHITE);
            }
        }
        if (activeEndDeg > redStartDeg) {
            drawArcSegment(cx, cy, rOuter, rInner, redStartDeg, activeEndDeg, COL_RED);
        }
    }

    // Scale ticks and numbers (0..8)
    _canvas->setFont(u8g2_font_helvB10_tf);
    for (int i = 0; i <= 8; ++i) {
        float deg = startDeg + (sweepDeg * i) / 8.0f;
        float rad = deg * DEG2RAD;
        int tx1 = cx + static_cast<int>(std::cos(rad) * (rInner - 2));
        int ty1 = cy + static_cast<int>(std::sin(rad) * (rInner - 2));
        int tx2 = cx + static_cast<int>(std::cos(rad) * (rInner - 9));
        int ty2 = cy + static_cast<int>(std::sin(rad) * (rInner - 9));
        uint16_t tickCol = (i >= 6) ? COL_RED : COL_SILVER;
        _canvas->drawLine(tx1, ty1, tx2, ty2, tickCol);

        int lx = cx + static_cast<int>(std::cos(rad) * (rInner - 21)) - 4;
        int ly = cy + static_cast<int>(std::sin(rad) * (rInner - 21)) + 5;
        _canvas->setTextColor(tickCol);
        _canvas->setCursor(lx, ly);
        _canvas->print(i);
    }
}

void DashboardUI::drawSpeedReadout(int speedKmh) {
    // Centered between screen left edge (0) and right cards (x=298) -> cx=149
    constexpr int cx = 149;

    if (speedKmh < 0) {
        drawCenteredText("--", cx, 178, u8g2_font_helvB24_tf, COL_MUTED);
    } else {
        char spdBuf[8];
        std::snprintf(spdBuf, sizeof(spdBuf), "%d", speedKmh);
        drawCenteredText(spdBuf, cx, 190, u8g2_font_logisoso92_tn, COL_WHITE);
    }
    drawCenteredText("km/h", cx, 218, u8g2_font_helvB14_tf, COL_CYAN);
    drawCenteredText("VELOCIDADE", cx, 238, u8g2_font_helvR10_tf, COL_MUTED);
}

void DashboardUI::drawCenterColumn(const TelemetryData& data, bool tempAlert) {
    // 1. Luz de Injecao (Check Engine / MIL) icon
    uint16_t milCol = (data.milOn || tempAlert) ? COL_AMBER : COL_TRACK_DIM;
    _canvas->fillRect(212, 13, 10, 2, milCol);
    _canvas->drawFastVLine(217, 15, 3, milCol);
    _canvas->drawRoundRect(209, 18, 16, 10, 2, milCol);
    _canvas->drawFastVLine(206, 20, 6, milCol);
    _canvas->drawFastHLine(206, 23, 3, milCol);
    _canvas->drawFastVLine(227, 19, 8, milCol);
    _canvas->drawFastHLine(225, 23, 2, milCol);

    // 2. Indicador do Airbag icon (below Check Engine)
    uint16_t abCol = data.airbagOn ? COL_RED : COL_TRACK_DIM;
    _canvas->fillCircle(213, 40, 3, abCol);
    _canvas->fillCircle(222, 42, 4, abCol);
    _canvas->drawLine(213, 44, 210, 52, abCol);
    _canvas->drawLine(214, 44, 211, 52, abCol);
    _canvas->drawLine(215, 44, 212, 52, abCol);
    _canvas->drawLine(210, 52, 222, 52, abCol);
    _canvas->drawLine(210, 53, 222, 53, abCol);
    _canvas->drawLine(212, 45, 217, 51, COL_BG);

    // 3. Dualogic selector (sem P: apenas R / N / D)
    struct ModeItem { DualogicMode mode; const char* label; };
    const ModeItem items[3] = {
        { DualogicMode::MODE_R, "R" },
        { DualogicMode::MODE_N, "N" },
        { DualogicMode::MODE_D, "D" }
    };
    _canvas->setFont(u8g2_font_helvB12_tf);
    for (int i = 0; i < 3; ++i) {
        int mx = 256;
        int my = 24 + i * 20;
        bool active = (data.driveMode == items[i].mode) ||
                      (items[i].mode == DualogicMode::MODE_D && data.driveMode == DualogicMode::MODE_M);
        if (active) {
            _canvas->drawRoundRect(mx - 5, my - 14, 20, 17, 3, COL_CYAN);
            _canvas->setTextColor(COL_WHITE);
        } else {
            _canvas->setTextColor(COL_MUTED);
        }
        _canvas->setCursor(mx, my);
        _canvas->print(items[i].label);
    }

    // 4. Compact Gear Box at bottom-center (aligned under selector)
    constexpr int gx = 232;
    constexpr int gy = 254;
    constexpr int gw = 42;
    constexpr int gh = 40;
    drawCardFrame(gx, gy, gw, gh, COL_WHITE);

    char gearBuf[4];
    if (data.gear < 0)       std::snprintf(gearBuf, sizeof(gearBuf), "R");
    else if (data.gear == 0) std::snprintf(gearBuf, sizeof(gearBuf), "N");
    else                     std::snprintf(gearBuf, sizeof(gearBuf), "%d", data.gear);

    drawCenteredText(gearBuf, gx + gw / 2, gy + 30, u8g2_font_helvB18_tf, COL_WHITE);
    drawCenteredText("MARCHA", gx + gw / 2, gy + gh + 14, u8g2_font_helvR08_tf, COL_MUTED);
}

void DashboardUI::drawRightCards(const TelemetryData& data, bool tempAlert) {
    constexpr int x      = 298;
    constexpr int w      = 174;
    constexpr int h      = 54;
    constexpr int gap    = 7;
    constexpr int rightX = x + w - 10;
    constexpr int barX   = x + 46;
    constexpr int barW   = w - 56; // 118px

    char buf[32];

    auto drawHudAccent = [&](int cy, uint16_t accentCol, bool doubleBorder) {
        _canvas->fillRoundRect(x + 3, cy + 8, 3, h - 16, 1, accentCol);
        if (doubleBorder) {
            _canvas->drawRoundRect(x + 1, cy + 1, w - 2, h - 2, 5, accentCol);
        }
    };

    // 1. RPM (Shift-light segmentado 16 blocos + ícone tacômetro)
    int y = 10;
    const bool hasRpm   = (data.rpm >= 0);
    const bool redAlert = (hasRpm && data.rpm >= VehicleConfig::RPM_REDLINE_WARN);
    drawCardFrame(x, y, w, h, redAlert ? COL_RED : COL_CARD_EDGE);
    drawHudAccent(y, redAlert ? COL_RED : COL_CYAN, redAlert);

    // Mini tachometer icon
    _canvas->drawCircle(x + 24, y + 24, 10, redAlert ? COL_RED : COL_CYAN);
    _canvas->drawLine(x + 24, y + 24, x + 31, y + 17, COL_WHITE);

    if (hasRpm) {
        formatThousands(std::min(data.rpm, VehicleConfig::RPM_MAX), buf, sizeof(buf));
        drawRightAlignedText(buf, rightX, y + 22, u8g2_font_helvB14_tf, redAlert ? COL_RED : COL_CYAN);
    } else {
        drawRightAlignedText("--", rightX, y + 22, u8g2_font_helvB14_tf, COL_MUTED);
    }

    // 16-segment shift-light bar (ciano -> branco -> vermelho)
    constexpr int rpmSegs = 16;
    constexpr int segGap  = 2;
    const int segW        = (barW - (rpmSegs - 1) * segGap) / rpmSegs;
    const int clampedRpm  = hasRpm ? std::min(data.rpm, VehicleConfig::RPM_MAX) : 0;
    const int activeSegs  = hasRpm ? static_cast<int>((static_cast<float>(clampedRpm) / VehicleConfig::RPM_MAX) * rpmSegs + 0.5f) : 0;

    for (int s = 0; s < rpmSegs; ++s) {
        int segRpm = ((s + 1) * VehicleConfig::RPM_MAX) / rpmSegs;
        uint16_t segCol = COL_TRACK_DIM;
        if (s < activeSegs) {
            if (segRpm <= VehicleConfig::RPM_WHITE_START)      segCol = COL_CYAN;
            else if (segRpm <= VehicleConfig::RPM_REDLINE_WARN) segCol = COL_WHITE;
            else                                               segCol = COL_RED;
        }
        _canvas->fillRoundRect(barX + s * (segW + segGap), y + 29, segW, 8, 1, segCol);
    }

    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_MUTED);
    _canvas->setCursor(barX, y + 48);
    _canvas->print("0   4   6   8");
    drawRightAlignedText("RPM", rightX, y + 48, u8g2_font_helvR08_tf, COL_MUTED);

    // 2. TEMP. AGUA
    y += h + gap;
    const bool hasCool = !std::isnan(data.coolantTempC);
    uint16_t coolCol   = tempAlert ? COL_RED : COL_CYAN;
    drawCardFrame(x, y, w, h, tempAlert ? COL_RED : COL_CARD_EDGE);
    drawHudAccent(y, coolCol, tempAlert);

    // Thermometer + water wave icon
    _canvas->drawCircle(x + 23, y + 27, 5, coolCol);
    _canvas->drawRoundRect(x + 21, y + 12, 4, 13, 2, coolCol);
    _canvas->drawLine(x + 14, y + 36, x + 20, y + 34, coolCol);
    _canvas->drawLine(x + 20, y + 34, x + 26, y + 36, coolCol);
    _canvas->drawLine(x + 26, y + 36, x + 32, y + 34, coolCol);

    if (hasCool) {
        std::snprintf(buf, sizeof(buf), "%.0f °C", data.coolantTempC);
        drawRightAlignedText(buf, rightX, y + 22, u8g2_font_helvB14_tf, tempAlert ? COL_RED : COL_WHITE);
    } else {
        drawRightAlignedText("-- °C", rightX, y + 22, u8g2_font_helvB14_tf, COL_MUTED);
    }

    float normCool = hasCool ? ((data.coolantTempC - VehicleConfig::COOLANT_MIN_BAR) /
                                (VehicleConfig::COOLANT_MAX_BAR - VehicleConfig::COOLANT_MIN_BAR)) : 0.0f;
    normCool = std::fmax(0.0f, std::fmin(1.0f, normCool));
    _canvas->fillRoundRect(barX, y + 29, barW, 6, 3, COL_TRACK_DIM);
    if (normCool > 0.0f) {
        _canvas->fillRoundRect(barX, y + 29, static_cast<int>(barW * normCool), 6, 3, coolCol);
    }

    drawRightAlignedText("TEMP. ÁGUA", rightX, y + 48, u8g2_font_helvR08_tf, COL_MUTED);

    // 3. TEMP. AR ADM.
    y += h + gap;
    const bool hasIat  = !std::isnan(data.intakeTempC);
    const bool iatWarm = (hasIat && data.intakeTempC >= 50.0f);
    uint16_t iatCol = iatWarm ? COL_AMBER : COL_CYAN;
    drawCardFrame(x, y, w, h, COL_CARD_EDGE);
    drawHudAccent(y, iatCol, false);

    // Air thermometer + flow lines icon
    _canvas->drawCircle(x + 21, y + 31, 5, iatCol);
    _canvas->drawRoundRect(x + 19, y + 13, 4, 15, 2, iatCol);
    _canvas->drawFastHLine(x + 26, y + 16, 7, iatCol);
    _canvas->drawFastHLine(x + 26, y + 21, 9, iatCol);
    _canvas->drawFastHLine(x + 26, y + 26, 6, iatCol);

    if (hasIat) {
        std::snprintf(buf, sizeof(buf), "%.0f °C", data.intakeTempC);
        drawRightAlignedText(buf, rightX, y + 22, u8g2_font_helvB14_tf, COL_WHITE);
    } else {
        drawRightAlignedText("-- °C", rightX, y + 22, u8g2_font_helvB14_tf, COL_MUTED);
    }

    float normIat = hasIat ? std::fmax(0.0f, std::fmin(1.0f, data.intakeTempC / 80.0f)) : 0.0f;
    _canvas->fillRoundRect(barX, y + 29, barW, 6, 3, COL_TRACK_DIM);
    if (normIat > 0.0f) {
        _canvas->fillRoundRect(barX, y + 29, static_cast<int>(barW * normIat), 6, 3, iatCol);
    }

    drawRightAlignedText("TEMP. AR ADM.", rightX, y + 48, u8g2_font_helvR08_tf, COL_MUTED);

    // 4. BORBOLETA (%)
    y += h + gap;
    const bool hasTps = !std::isnan(data.throttlePct);
    drawCardFrame(x, y, w, h, COL_CARD_EDGE);
    drawHudAccent(y, COL_CYAN, false);

    // Throttle body butterfly icon
    _canvas->drawCircle(x + 24, y + 25, 10, COL_CYAN);
    _canvas->drawLine(x + 17, y + 31, x + 31, y + 19, COL_WHITE);

    if (hasTps) {
        std::snprintf(buf, sizeof(buf), "%.0f%%", data.throttlePct);
        drawRightAlignedText(buf, rightX, y + 22, u8g2_font_helvB14_tf, COL_WHITE);
    } else {
        drawRightAlignedText("--%", rightX, y + 22, u8g2_font_helvB14_tf, COL_MUTED);
    }

    constexpr int tpsSegs = 14;
    const int tpsSegW     = (barW - (tpsSegs - 1) * 2) / tpsSegs;
    const int activeTps   = hasTps ? static_cast<int>((data.throttlePct / 100.0f) * tpsSegs + 0.5f) : 0;
    for (int s = 0; s < tpsSegs; ++s) {
        uint16_t sc = (s < activeTps) ? COL_CYAN : COL_TRACK_DIM;
        _canvas->fillRoundRect(barX + s * (tpsSegW + 2), y + 29, tpsSegW, 7, 1, sc);
    }

    drawRightAlignedText("BORBOLETA (%)", rightX, y + 48, u8g2_font_helvR08_tf, COL_MUTED);

    // 5. BATERIA
    y += h + gap;
    const bool hasBatt  = !std::isnan(data.batteryVoltage);
    const bool battLow  = (hasBatt && data.batteryVoltage < VehicleConfig::BATT_LOW_V);
    const bool battHigh = (hasBatt && data.batteryVoltage >= VehicleConfig::BATT_HIGH_V);
    uint16_t battCol    = battHigh ? COL_RED : (battLow ? COL_AMBER : COL_CYAN);
    drawCardFrame(x, y, w, h, (battLow || battHigh) ? battCol : COL_CARD_EDGE);
    drawHudAccent(y, battCol, battLow || battHigh);

    // Battery icon
    _canvas->drawRect(x + 13, y + 18, 22, 16, battCol);
    _canvas->fillRect(x + 17, y + 15, 4, 3, battCol);
    _canvas->fillRect(x + 27, y + 15, 4, 3, battCol);
    _canvas->drawFastHLine(x + 25, y + 25, 6, COL_WHITE);
    _canvas->drawFastVLine(x + 28, y + 22, 6, COL_WHITE);

    if (hasBatt) {
        std::snprintf(buf, sizeof(buf), "%.1f V", data.batteryVoltage);
        drawRightAlignedText(buf, rightX, y + 22, u8g2_font_helvB14_tf,
                             battLow ? COL_AMBER : (battHigh ? COL_RED : COL_WHITE));
    } else {
        drawRightAlignedText("-- V", rightX, y + 22, u8g2_font_helvB14_tf, COL_MUTED);
    }

    float normBatt = hasBatt ? std::fmax(0.0f, std::fmin(1.0f, (data.batteryVoltage - 11.0f) / 4.5f)) : 0.0f;
    _canvas->fillRoundRect(barX, y + 29, barW, 6, 3, COL_TRACK_DIM);
    if (normBatt > 0.0f) {
        _canvas->fillRoundRect(barX, y + 29, static_cast<int>(barW * normBatt), 6, 3, battCol);
    }

    drawRightAlignedText("BATERIA", rightX, y + 48, u8g2_font_helvR08_tf, COL_MUTED);
}

// ============================================================================
// TELA 4: DIAGNOSTICO & SENSORES (DTCs + TEMPERATURAS DETALHADAS)
// ============================================================================
void DashboardUI::renderDiagnostics(const TelemetryData& data) {
    drawPureBlackGrid();

    drawCenteredText("DIAGNÓSTICO & SENSORES", UI_WIDTH / 2, 26, u8g2_font_helvB14_tf, COL_WHITE);

    // Status pill
    _canvas->fillRoundRect(48, 34, 384, 18, 6, COL_CYAN);
    drawCenteredText("VERIFICAÇÃO DE SISTEMA: COMPLETA", UI_WIDTH / 2, 47,
                     u8g2_font_helvB08_tf, COL_BG);

    // Column headers
    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_SILVER);
    _canvas->setCursor(44, 70);
    _canvas->print("CÓDIGOS DE FALHA (DTC)");
    _canvas->setCursor(280, 70);
    _canvas->print("SENSORES & TEMPERATURAS");

    // Left Column: up to 3 DTC cards
    if (data.dtcs.empty()) {
        drawCardFrame(18, 82, 218, 174, COL_CYAN_DIM);
        drawCenteredText("NENHUM CÓDIGO ATIVO", 127, 170, u8g2_font_helvB10_tf, COL_CYAN);
    } else {
        for (size_t i = 0; i < data.dtcs.size() && i < 3; ++i) {
            int cy = 78 + static_cast<int>(i) * 60;
            drawCardFrame(18, cy, 218, 52, COL_RED);

            _canvas->setFont(u8g2_font_helvB10_tf);
            _canvas->setTextColor(COL_WHITE);
            _canvas->setCursor(28, cy + 20);
            _canvas->print(data.dtcs[i].code);

            _canvas->setFont(u8g2_font_helvR08_tf);
            _canvas->setTextColor(COL_SILVER);
            _canvas->setCursor(28, cy + 38);
            _canvas->print(data.dtcs[i].description);

            // Warning triangle
            _canvas->drawTriangle(216, cy + 16, 206, cy + 36, 226, cy + 36, COL_AMBER);
        }
    }

    // "LIMPAR CODIGOS" button
    drawCardFrame(18, 268, 218, 36, COL_CARD_EDGE);
    drawCenteredText("LIMPAR CÓDIGOS", 127, 291, u8g2_font_helvB10_tf, COL_MUTED);

    // Right Column: 5 sensor & temperature cards (including O2 Lambda Pre/Post-Cat)
    struct SensorItem {
        const char* label;
        const char* unit;
        uint8_t     decimals;
        float       val;
        float       maxVal;
    };
    const SensorItem sensors[5] = {
        { "PRESSÃO COLETOR:",     "kPa", 0, data.mapKpa,        105.0f },
        { "CARGA DO MOTOR:",      "%",   0, data.engineLoadPct, 100.0f },
        { "TEMP. AR ADM. (IAT):", "°C",  0, data.intakeTempC,    80.0f },
        { "SONDA PRÉ-CAT:",       "V",   2, data.o2PreV,         1.0f },
        { "SONDA PÓS-CAT:",       "V",   2, data.o2PostV,        1.0f }
    };

    char valBuf[16];
    for (int i = 0; i < 5; ++i) {
        int ty = 78 + i * 46;
        drawCardFrame(252, ty, 212, 40, COL_CYAN_DIM);

        _canvas->setFont(u8g2_font_helvR08_tf);
        _canvas->setTextColor(COL_MUTED);
        _canvas->setCursor(262, ty + 30);
        _canvas->print(sensors[i].label);

        bool hasVal = !std::isnan(sensors[i].val);
        _canvas->setFont(u8g2_font_helvB12_tf);
        _canvas->setTextColor(hasVal ? COL_WHITE : COL_MUTED);
        if (hasVal) {
            if (sensors[i].decimals == 2) {
                std::snprintf(valBuf, sizeof(valBuf), "%.2f %s", sensors[i].val, sensors[i].unit);
            } else {
                std::snprintf(valBuf, sizeof(valBuf), "%.0f %s", sensors[i].val, sensors[i].unit);
            }
        } else {
            std::snprintf(valBuf, sizeof(valBuf), "-- %s", sensors[i].unit);
        }
        _canvas->setCursor(386, ty + 24);
        _canvas->print(valBuf);

        // Mini vertical bar
        _canvas->fillRect(450, ty + 7, 6, 26, COL_TRACK_DIM);
        if (hasVal) {
            float norm = std::fmax(0.0f, std::fmin(1.0f, sensors[i].val / sensors[i].maxVal));
            int barH = static_cast<int>(26 * norm);
            _canvas->fillRect(450, ty + 33 - barH, 6, barH, COL_GREEN);
        }
    }

    // DTC detail modal overlay when user taps a DTC card
    if (_selectedDtcIdx >= 0 && _selectedDtcIdx < static_cast<int8_t>(data.dtcs.size())) {
        const DtcEntry& dtc = data.dtcs[_selectedDtcIdx];
        DtcInfo info = DtcLookup::lookup(dtc.code);

        constexpr int mx = 36, my = 62, mw = 408, mh = 196;
        _canvas->fillRoundRect(mx, my, mw, mh, 8, COL_BG);
        _canvas->drawRoundRect(mx, my, mw, mh, 8, COL_RED);
        _canvas->drawRoundRect(mx + 2, my + 2, mw - 4, mh - 4, 6, COL_AMBER);

        _canvas->setFont(u8g2_font_helvB18_tf);
        _canvas->setTextColor(COL_RED);
        _canvas->setCursor(mx + 18, my + 34);
        _canvas->print(dtc.code);

        _canvas->setFont(u8g2_font_helvB12_tf);
        _canvas->setTextColor(COL_WHITE);
        _canvas->setCursor(mx + 110, my + 32);
        _canvas->print(info.shortName);

        _canvas->drawFastHLine(mx + 16, my + 48, mw - 32, COL_CARD_EDGE);

        // Word-wrap detail text cleanly across lines (~44 chars/line)
        _canvas->setFont(u8g2_font_helvR10_tf);
        _canvas->setTextColor(COL_SILVER);
        const char* p = info.detail;
        int lineY = my + 74;
        while (*p && lineY <= my + 148) {
            char lineBuf[52];
            int len = 0;
            int lastSpace = -1;
            while (p[len] && len < 46) {
                if (p[len] == ' ') lastSpace = len;
                len++;
            }
            if (p[len] && lastSpace > 0) {
                len = lastSpace;
            }
            std::memcpy(lineBuf, p, len);
            lineBuf[len] = '\0';
            _canvas->setCursor(mx + 18, lineY);
            _canvas->print(lineBuf);
            p += len;
            while (*p == ' ') p++;
            lineY += 20;
        }

        drawCenteredText("Toque na tela para fechar", UI_WIDTH / 2, my + mh - 14,
                         u8g2_font_helvB08_tf, COL_CYAN);
    } else {
        _selectedDtcIdx = -1;
    }
}

// ============================================================================
// TELA 5: COMPUTADOR DE BORDO
// ============================================================================
void DashboardUI::renderTripComputer(const TelemetryData& data) {
    drawPureBlackGrid();

    // Header centered
    drawCenteredText("COMPUTADOR DE BORDO", UI_WIDTH / 2, 30, u8g2_font_helvB14_tf, COL_WHITE);

    // Left: Consumption arc gauge (0..20 km/L)
    constexpr int cx = 132;
    constexpr int cy = 148;
    constexpr int rOuter = 82;
    constexpr int rInner = 70;
    constexpr float startDeg = 135.0f;
    constexpr float sweepDeg = 270.0f;

    _canvas->drawCircle(cx, cy, rOuter + 5, COL_CARD_EDGE);
    drawArcSegment(cx, cy, rOuter, rInner, startDeg, startDeg + sweepDeg, COL_TRACK_DIM);

    const bool hasCons = !std::isnan(data.avgConsumptionKmL);
    float normCons = hasCons ? std::fmax(0.0f, std::fmin(1.0f, data.avgConsumptionKmL / 20.0f)) : 0.0f;
    float endDeg   = startDeg + sweepDeg * normCons;
    float lowDeg   = startDeg + sweepDeg * (6.0f / 20.0f);

    if (endDeg > startDeg) {
        drawArcSegment(cx, cy, rOuter, rInner, startDeg, std::fmin(endDeg, lowDeg), COL_RED);
        if (endDeg > lowDeg) {
            drawArcSegment(cx, cy, rOuter, rInner, lowDeg, endDeg, COL_CYAN);
        }
    }

    char buf[32];
    if (hasCons) {
        std::snprintf(buf, sizeof(buf), "%.1f", data.avgConsumptionKmL);
        if (g_smoothText) {
            g_smoothText->drawCenteredAA(_canvas, buf, cx, cy + 4, u8g2_font_logisoso50_tn, COL_CYAN, COL_BG);
        } else {
            drawCenteredText(buf, cx, cy + 4, u8g2_font_logisoso28_tn, COL_CYAN);
        }
    } else {
        drawCenteredText("--", cx, cy + 4, u8g2_font_helvB24_tf, COL_MUTED);
    }
    drawCenteredText("km/L", cx, cy + 26, u8g2_font_helvR10_tf, COL_WHITE);
    drawCenteredText("CONSUMO MÉDIO", cx, cy + 44, u8g2_font_helvR08_tf, COL_MUTED);

    // Bottom-left: AUTONOMIA card
    drawCardFrame(18, 250, 224, 54, COL_CARD_EDGE);
    _canvas->fillRoundRect(30, 264, 14, 24, 2, COL_CYAN);
    _canvas->setFont(u8g2_font_helvB14_tf);
    const bool hasRange = !std::isnan(data.rangeKm);
    _canvas->setTextColor(hasRange ? COL_WHITE : COL_MUTED);
    if (hasRange) {
        std::snprintf(buf, sizeof(buf), "%.0f km", data.rangeKm);
    } else {
        std::snprintf(buf, sizeof(buf), "-- km");
    }
    _canvas->setCursor(98, 274);
    _canvas->print(buf);

    float normRange = hasRange ? std::fmax(0.0f, std::fmin(1.0f, data.rangeKm / 600.0f)) : 0.0f;
    _canvas->fillRoundRect(56, 282, 168, 6, 3, COL_TRACK_DIM);
    if (normRange > 0.0f) {
        _canvas->fillRoundRect(56, 282, static_cast<int>(168 * normRange), 6, 3, COL_CYAN);
    }
    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_MUTED);
    _canvas->setCursor(100, 298);
    _canvas->print("AUTONOMIA");

    // Right column: 3 trip cards + 3 compact action buttons at bottom (where RESETAR DADOS was)
    char durBuf[24];
    formatDuration(data.tripTimeSec, durBuf, sizeof(durBuf));

    drawCardFrame(256, 68, 206, 52, COL_CARD_EDGE);
    _canvas->setFont(u8g2_font_helvB14_tf);
    _canvas->setTextColor(COL_WHITE);
    _canvas->setCursor(326, 94);
    _canvas->print(durBuf);
    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_MUTED);
    _canvas->setCursor(320, 112);
    _canvas->print("TEMPO DE VIAGEM");

    formatDuration(data.totalTimeSec, durBuf, sizeof(durBuf));
    drawCardFrame(256, 128, 206, 52, COL_CARD_EDGE);
    _canvas->setFont(u8g2_font_helvB14_tf);
    _canvas->setTextColor(COL_WHITE);
    _canvas->setCursor(320, 154);
    _canvas->print(durBuf);
    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_MUTED);
    _canvas->setCursor(330, 172);
    _canvas->print("TEMPO TOTAL");

    drawCardFrame(256, 188, 206, 52, COL_CARD_EDGE);
    _canvas->setFont(u8g2_font_helvB14_tf);
    const bool hasAvgSpd = !std::isnan(data.avgSpeedKmh);
    _canvas->setTextColor(hasAvgSpd ? COL_WHITE : COL_MUTED);
    if (hasAvgSpd) {
        std::snprintf(buf, sizeof(buf), "%.0f km/h", data.avgSpeedKmh);
    } else {
        std::snprintf(buf, sizeof(buf), "-- km/h");
    }
    _canvas->setCursor(326, 214);
    _canvas->print(buf);
    _canvas->setFont(u8g2_font_helvR08_tf);
    _canvas->setTextColor(COL_MUTED);
    _canvas->setCursor(314, 232);
    _canvas->print("VELOCIDADE MÉDIA");

    // Bottom-right 3 compact action buttons (FUNDO | DEMO/OBD | RESET)
    constexpr int bx0  = 256;
    constexpr int by0  = 258;
    constexpr int bw   = 64;
    constexpr int bh   = 44;
    constexpr int bgap = 7;

    drawCardFrame(bx0, by0, bw, bh, COL_CYAN);
    drawCenteredText("FUNDO", bx0 + bw / 2, by0 + 26, u8g2_font_helvB08_tf, COL_WHITE);

    const int bx1 = bx0 + bw + bgap;
    drawCardFrame(bx1, by0, bw, bh, data.simulatorActive ? COL_AMBER : COL_GREEN);
    drawCenteredText(data.simulatorActive ? "DEMO" : "OBD", bx1 + bw / 2, by0 + 26,
                     u8g2_font_helvB08_tf, data.simulatorActive ? COL_AMBER : COL_GREEN);

    const int bx2 = bx1 + bw + bgap;
    drawCardFrame(bx2, by0, bw, bh, COL_CARD_EDGE);
    drawCenteredText("RESET", bx2 + bw / 2, by0 + 26, u8g2_font_helvB08_tf, COL_SILVER);
}
#endif
