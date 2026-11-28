#include "obd_transport.h"

#ifndef UNIT_TEST_HOST
#include <Arduino.h>
#include <WiFi.h>
#include <NimBLEDevice.h>
#include <algorithm>
#include <cctype>
#include "board_jc3248w535.h"
#include "vehicle_config.h"
#include "elm327_parser.h"
#include "simulator.h"

namespace {
    // ELM327 initialization sequence for fast PIC18F25K80 <-> Fiat IAW 7GF comms
    const char* AT_INIT_CMDS[] = {
        "ATZ",   // Reset adapter
        "ATE0",  // Echo off
        "ATL0",  // Linefeeds off
        "ATS0",  // Spaces off (compact hex)
        "ATAT2", // Adaptive timing aggressive (maximum safe ECU speed)
        "ATSP0"  // Auto-detect OBD-II protocol (CAN 500k / KWP2000)
    };
    constexpr size_t AT_INIT_COUNT = sizeof(AT_INIT_CMDS) / sizeof(AT_INIT_CMDS[0]);

    // Fast loop: only RPM, Speed, and Throttle for maximum responsiveness
    const char* FAST_PIDS[] = {
        "010C", // RPM
        "010D", // Speed
        "010C", // RPM
        "0111"  // Throttle %
    };
    constexpr size_t FAST_PID_COUNT = sizeof(FAST_PIDS) / sizeof(FAST_PIDS[0]);

    // Slow loop: MAP, O2 Lambdas, temps, voltage, MIL (polled 1 every 1.2s)
    const char* SLOW_PIDS[] = {
        "010B", // MAP (for fuel consumption calculation)
        "0114", // O2 Lambda Pre-Catalyst (V)
        "0115", // O2 Lambda Post-Catalyst (V)
        "0105", // Coolant temp
        "010F", // Intake air temp
        "ATRV", // Battery voltage
        "0101"  // MIL / DTC count
    };
    constexpr size_t SLOW_PID_COUNT = sizeof(SLOW_PIDS) / sizeof(SLOW_PIDS[0]);
    uint8_t  slowPidIdx   = 0;
    uint32_t lastSlowMs   = 0;

    // Common BLE ELM327 service UUIDs
    const NimBLEUUID ELM_SVC_UUIDS[] = {
        NimBLEUUID("FFF0"),
        NimBLEUUID("FFE0"),
        NimBLEUUID("18F0")
    };

    WiFiClient   wifiClient;
    std::string  rxBuffer;
    portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;

    NimBLEClient*               bleClient = nullptr;
    NimBLERemoteCharacteristic* bleTxChar = nullptr;
    NimBLERemoteCharacteristic* bleTxAlt  = nullptr;
    NimBLERemoteCharacteristic* bleRxChar = nullptr;
    uint32_t                    lastBleScanMs = 0;
    bool                        bleUseResponse = false;
    uint32_t                    bleRxCount     = 0;
    uint8_t                     bleProbeIdx    = 0;

    class ElmBleClientCallbacks : public NimBLEClientCallbacks {
        uint32_t onPassKeyRequest() override {
            Serial.println("[OBD] BLE passkey requested -> sending 8888");
            return 8888;
        }
        bool onConfirmPIN(uint32_t pin) override {
            Serial.printf("[OBD] BLE confirm PIN: %u\n", static_cast<unsigned>(pin));
            return (pin == 8888);
        }
    };
    ElmBleClientCallbacks bleClientCallbacks;

    bool containsIgnoreCase(const std::string& haystack, const char* needle) {
        std::string h = haystack;
        std::string n = needle;
        std::transform(h.begin(), h.end(), h.begin(), ::toupper);
        std::transform(n.begin(), n.end(), n.begin(), ::toupper);
        return h.find(n) != std::string::npos;
    }

    void onBleNotify(NimBLERemoteCharacteristic*, uint8_t* pData, size_t length, bool) {
        bleRxCount += length;
        portENTER_CRITICAL(&rxMux);
        for (size_t i = 0; i < length; ++i) {
            rxBuffer.push_back(static_cast<char>(pData[i]));
        }
        portEXIT_CRITICAL(&rxMux);
    }
} // namespace

void ObdTransport::begin(DataSource preferredSource) {
    Serial1.begin(38400, SERIAL_8N1, PIN_EXT_UART_RX, PIN_EXT_UART_TX);
    NimBLEDevice::init("IdeaDash-S3");
    NimBLEDevice::setSecurityAuth(true, true, true);
    NimBLEDevice::setSecurityPasskey(8888);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_KEYBOARD_ONLY);
    setSource(preferredSource);
}

