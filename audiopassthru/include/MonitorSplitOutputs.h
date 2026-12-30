// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "MonitorSplitBuffer.h"
#include "MonitorSplitDevices.h"
#include <wrl/client.h>

namespace MonitorSplit
{
// Both WASAPI render clients are created, used and released on the caller's thread.
class Outputs
{
public:
    ~Outputs();
    bool open(const Config& config, REFERENCE_TIME duration);
    bool pump(Buffer& buffer, bool idle, float master);
    bool ready() const { return sinks[0].progress.advanced() && sinks[1].progress.advanced(); }
    bool running() const { return started; }

private:
    struct Sink
    {
        Microsoft::WRL::ComPtr<IAudioClient> client;
        Microsoft::WRL::ComPtr<IAudioRenderClient> render;
        UINT32 capacity = 0, padding = 0;
        PlaybackProgress progress;
        Drift drift;

        bool open(IMMDevice* device, REFERENCE_TIME duration);
        bool poll(ULONGLONG now);
        unsigned adjusted(unsigned frames, unsigned target, unsigned pending);
    } sinks[2];

    bool submit(Buffer& buffer, float master);
    unsigned prefill = 0;
    bool started = false;
};
}
