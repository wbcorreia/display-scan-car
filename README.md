# Display Scan Car — Fiat Idea 1.6 E.torQ Dualogic

Dashboard digital automotivo (480×320) inspirado no [redline-gauge](https://github.com/moomdate/redline-gauge), construído em **PlatformIO + Arduino (C/C++)** para o display **Guition JC3248W535 (ESP32-S3)** com adaptador **ELM327 (PIC18F25K80)**.

## Hardware Alvo
- **Display:** Guition `JC3248W535` (ESP32-S3, 16 MB Flash, 8 MB OPI PSRAM, tela IPS 3.5" 320×480 QSPI `AXS15231B`, touch I²C `0x3B`).
- **Veículo:** Fiat Idea Essence Sublime 2014 — Motor 1.6 16V E.torQ (IAW 7GF) + Câmbio Dualogic.
- **OBD-II:** ELM327 `PIC18F25K80` (BLE, Wi-Fi ou UART/Serial).

> **Nota sobre Bluetooth no ESP32-S3:** O chip ESP32-S3 possui apenas **Bluetooth Low Energy (BLE 5.0)** e **Wi-Fi** — ele **não** suporta Bluetooth Clássico (SPP). Caso seu ELM327 seja apenas Bluetooth Clássico, utilize um adaptador BLE/Wi-Fi ou um ESP32 clássico como ponte UART nos pinos `GPIO 17/18` (`PIN_EXT_UART_TX/RX`).

## Estrutura do Projeto
- `platformio.ini` — Configuração ESP32-S3 + PSRAM + `Arduino_GFX` + `NimBLE-Arduino`.
- `include/board_jc3248w535.h` — Pinagem QSPI, backlight, touch I²C e UART externa.
- `include/vehicle_fiat_idea.h` — Limites de RPM, temperatura e relações de marcha do Dualogic.
- `src/elm327_parser.cpp` — Parser OBD-II Mode 01 (`010C`, `010D`, `0105`, `010F`, `0111`, `0106`, `0107`, `0101`, `ATRV`) + estimador de marcha.
- `src/obd_transport.cpp` — Transporte unificado (Simulador, BLE, Wi-Fi, UART).
- `src/ui_dashboard.cpp` — Interface 480×320 com tacômetro em arco, velocidade, marcha Dualogic e 5 cards de telemetria.
- `src/simulator.cpp` — Simulador de bancada para testar o painel sem estar no carro.

## Como Compilar e Gravar
```bash
# Compilar e gravar no JC3248W535 via USB-C
pio run -e jc3248w535 -t upload

# Abrir monitor serial
pio device monitor -b 115200
```

## Testes Unitários (Host Linux)
```bash
g++ -std=c++17 -DUNIT_TEST_HOST -Iinclude src/elm327_parser.cpp src/simulator.cpp test/test_obd_parser.cpp -o /tmp/test_obd && /tmp/test_obd
```
