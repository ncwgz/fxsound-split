// SPDX-License-Identifier: AGPL-3.0-or-later
#include "MonitorSplitRenderer.h"
#include "MonitorSplitOutputs.h"

namespace MonitorSplit
{
namespace
{
bool pump(Session& s, Controls& controls, Outputs& outputs, Buffer& buffer)
{
    constexpr unsigned block = rate / 100;
    std::vector<float> audio(block * 2);
    ULONGLONG lastPacket = 0;
    if (FAILED(s.capture->Start()))
        return false;
    controls.state = State::Starting;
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
        const bool idle = GetTickCount64() - lastPacket >= 25;
        const float master = controls.muted ? 0.0f : InterlockedCompareExchange(&s.master, 0, 0) / 10000.0f;
        if (!outputs.pump(buffer, idle, master))
            return false;
        if (outputs.ready() && controls.state != State::Ready)
            controls.state = State::Ready;
        if (!packet)
            Sleep(1);
    }
    return true;
}
}

bool run(const Config& config, Session s, Controls& controls)
{
    if (!s.capture || !s.packets)
        return false;
    auto capture = mixFormat(s.capture);
    Outputs outputs;
    if (!capture || !supported(*capture) || !outputs.open(config, s.duration))
        return false;

    Buffer buffer(config);
    s.dsp.setSignalFormat(32, 2, rate, 32);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    const bool ok = pump(s, controls, outputs, buffer);
    s.capture->Stop();
    return ok;
}
}
