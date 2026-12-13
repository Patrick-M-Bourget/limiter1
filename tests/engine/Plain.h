#pragma once

// Settings for tests that hold the Engine against exact samples: no latency (Lookahead 0, Oversampling Off, True Peak
// off), no DC filter, so a signal under the Ceiling comes out exactly as it went in.

#include "limiter1/Settings.h"

namespace limiter1::test
{

inline Settings plain (Settings settings = {})
{
    settings.lookaheadMs = 0.0;
    settings.oversampling = Oversampling::x1;
    settings.truePeak = false;
    settings.dcFilter = false;
    return settings;
}

} // namespace limiter1::test
