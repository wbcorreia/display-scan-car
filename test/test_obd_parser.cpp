#include "elm327_parser.h"
#include "simulator.h"
#include <cassert>
#include <cmath>
#include <iostream>

static bool approxEqual(float a, float b, float eps = 0.2f) {
    return std::fabs(a - b) <= eps;
}

int main() {
    TelemetryData data{};
    assert(data.rpm == -1);
    assert(data.speedKmh == -1);
    assert(std::isnan(data.coolantTempC));
    assert(std::isnan(data.engineLoadPct));

    // 1. RPM (010C): 41 0C 1A F8 -> ((0x1A*256)+0xF8)/4 = 6904/4 = 1726 RPM
    assert(Elm327Parser::parseLine("41 0C 1A F8", data));
    assert(data.rpm == 1726);

    // 2. Speed (010D): compact hex without spaces -> 410D58 -> 88 km/h
    assert(Elm327Parser::parseLine("410D58\r>", data));
    assert(data.speedKmh == 88);

    // 3. Coolant temp (0105): 0x84 = 132 -> 132 - 40 = 92°C
    assert(Elm327Parser::parseLine("41 05 84", data));
    assert(approxEqual(data.coolantTempC, 92.0f));

    // 4. Intake air temp (010F): 0x52 = 82 -> 82 - 40 = 42°C
    assert(Elm327Parser::parseLine("41 0F 52", data));
    assert(approxEqual(data.intakeTempC, 42.0f));

    // 5. Throttle position (0111): 0x61 = 97 -> 97 * 100 / 255 = 38.04%
    assert(Elm327Parser::parseLine("41 11 61", data));
    assert(approxEqual(data.throttlePct, 38.04f));

    // 6. STFT (0106) & LTFT (0107)
    assert(Elm327Parser::parseLine("41 06 82", data)); // (130-128)*100/128 = +1.56%
    assert(approxEqual(data.stftPct, 1.56f));
    assert(Elm327Parser::parseLine("41 07 7C", data)); // (124-128)*100/128 = -3.125%
    assert(approxEqual(data.ltftPct, -3.125f));

    // 7. Battery voltage via ATRV
    assert(Elm327Parser::parseLine("14.1V\r", data));
    assert(approxEqual(data.batteryVoltage, 14.1f, 0.05f));

    // 8. MIL & DTC count (0101): 0x82 = MIL ON, 2 DTCs
    assert(Elm327Parser::parseLine("41 01 82 00 00 00", data));
    assert(data.milOn == true);
    assert(data.dtcCount == 2);

    // 9. Extended sensors (010B MAP, 0104 Load, 0114 O2 Pre-Cat, 0115 O2 Post-Cat)
    assert(Elm327Parser::parseLine("41 0B 26", data));    // 38 kPa
    assert(approxEqual(data.mapKpa, 38.0f));
    assert(Elm327Parser::parseLine("41 04 33", data));    // 51 * 100 / 255 = 20.0%
    assert(approxEqual(data.engineLoadPct, 20.0f));
    assert(Elm327Parser::parseLine("41 14 5A FF", data)); // 90 * 0.005 = 0.45 V
    assert(approxEqual(data.o2PreV, 0.45f, 0.01f));
    assert(Elm327Parser::parseLine("41 15 88 FF", data)); // 136 * 0.005 = 0.68 V
    assert(approxEqual(data.o2PostV, 0.68f, 0.01f));

    // 10. Dualogic gear estimation (Fiat Idea 1.6 E.torQ ratios)
    // At 88 km/h in 4th gear (ratio 1.156, final 4.067, tire 1.932m):
    // rpm = (88 * 1000 * 4.067 * 1.156) / (1.932 * 60) = ~3569 RPM
    assert(Elm327Parser::estimateDualogicGear(3569, 88) == 4);
    assert(Elm327Parser::estimateDualogicGear(820, 0) == 0);

    // 11. Mode 03 DTC decoding + Portuguese lookup (P0171, P0300, U0121, P0340)
    assert(Elm327Parser::parseLine("43 01 71 03 00 C1 21", data));
    assert(data.dtcCount == 3);
    assert(std::string(data.dtcs[0].code) == "P0171");
    assert(std::string(data.dtcs[0].description) == "Mistura Pobre (Banco 1)");
    assert(std::string(data.dtcs[1].code) == "P0300");
    assert(std::string(data.dtcs[2].code) == "U0121");

    assert(Elm327Parser::parseLine("43 03 40", data));
    assert(data.dtcCount == 1);
    assert(std::string(data.dtcs[0].code) == "P0340");
    assert(std::string(data.dtcs[0].description) == "Sensor de Fase (CMP)");

    // 12. Simulator sanity check (normal + alert phase)
    TelemetryData sim{};
    Simulator::step(sim, 5000);
    assert(sim.rpm > 800);
    assert(sim.speedKmh > 0);
    assert(sim.gear >= 1 && sim.gear <= 5);

    Simulator::step(sim, 13000);
    assert(sim.rpm >= 6400);
    assert(approxEqual(sim.coolantTempC, 114.0f));
    assert(sim.milOn == true);

    std::cout << "All OBD-II parser, Dualogic gear, and simulator tests passed!\n";
    return 0;
}