void ObdTransport::setSource(DataSource src) {
    _source = src;
    _atStep = 0;
    _pidIndex = 0;
    _awaitingPrompt = false;
    _ecuSleeping = false;
    _pendingDtcRead = false;
    _pendingDtcClear = false;
    _lastTripTickMs = millis();

    portENTER_CRITICAL(&rxMux);
    rxBuffer.clear();
    portEXIT_CRITICAL(&rxMux);

    if (_source == DataSource::SIMULATOR) {
        _state = ObdLinkState::SIMULATOR;
    } else if (_source == DataSource::BLE_ELM327) {
        _state = ObdLinkState::SCANNING;
    } else if (_source == DataSource::WIFI_ELM327) {
        _state = ObdLinkState::CONNECTING;
        WiFi.mode(WIFI_STA);
        WiFi.begin("WiFi_OBDII", "");
    } else {
        _state = ObdLinkState::AT_INIT;
    }
}

const char* ObdTransport::getStatusText() const {
    switch (_state) {
        case ObdLinkState::SIMULATOR:  return "MODO SIMULADOR ATIVO";
        case ObdLinkState::SCANNING:   return "PROCURANDO ELM327 BLE...";
        case ObdLinkState::CONNECTING: return "CONECTANDO OBD2 ELM327...";
        case ObdLinkState::AT_INIT:    return "INICIALIZANDO ATZ / ATSP0...";
        case ObdLinkState::READY:      return "ELM327 CONECTADO";
        default:                       return "OBD-II";
    }
}

void ObdTransport::requestDtcs() {
    _pendingDtcRead = true;
}

void ObdTransport::clearDtcs(TelemetryData& data) {
    _pendingDtcClear = true;
    data.dtcClearStatus     = DtcClearStatus::PENDING;
    data.dtcClearFeedbackMs = millis();
}

bool ObdTransport::tryConnectBle() {
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setActiveScan(true);
    scan->setInterval(45);
    scan->setWindow(15);

    NimBLEScanResults results = scan->start(2, false);
    NimBLEAdvertisedDevice* target = nullptr;
    Serial.printf("[OBD] BLE scan found %d devices\n", results.getCount());

    for (int i = 0; i < results.getCount(); ++i) {
        NimBLEAdvertisedDevice dev = results.getDevice(i);
        Serial.printf("[OBD]   #%d addr=%s name=%s\n", i,
                      dev.getAddress().toString().c_str(),
                      dev.haveName() ? dev.getName().c_str() : "(no name)");
        bool match = false;
        for (const auto& uuid : ELM_SVC_UUIDS) {
            if (dev.isAdvertisingService(uuid)) {
                match = true;
                break;
            }
        }
        if (!match && dev.haveName()) {
            std::string name = dev.getName();
            if (containsIgnoreCase(name, "OBD") ||
                containsIgnoreCase(name, "ELM") ||
                containsIgnoreCase(name, "VGATE") ||
                containsIgnoreCase(name, "VIECAR") ||
                containsIgnoreCase(name, "VLINK")) {
                match = true;
            }
        }
        if (match) {
            target = new NimBLEAdvertisedDevice(dev);
            break;
        }
    }

    if (!target) {
        return false;
    }

    _state = ObdLinkState::CONNECTING;
    if (!bleClient) {
        bleClient = NimBLEDevice::createClient();
        bleClient->setClientCallbacks(&bleClientCallbacks, false);
    }
    if (!bleClient->connect(target)) {
        delete target;
        return false;
    }
    delete target;
    Serial.println("[OBD] BLE connected!");

    bleTxChar = nullptr;
    bleTxAlt  = nullptr;
    bleRxChar = nullptr;
    bleRxCount = 0;
    bleProbeIdx = 0;

    for (const auto& uuid : ELM_SVC_UUIDS) {
        NimBLERemoteService* svc = bleClient->getService(uuid);
        if (!svc) continue;
        auto* chars = svc->getCharacteristics(true);
        if (!chars) continue;
        for (auto& ch : *chars) {
            Serial.printf("[OBD] Char %s notify=%d ind=%d write=%d writeNR=%d\n",
                          ch->getUUID().toString().c_str(),
                          ch->canNotify(), ch->canIndicate(),
                          ch->canWrite(), ch->canWriteNoResponse());
            if (!bleRxChar && (ch->canNotify() || ch->canIndicate())) {
                bleRxChar = ch;
                bool subOk = bleRxChar->subscribe(ch->canNotify(), onBleNotify, true);
                Serial.printf("[OBD] Subscribed RX %s -> %s\n",
                              ch->getUUID().toString().c_str(), subOk ? "OK" : "FAIL");
            }
            if (ch->canWrite() || ch->canWriteNoResponse()) {
                if (ch != bleRxChar && !bleTxChar) {
                    bleTxChar = ch;
                } else if (!bleTxAlt) {
                    bleTxAlt = ch;
                }
            }
        }
        if (!bleTxChar) {
            bleTxChar = bleTxAlt;
            bleTxAlt  = nullptr;
        }
        if (bleTxChar) {
            bleUseResponse = bleTxChar->canWrite() && !bleTxChar->canWriteNoResponse();
            Serial.printf("[OBD] Selected TX %s (useResponse=%d)\n",
                          bleTxChar->getUUID().toString().c_str(), bleUseResponse ? 1 : 0);
        }
        if (bleTxChar && bleRxChar) {
            _atStep = 0;
            _awaitingPrompt = false;
            _lastStepMs = millis();
            _state = ObdLinkState::AT_INIT;
            return true;
        }
    }

    if (bleTxChar && bleRxChar) {
        _atStep = 0;
        _state = ObdLinkState::AT_INIT;
        return true;
    }

    bleClient->disconnect();
    return false;
}

