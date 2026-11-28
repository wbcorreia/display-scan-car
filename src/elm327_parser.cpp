#include "elm327_parser.h"
#include "dtc_lookup.h"
#include "vehicle_fiat_idea.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace {

std::string trimAndClean(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\r' || c == '\n' || c == '>') continue;
        out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    size_t start = out.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    size_t end = out.find_last_not_of(" \t");
    return out.substr(start, end - start + 1);
}

bool parseHexBytes(const std::string& clean, std::vector<uint8_t>& bytes) {
    bytes.clear();
    std::istringstream iss(clean);
    std::string token;
    while (iss >> token) {
        // Handle compact responses without spaces (e.g. "410C1AF8")
        if (token.size() > 2 && token.size() % 2 == 0) {
            for (size_t i = 0; i < token.size(); i += 2) {
                char* endp = nullptr;
                unsigned long v = std::strtoul(token.substr(i, 2).c_str(), &endp, 16);
                if (endp == nullptr || *endp != '\0') return false;
                bytes.push_back(static_cast<uint8_t>(v));
            }
        } else {
            char* endp = nullptr;
            unsigned long v = std::strtoul(token.c_str(), &endp, 16);
            if (endp == nullptr || *endp != '\0' || v > 0xFF) return false;
            bytes.push_back(static_cast<uint8_t>(v));
        }
    }
    return !bytes.empty();
}

} // namespace

