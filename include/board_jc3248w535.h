#pragma once

/**
 * Hardware Pinout for Guition JC3248W535 (ESP32-S3-WROOM-1)
 * 3.5" 320x480 IPS QSPI Display + Capacitive Touch (AXS15231B)
 */

// --- Backlight ---
constexpr int PIN_GFX_BL   = 1;

// --- QSPI Display (AXS15231B) ---
constexpr int PIN_QSPI_CS  = 45;
constexpr int PIN_QSPI_CLK = 47;
constexpr int PIN_QSPI_D0  = 21;
constexpr int PIN_QSPI_D1  = 48;
constexpr int PIN_QSPI_D2  = 40;
constexpr int PIN_QSPI_D3  = 39;

// Native panel resolution (portrait). Software rotation(1) gives 480x320 landscape.
constexpr int PANEL_NATIVE_W = 320;
constexpr int PANEL_NATIVE_H = 480;
constexpr int UI_WIDTH       = 480;
constexpr int UI_HEIGHT      = 320;

// --- Capacitive Touch (I2C - AXS15231B) ---
constexpr int     PIN_TOUCH_SDA = 4;
constexpr int     PIN_TOUCH_SCL = 8;
constexpr int     PIN_TOUCH_RST = 12;
constexpr int     PIN_TOUCH_INT = 11;
constexpr uint8_t TOUCH_I2C_ADDR = 0x3B;

// --- MicroSD (SPI) ---
constexpr int PIN_SD_CS   = 10;
constexpr int PIN_SD_MOSI = 11;
constexpr int PIN_SD_CLK  = 12;
constexpr int PIN_SD_MISO = 13;

// --- Expansion UART (e.g. for external BT-Classic-to-UART bridge or wired ELM327) ---
constexpr int PIN_EXT_UART_RX = 18;
constexpr int PIN_EXT_UART_TX = 17;
