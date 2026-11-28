#pragma once

#include "telemetry.h"
#include <string>

namespace Elm327Parser {

/**
 * Parses a single response line from an ELM327 adapter (OBD-II Mode 01 or ATRV)
 * and updates the corresponding fields in `out`.
 *
 * Supported PIDs (Mode 01):
 *   01 - Monitor status (MIL on/off, DTC count)
 *   05 - Engine coolant temperature (°C)
 *   06 - Short term fuel trim Bank 1 (%)
 *   07 - Long term fuel trim Bank 1 (%)
 *   0C - Engine RPM
 *   0D - Vehicle speed (km/h)
 *   0F - Intake air temperature (°C)
 *   11 - Throttle position (%)
 *   42 - Control module voltage (V)
 *
 * Also supports `ATRV` voltage string (e.g. "14.1V").
 *
 * @return true if the line was recognized and parsed.
 */
bool parseLine(const std::string& rawLine, TelemetryData& out);

/**
 * Estimates the engaged Dualogic gear (0 = N, 1..5 = gear) from RPM and speed.
 * Returns 0 if speed < 3 km/h or RPM < 600.
 */
int estimateDualogicGear(int rpm, int speedKmh);

} // namespace Elm327Parser
