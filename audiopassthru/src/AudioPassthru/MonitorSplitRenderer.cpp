// SPDX-License-Identifier: AGPL-3.0-or-later
#include "MonitorSplitRenderer.h"
#include "MonitorSplitBuffer.h"
#include "MonitorSplitDevices.h"
#include <wrl/client.h>

namespace MonitorSplit
{
using Microsoft::WRL::ComPtr;
namespace
{
struct Sink
{
    IAudioClient* client;
    IAudioRenderClient* render;
    UINT32 capacity = 0;
    UINT32 padding = 0;
    Drift drift;

    unsigned adjusted(unsigned frames, unsigned target, unsigned pending)
    {
        const int delta = drift.correction(int(target), int(padding + pending), frames);
        if (delta > 0 && frames == capacity - padding)
            return frames;
        return static_cast<unsigned>(int(frames) + delta);
    }
};

// Reserve both packets before submitting either channel.
bool submit(Buffer& buffer, Sink& l, Sink& r, unsigned target, float master)
{
    const auto available = (std::min)(l.capacity - l.padding, r.capacity - r.padding);
    const auto n = (std::min)(buffer.pending(), available);
    if (!n)
        return true;
    const auto nl = l.adjusted(n, target, buffer.pending());
    const auto nr = r.adjusted(n, target, buffer.pending());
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
    return SUCCEEDED(leftResult) && SUCCEEDED(rightResult);
}

bool pump(Session& s, Controls& controls, Sink& left, Sink& right, Buffer& buffer)
{
    constexpr unsigned block = rate / 100;
    const auto prefill = (std::min)(3u * block, (std::min)(left.capacity, right.capacity));
    std::vector<float> audio(block * 2);
    bool started = false;
    ULONGLONG lastPacket = 0;
    if (FAILED(s.capture->Start()))
        return false;
    controls.state = State::Ready;
    while (!controls.stop && !s.deviceChanged)
    {
        const int test = controls.testChannel.exchange(-1);
        if (test >= 0)
            buffer.test(test);

        UINT32 packet = 0;
        if (FAILED(s.packets->GetNextPacketSize(&packet)))
            return false;
        if (packet)
        {
            BYTE* data = nullptr;
            DWORD flags = 0;
            if (FAILED(s.packets->GetBuffer(&data, &packet, &flags, nullptr, nullptr)))
                return false;
            bool ok = true;
            for (unsigned i = 0; i < packet && ok; i += block)
            {
                const auto n = (std::min)(packet - i, block);
                if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
                    std::fill_n(audio.data(), 2 * n, 0.0f);
                else
                    std::copy_n(reinterpret_cast<const float*>(data) + 2 * i, 2 * n, audio.data());
                auto* pcm = reinterpret_cast<short*>(audio.data());
                s.dsp.processAudio(pcm, pcm, n, 0);
                ok = buffer.push(audio.data(), n);
            }
            if (FAILED(s.packets->ReleaseBuffer(packet)) || !ok)
                return false;
            lastPacket = GetTickCount64();
        }
        if (FAILED(left.client->GetCurrentPadding(&left.padding)) ||
            FAILED(right.client->GetCurrentPadding(&right.padding)) ||
            left.padding > left.capacity || right.padding > right.capacity)
            return false;

        const bool idle = GetTickCount64() - lastPacket >= 25;
        if (started && !left.padding && !right.padding)
        {
            if (FAILED(left.client->Stop()) || FAILED(right.client->Stop()))
                return false;
            started = false;
            left.drift = right.drift = Drift{};
        }

        // No loopback packets are generated when all source apps are paused.
        // Pace silence by available playback time, never by polling frequency.
        const unsigned queued = (std::max)(left.padding, right.padding) + buffer.pending();
        if (idle && queued < prefill)
            buffer.fillSilence(prefill - queued);

        if (buffer.pending() && (started || idle || buffer.pending() >= prefill))
        {
            const float master = controls.muted ? 0.0f : InterlockedCompareExchange(&s.master, 0, 0) / 10000.0f;
            if (!submit(buffer, left, right, prefill, master))
                return false;
            if (!started)
            {
                if (FAILED(left.client->Start()) || FAILED(right.client->Start()))
                    return false;
                started = true;
            }
        }
        if (!packet)
            Sleep(1);
    }
    return true;
}
}

bool run(const Config& config, Session s, Controls& controls)
{
    if (!config.valid() || !s.capture || !s.packets || !s.primary || !s.left)
        return false;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device[2];
    Output outputs[2];
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))))
        return false;
    for (int i = 0; i < 2; ++i)
    {
        DWORD state = 0;
        if (FAILED(devices->GetDevice(config.channels[i].id.c_str(), &device[i])) ||
            FAILED(device[i]->GetState(&state)) || state != DEVICE_STATE_ACTIVE ||
            !describe(devices.Get(), device[i].Get(), outputs[i]))
            return false;
    }
    if (!compatible(outputs[0], outputs[1]))
        return false;

    ComPtr<IAudioClient> secondary;
    ComPtr<IAudioRenderClient> render;
    if (FAILED(device[1]->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void**>(secondary.GetAddressOf()))))
        return false;

    auto f = mixFormat(secondary.Get());
    auto capture = mixFormat(s.capture);
    if (!f || !supported(*f) || !capture || !supported(*capture) ||
        FAILED(secondary->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, s.duration, 0, f.get(), nullptr)) ||
        FAILED(secondary->GetService(IID_PPV_ARGS(&render))))
        return false;

    Sink left{s.primary, s.left, 0, 0, {}};
    Sink right{secondary.Get(), render.Get(), 0, 0, {}};
    if (FAILED(left.client->GetBufferSize(&left.capacity)) || !left.capacity ||
        FAILED(right.client->GetBufferSize(&right.capacity)) || !right.capacity)
        return false;

    Buffer buffer(config);
    s.dsp.setSignalFormat(32, 2, rate, 32);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const bool ok = pump(s, controls, left, right, buffer);
    secondary->Stop();
    s.primary->Stop();
    s.capture->Stop();
    return ok;
}
}
