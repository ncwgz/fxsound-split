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

// The existing FxSound session supplies loopback capture and DSP.
struct Session
{
    IAudioClient* capture;
    IAudioCaptureClient* packets;
    DfxDsp& dsp;
    std::atomic<int>& deviceChanged;
    volatile LONG& master;
    REFERENCE_TIME duration;
};

bool run(const Config& config, Session session, Controls& controls);
}
