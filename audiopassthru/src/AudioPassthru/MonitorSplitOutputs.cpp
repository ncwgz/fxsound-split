// SPDX-License-Identifier: AGPL-3.0-or-later
#include "MonitorSplitOutputs.h"

namespace MonitorSplit
{
using Microsoft::WRL::ComPtr;

bool Outputs::Sink::open(IMMDevice* device, REFERENCE_TIME duration)
{
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client.GetAddressOf()))))
        return false;
    auto f = mixFormat(client.Get());
    return f && supported(*f) &&
        SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, duration, 0, f.get(), nullptr)) &&
        SUCCEEDED(client->GetService(IID_PPV_ARGS(&render))) &&
        SUCCEEDED(client->GetBufferSize(&capacity)) && capacity;
}

bool Outputs::open(const Config& config, REFERENCE_TIME duration)
{
    ComPtr<IMMDeviceEnumerator> devices;
    Output outputs[2];
    ComPtr<IMMDevice> device[2];
    if (!config.valid() ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))))
        return false;
    for (int i = 0; i < 2; ++i)
    {
        const auto& id = config.channels[i].id;
        DWORD state = 0;
        if (FAILED(devices->GetDevice(id.c_str(), &device[i])) ||
            FAILED(device[i]->GetState(&state)) || state != DEVICE_STATE_ACTIVE ||
            !describe(devices.Get(), device[i].Get(), outputs[i]) || outputs[i].id != id)
            return false;
    }
    if (!compatible(outputs[0], outputs[1]) ||
        !sinks[0].open(device[0].Get(), duration) || !sinks[1].open(device[1].Get(), duration))
        return false;

    // Probe both engines even when the source is paused. Require consumption
    // on each endpoint before enabling the UI tests.
    prefill = (std::min)(3u * (rate / 100), (std::min)(sinks[0].capacity, sinks[1].capacity));
    Buffer silence(config);
    return silence.push(nullptr, prefill) && submit(silence, 0);
}

Outputs::~Outputs()
{
    for (auto& sink : sinks)
        if (sink.client)
            sink.client->Stop();
}

bool Outputs::Sink::poll(ULONGLONG now)
{
    const auto expected = padding;
    if (FAILED(client->GetCurrentPadding(&padding)) || padding > capacity)
        return false;
    return progress.check(expected, padding, now);
}

unsigned Outputs::Sink::adjusted(unsigned frames, unsigned target, unsigned pending)
{
    const int delta = drift.correction(int(target), int(padding + pending), frames);
    if (delta > 0 && frames == capacity - padding)
        return frames;
    return static_cast<unsigned>(int(frames) + delta);
}

// Reserve both packets before submitting either channel.
bool Outputs::submit(Buffer& buffer, float master)
{
    auto& l = sinks[0];
    auto& r = sinks[1];
    const auto available = (std::min)(l.capacity - l.padding, r.capacity - r.padding);
    const auto n = (std::min)(buffer.pending(), available);
    if (!n)
        return true;
    const auto nl = l.adjusted(n, prefill, buffer.pending());
    const auto nr = r.adjusted(n, prefill, buffer.pending());
    BYTE* a = nullptr;
    BYTE* b = nullptr;
    if (FAILED(l.render->GetBuffer(nl, &a)))
        return false;
    if (FAILED(r.render->GetBuffer(nr, &b)))
    {
        l.render->ReleaseBuffer(0, 0);
        return false;
    }
    buffer.read(reinterpret_cast<float*>(a), reinterpret_cast<float*>(b), n, nl, nr, master);
    const auto leftResult = l.render->ReleaseBuffer(nl, 0);
    const auto rightResult = r.render->ReleaseBuffer(nr, 0);
    if (FAILED(leftResult) || FAILED(rightResult))
        return false;
    l.padding += nl;
    r.padding += nr;
    if (!started)
    {
        if (FAILED(l.client->Start()) || FAILED(r.client->Start()))
            return false;
        const auto now = GetTickCount64();
        l.progress.started(now);
        r.progress.started(now);
        started = true;
    }
    return true;
}

bool Outputs::pump(Buffer& buffer, bool idle, float master)
{
    const auto now = GetTickCount64();
    for (auto& sink : sinks)
        if (!sink.poll(now))
            return false;

    const unsigned padding = (std::max)(sinks[0].padding, sinks[1].padding);
    const unsigned queued = padding + buffer.pending();
    if (idle && queued < prefill)
        buffer.fillSilence(prefill - queued);
    if (buffer.pending() && (started || idle || buffer.pending() >= prefill))
        return submit(buffer, master);

    // Let both displays sleep after the final tone or delayed sample drains.
    if (started && !padding)
    {
        for (auto& sink : sinks)
        {
            if (FAILED(sink.client->Stop()))
                return false;
            sink.drift = Drift{};
        }
        started = false;
    }
    return true;
}
}