namespace Elm327Parser {

bool parseLine(const std::string& rawLine, TelemetryData& out) {
    std::string clean = trimAndClean(rawLine);
    if (clean.empty()) return false;

    // Ignore common ELM327 status messages
    if (clean == "OK" || clean == "NO DATA" || clean == "SEARCHING..." ||
        clean == "UNABLE TO CONNECT" || clean == "?") {
        return false;
    }

    // Handle ATRV battery voltage response, e.g. "14.1V" or "12.4 V"
    if (clean.back() == 'V' && clean.find('.') != std::string::npos) {
        std::string numPart = clean.substr(0, clean.size() - 1);
        char* endp = nullptr;
        float v = std::strtof(numPart.c_str(), &endp);
        if (endp != numPart.c_str() && v > 5.0f && v < 25.0f) {
            out.batteryVoltage = v;
            return true;
        }
    }

    std::vector<uint8_t> b;
    if (!parseHexBytes(clean, b) || b.size() < 3) {
        return false;
    }

    const uint8_t mode = b[0];

    // Mode 03 response (0x43): stored DTCs (pairs of bytes, 00 00 = padding)
    if (mode == 0x43) {
        out.dtcs.clear();
        // ELM327 with ATS0/headers off may return: 43 <count_or_dtc_hi> ...
        // Standard ISO-15765 CAN (11-bit) or KWP returns 43 <A> <B> <C> <D> ...
        // If byte count after 0x43 is odd, b[1] is the DTC count byte (CAN ISO 15765-4).
        size_t startIdx = (b.size() % 2 == 0) ? 2 : 1;
        static const char prefixMap[4] = { 'P', 'C', 'B', 'U' };
        char codeBuf[8];
        for (size_t i = startIdx; i + 1 < b.size(); i += 2) {
            uint8_t hi = b[i];
            uint8_t lo = b[i + 1];
            if (hi == 0x00 && lo == 0x00) continue;

            char sys = prefixMap[(hi >> 6) & 0x03];
            uint8_t d1 = (hi >> 4) & 0x03;
            uint8_t d2 = hi & 0x0F;
            uint8_t d3 = (lo >> 4) & 0x0F;
            uint8_t d4 = lo & 0x0F;
            std::snprintf(codeBuf, sizeof(codeBuf), "%c%X%X%X%X", sys, d1, d2, d3, d4);

            DtcEntry entry{};
            std::snprintf(entry.code, sizeof(entry.code), "%s", codeBuf);
            DtcInfo info = DtcLookup::lookup(codeBuf);
            std::snprintf(entry.description, sizeof(entry.description), "%s", info.shortName);
            out.dtcs.push_back(entry);
        }
        out.dtcCount = static_cast<int>(out.dtcs.size());
        out.milOn    = out.dtcCount > 0;
        return true;
    }

    // Mode 01 response starts with 0x41
    if (mode != 0x41) {
        return false;
    }

    const uint8_t pid = b[1];
    switch (pid) {
        case 0x01: { // Monitor status (MIL + DTC count)
            if (b.size() < 4) return false;
            out.milOn    = (b[2] & 0x80) != 0;
            out.dtcCount = static_cast<int>(b[2] & 0x7F);
            return true;
        }
        case 0x04: { // Calculated engine load (%) = A * 100 / 255
            out.engineLoadPct = static_cast<float>(b[2]) * (100.0f / 255.0f);
            return true;
        }
        case 0x05: { // Engine coolant temp (°C) = A - 40
            out.coolantTempC = static_cast<float>(b[2]) - 40.0f;
            return true;
        }
        case 0x06: { // Short Term Fuel Trim Bank 1 (%) = (A - 128) * 100 / 128
            out.stftPct = (static_cast<float>(b[2]) - 128.0f) * (100.0f / 128.0f);
            return true;
        }
        case 0x07: { // Long Term Fuel Trim Bank 1 (%) = (A - 128) * 100 / 128
            out.ltftPct = (static_cast<float>(b[2]) - 128.0f) * (100.0f / 128.0f);
            return true;
        }
        case 0x0B: { // Intake manifold absolute pressure (kPa) = A
            out.mapKpa = static_cast<float>(b[2]);
            return true;
        }
        case 0x0C: { // Engine RPM = ((A * 256) + B) / 4
            if (b.size() < 4) return false;
            out.rpm = ((static_cast<int>(b[2]) * 256) + static_cast<int>(b[3])) / 4;
            out.gear = estimateDualogicGear(out.rpm, out.speedKmh);
            if (out.gear > 0) out.driveMode = DualogicMode::MODE_D;
            else if (out.speedKmh >= 0 && out.speedKmh < 3) out.driveMode = DualogicMode::MODE_N;
            return true;
        }
        case 0x0D: { // Vehicle speed (km/h) = A
            out.speedKmh = static_cast<int>(b[2]);
            out.gear = estimateDualogicGear(out.rpm, out.speedKmh);
            if (out.gear > 0 || out.speedKmh >= 3) out.driveMode = DualogicMode::MODE_D;
            else out.driveMode = DualogicMode::MODE_N;
            return true;
        }
        case 0x0F: { // Intake air temp (°C) = A - 40
            out.intakeTempC = static_cast<float>(b[2]) - 40.0f;
            return true;
        }
        case 0x11: { // Throttle position (%) = A * 100 / 255
            out.throttlePct = static_cast<float>(b[2]) * (100.0f / 255.0f);
            return true;
        }
        case 0x14: { // O2 Sensor 1 (Pre-Catalyst) voltage = A / 200.0 V
            out.o2PreV = static_cast<float>(b[2]) * 0.005f;
            return true;
        }
        case 0x15: { // O2 Sensor 2 (Post-Catalyst) voltage = A / 200.0 V
            out.o2PostV = static_cast<float>(b[2]) * 0.005f;
            return true;
        }
        case 0x42: { // Control module voltage (V) = ((A * 256) + B) / 1000
            if (b.size() < 4) return false;
            out.batteryVoltage =
                ((static_cast<float>(b[2]) * 256.0f) + static_cast<float>(b[3])) / 1000.0f;
            return true;
        }
        default:
            return false;
    }
}

int estimateDualogicGear(int rpm, int speedKmh) {
    if (speedKmh < 3 || rpm < 600) {
        return 0; // Neutral / stationary
    }

    // Expected ratio = (rpm * tire_circ_m * 60) / (speed_kmh * 1000 * final_drive)
    const float observedRatio =
        (static_cast<float>(rpm) * VehicleConfig::TIRE_CIRCUMFERENCE_M * 60.0f) /
        (static_cast<float>(speedKmh) * 1000.0f * VehicleConfig::FINAL_DRIVE_RATIO);

    int bestGear = 0;
    float bestRelErr = VehicleConfig::GEAR_MATCH_TOLERANCE;

    for (int i = 0; i < 5; ++i) {
        const float target = VehicleConfig::GEAR_RATIOS[i];
        const float relErr = std::fabs(observedRatio - target) / target;
        if (relErr < bestRelErr) {
            bestRelErr = relErr;
            bestGear = i + 1;
        }
    }
    return bestGear;
}

} // namespace Elm327Parser
