#pragma once

#include "telemetry.h"

namespace Simulator {

/**
 * Updates `data` with simulated Fiat Idea 1.6 E.torQ + Dualogic telemetry
 * based on elapsed milliseconds `nowMs`.
 */
void step(TelemetryData& data, uint32_t nowMs);

} // namespace Simulator
