// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "MonitorSplit.h"
#include <atomic>
#include <windows.h>
#include <audioclient.h>
#include "DfxDsp.h"

namespace MonitorSplit
{
struct Controls
{
    std::atomic<State> state{State::Off};
    std::atomic<int> testChannel{-1};
    std::atomic<bool> muted{false};
    std::atomic<bool> stop{false};
};

// Clients owned by the existing FxSound session. The worker owns the second
// render client and releases it before device reinitialization.
struct Session
{
    IAudioClient* capture;
    IAudioCaptureClient* packets;
    IAudioClient* primary;
    IAudioRenderClient* left;
    DfxDsp& dsp;
    std::atomic<int>& deviceChanged;
    volatile LONG& master;
    REFERENCE_TIME duration;
};

bool run(const Config& config, Session session, Controls& controls);
}