bool ObdTransport::sendCommand(const char* cmd) {
    std::string payload = std::string(cmd) + "\r";
    if (_source == DataSource::UART_ELM327) {
        Serial1.print(payload.c_str());
        return true;
    }
    if (_source == DataSource::WIFI_ELM327 && wifiClient.connected()) {
        wifiClient.print(payload.c_str());
        return true;
    }
    if (_source == DataSource::BLE_ELM327 && bleClient && bleClient->isConnected() && bleTxChar) {
        bool ok = bleTxChar->writeValue(reinterpret_cast<const uint8_t*>(payload.data()),
                                        payload.size(), bleUseResponse);
        if (!ok) {
            // Fallback: flip response mode if adapter rejects the current one
            bleUseResponse = !bleUseResponse;
            ok = bleTxChar->writeValue(reinterpret_cast<const uint8_t*>(payload.data()),
                                       payload.size(), bleUseResponse);
            Serial.printf("[OBD] Flipped BLE write mode -> %d (ok=%d)\n", bleUseResponse ? 1 : 0, ok ? 1 : 0);
        }
        if (ok) {
            _awaitingPrompt = true;
            _lastPollMs = millis();
        }
        return ok;
    }
    return false;
}

void ObdTransport::stepAtInit() {
    uint32_t now = millis();
    if (_awaitingPrompt && (now - _lastPollMs < 2000)) {
        return; // Wait for '>' prompt from ELM327 before next AT command
    }
    if (_atStep == 0 && (now - _lastStepMs < 300)) {
        return;
    }

    if (_atStep < AT_INIT_COUNT) {
        sendCommand(AT_INIT_CMDS[_atStep]);
        Serial.printf("[OBD] Init -> %s\n", AT_INIT_CMDS[_atStep]);
        _atStep++;
        _lastStepMs = now;
    } else {
        _state = ObdLinkState::READY;
        _awaitingPrompt = false;
        Serial.printf("[OBD] ELM327 ready! rxBytes=%u tx=%s rx=%s\n",
                      static_cast<unsigned>(bleRxCount),
                      bleTxChar ? bleTxChar->getUUID().toString().c_str() : "none",
                      bleRxChar ? bleRxChar->getUUID().toString().c_str() : "none");
    }
}

void ObdTransport::pollNextPid() {
    if (_pendingDtcClear) {
        _pendingDtcClear = false;
        sendCommand("04");
        _pendingDtcRead = true; // Re-read Mode 03 on next cycle to confirm ECU cleared
        Serial.println("[OBD] Sent Mode 04 (Clear DTCs) -> will verify with Mode 03");
        return;
    }
    if (_pendingDtcRead) {
        _pendingDtcRead = false;
        sendCommand("03");
        Serial.println("[OBD] Sent Mode 03 (Read DTCs)");
        return;
    }

    uint32_t now = millis();
    if (_activeScreen == ScreenId::DIAGNOSTICS) {
        // Maximum-speed O2 Lambda polling when Diagnostics screen is open
        if (now - lastSlowMs >= 1000) {
            lastSlowMs = now;
            static const char* DIAG_AUX[] = { "010B", "0104", "010F" };
            static uint8_t diagAuxIdx = 0;
            sendCommand(DIAG_AUX[diagAuxIdx]);
            diagAuxIdx = (diagAuxIdx + 1) % 3;
            return;
        }
        const char* o2Pid = (_pidIndex % 2 == 0) ? "0114" : "0115";
        _pidIndex = (_pidIndex + 1) % 2;
        sendCommand(o2Pid);
        return;
    }

    if (now - lastSlowMs >= 1200) {
        lastSlowMs = now;
        sendCommand(SLOW_PIDS[slowPidIdx]);
        slowPidIdx = (slowPidIdx + 1) % SLOW_PID_COUNT;
        return;
    }

    sendCommand(FAST_PIDS[_pidIndex]);
    _pidIndex = (_pidIndex + 1) % FAST_PID_COUNT;
}

void ObdTransport::loop(TelemetryData& data) {
    data.source = _source;

    if (_source == DataSource::SIMULATOR) {
        _state               = ObdLinkState::SIMULATOR;
        data.simulatorActive = true;
        data.connected       = true;
        Simulator::step(data, millis());
        return;
    }

    data.simulatorActive = false;

    // Handle connection states
    if (_source == DataSource::BLE_ELM327) {
        if (_state == ObdLinkState::SCANNING) {
            uint32_t now = millis();
            if (lastBleScanMs == 0 || (now - lastBleScanMs >= 3000)) {
                lastBleScanMs = now;
                if (!tryConnectBle()) {
                    data.connected = false;
                    return;
                }
            } else {
                data.connected = false;
                return;
            }
        } else if (!bleClient || !bleClient->isConnected()) {
            data.connected = false;
            _state = ObdLinkState::SCANNING;
            return;
        }
    } else if (_source == DataSource::WIFI_ELM327) {
        if (!wifiClient.connected()) {
            data.connected = false;
            if (WiFi.status() == WL_CONNECTED && wifiClient.connect("192.168.0.10", 35000)) {
                _atStep = 0;
                _state  = ObdLinkState::AT_INIT;
            } else {
                return;
            }
        }
    }

    // Drain incoming UART / Wi-Fi bytes into rxBuffer
    if (_source == DataSource::UART_ELM327) {
        while (Serial1.available()) {
            rxBuffer.push_back(static_cast<char>(Serial1.read()));
        }
    } else if (_source == DataSource::WIFI_ELM327) {
        while (wifiClient.connected() && wifiClient.available()) {
            rxBuffer.push_back(static_cast<char>(wifiClient.read()));
        }
    }

    // Parse complete response lines
    std::string localBuf;
    portENTER_CRITICAL(&rxMux);
    localBuf.swap(rxBuffer);
    portEXIT_CRITICAL(&rxMux);

    static std::string lineAcc;
    lineAcc += localBuf;

    size_t pos = 0;
    while ((pos = lineAcc.find_first_of("\r\n>")) != std::string::npos) {
        char delim = lineAcc[pos];
        std::string line = lineAcc.substr(0, pos);
        lineAcc.erase(0, pos + 1);
        if (delim == '>') {
            _awaitingPrompt = false;
        }
        if (!line.empty()) {
            Serial.printf("[OBD] RX: %s\n", line.c_str());
            if (line.find("NO DATA") != std::string::npos ||
                line.find("UNABLE TO CONNECT") != std::string::npos ||
                line.find("CAN ERROR") != std::string::npos ||
                line.find("STOPPED") != std::string::npos) {
                _ecuSleeping = true;
            } else if (line.rfind("44", 0) == 0) {
                // Positive Mode 04 response
                _ecuSleeping = false;
                data.dtcs.clear();
                data.dtcCount = 0;
                data.milOn    = false;
                data.dtcClearStatus     = DtcClearStatus::SUCCESS;
                data.dtcClearFeedbackMs = millis();
            } else if (line.rfind("7F04", 0) == 0) {
                // Negative Mode 04 response (e.g. 7F0422 conditions not correct)
                data.dtcClearStatus     = DtcClearStatus::FAILED;
                data.dtcClearFeedbackMs = millis();
            } else if (Elm327Parser::parseLine(line, data)) {
                if (line.rfind("41", 0) == 0 || line.rfind("43", 0) == 0) {
                    _ecuSleeping = false;
                }
                if (line.rfind("43", 0) == 0 && data.dtcClearStatus == DtcClearStatus::PENDING) {
                    data.dtcClearStatus     = (data.dtcCount == 0) ? DtcClearStatus::SUCCESS : DtcClearStatus::FAILED;
                    data.dtcClearFeedbackMs = millis();
                }
                data.connected    = true;
                data.lastUpdateMs = millis();
            }
        }
    }

    if (_state == ObdLinkState::AT_INIT) {
        stepAtInit();
        return;
    }

    const uint32_t now = millis();

    // Update real Trip Computer metrics (time, distance, average speed, speed-density consumption)
    if (data.connected && data.rpm > 400) {
        if (_lastTripTickMs == 0) _lastTripTickMs = now;
        uint32_t dtMs = now - _lastTripTickMs;
        if (dtMs >= 1000) {
            _lastTripTickMs = now;
            uint32_t dtSec = dtMs / 1000;
            data.tripTimeSec  += dtSec;
            data.totalTimeSec += dtSec;
            if (data.speedKmh > 0) {
                data.tripDistanceKm += static_cast<float>(data.speedKmh) * (static_cast<float>(dtMs) / 3600000.0f);
            }
            if (data.tripTimeSec > 0) {
                data.avgSpeedKmh = data.tripDistanceKm / (static_cast<float>(data.tripTimeSec) / 3600.0f);
            }

            // Speed-Density fuel flow estimation using VehicleConfig displacement
            if (!std::isnan(data.mapKpa) && data.mapKpa > 10.0f) {
                float iatK   = (!std::isnan(data.intakeTempC) ? data.intakeTempC : 30.0f) + 273.15f;
                float imap   = (static_cast<float>(data.rpm) * data.mapKpa) / iatK;
                float mafGs  = (imap / 120.0f) * 0.85f * VehicleConfig::ENGINE_DISPLACEMENT_L * (28.97f / 8.314f);
                float fuelLh = (mafGs / 14.2f) * 3600.0f / 745.0f;
                data.tripFuelLiters += fuelLh * (static_cast<float>(dtMs) / 3600000.0f);

                if (data.tripFuelLiters > 0.005f && data.tripDistanceKm > 0.05f) {
                    data.avgConsumptionKmL = std::fmin(30.0f, data.tripDistanceKm / data.tripFuelLiters);
                } else if (data.speedKmh > 5 && fuelLh > 0.1f) {
                    data.avgConsumptionKmL = std::fmin(30.0f, static_cast<float>(data.speedKmh) / fuelLh);
                }
                if (!std::isnan(data.avgConsumptionKmL)) {
                    data.rangeKm = std::fmax(0.0f, (VehicleConfig::TANK_REF_L - data.tripFuelLiters) * data.avgConsumptionKmL);
                }
            }
        }
    } else {
        _lastTripTickMs = now;
    }

    // Prompt-driven polling: 2ms after '>' when awake, 4000ms backoff when key is OFF
    const uint32_t pollInterval = _ecuSleeping ? 4000 : 2;
    if (!_awaitingPrompt || (now - _lastPollMs >= 5000)) {
        if (now - _lastPollMs >= pollInterval) {
            _lastPollMs = now;
            if (_ecuSleeping) {
                sendCommand("010C"); // Single quiet wake-up check every 4s
            } else {
                pollNextPid();
            }
        }
    }

    static uint32_t lastDiagMs = 0;
    if (now - lastDiagMs >= 5000) {
        lastDiagMs = now;
        Serial.printf("[OBD] Heartbeat state=%d rxBytes=%u tx=%s rx=%s resp=%d\n",
                      static_cast<int>(_state), static_cast<unsigned>(bleRxCount),
                      bleTxChar ? bleTxChar->getUUID().toString().c_str() : "none",
                      bleRxChar ? bleRxChar->getUUID().toString().c_str() : "none",
                      bleUseResponse ? 1 : 0);

        // If still 0 bytes received over BLE, auto-probe (write mode / alt char)
        if (_source == DataSource::BLE_ELM327 && bleRxCount == 0 && bleTxChar) {
            bleProbeIdx = (bleProbeIdx + 1) % 4;
            if (bleProbeIdx % 2 == 1) {
                bleUseResponse = !bleUseResponse;
            } else if (bleTxAlt) {
                std::swap(bleTxChar, bleTxAlt);
            }
            sendCommand("ATRV");
            Serial.printf("[OBD] Probe -> tx=%s resp=%d (sent ATRV)\n",
                          bleTxChar->getUUID().toString().c_str(), bleUseResponse ? 1 : 0);
        }
    }
}
#endif
