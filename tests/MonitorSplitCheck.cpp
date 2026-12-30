// SPDX-License-Identifier: AGPL-3.0-or-later
// Standalone endpoint smoke test. Never changes the default device or volume.
#include "MonitorSplitDevices.h"
#include "MonitorSplitBuffer.h"
#include <wrl/client.h>
#include <iostream>

using Microsoft::WRL::ComPtr;
using namespace MonitorSplit;

static bool play(IMMDeviceEnumerator* devices, const Output& output, unsigned side)
{
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    Output current;
    if (FAILED(devices->GetDevice(output.id.c_str(), &device)) ||
        !describe(devices, device.Get(), current) || current.adapter != output.adapter ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client.GetAddressOf()))))
        return false;

    auto f = mixFormat(client.Get());
    UINT32 capacity = 0;
    if (!f || !supported(*f) ||
        FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 800000, 0, f.get(), nullptr)) ||
        FAILED(client->GetService(IID_PPV_ARGS(&render))) ||
        FAILED(client->GetBufferSize(&capacity)) || !capacity)
        return false;

    Buffer buffer(Config{});
    buffer.test(side);
    std::vector<float> unused(2 * capacity);
    const auto deadline = GetTickCount64() + 3000;
    bool started = false;
    while (GetTickCount64() < deadline)
    {
        UINT32 padding = 0;
        if (FAILED(client->GetCurrentPadding(&padding)) || padding > capacity)
            return false;
        const auto n = buffer.fillSilence(capacity - padding);
        if (n)
        {
            BYTE* data = nullptr;
            if (FAILED(render->GetBuffer(n, &data)))
                return false;
            auto* dst = reinterpret_cast<float*>(data);
            buffer.read(side ? unused.data() : dst, side ? dst : unused.data(), n, n, n, 0.5f);
            if (FAILED(render->ReleaseBuffer(n, 0)) || (!started && FAILED(client->Start())))
                return false;
            started = true;
        }
        else if (!padding)
            return SUCCEEDED(client->Stop());
        Sleep(2);
    }
    client->Stop();
    return false;
}

static int check()
{
    const auto outputs = enumerate();
    std::wcout << L"FxSound Split | 48 kHz stereo HDMI / DisplayPort\n\n";
    unsigned count = 0;
    for (unsigned i = 0; i < outputs.size(); ++i)
    {
        std::wcout << i + 1 << L". " << outputs[i].name << L"\n";
        for (unsigned j = 0; j < i; ++j)
            if (compatible(outputs[i], outputs[j]))
            {
                std::wcout << L"   Compatible with output " << j + 1 << L"\n";
                ++count;
            }
    }
    if (!count)
    {
        std::wcout << L"No confirmed pair. Check 48 kHz stereo, HDMI/DP and the GPU audio driver.\n";
        return 1;
    }
    std::wcout << L"\nLower both monitor volumes. Enter left and right numbers (e.g. 1 2)\n"
                  L"to play two short tones, or 0 to quit: ";
    unsigned left = 0, right = 0;
    if (!(std::wcin >> left) || !left)
        return 0;
    if (!(std::wcin >> right) || !right || left > outputs.size() || right > outputs.size() ||
        !compatible(outputs[left - 1], outputs[right - 1]))
    {
        std::wcout << L"Invalid pair. No tones played.\n";
        return 1;
    }
    ComPtr<IMMDeviceEnumerator> devices;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))))
        return 2;
    for (unsigned side = 0; side < 2; ++side)
    {
        std::wcout << (side ? L"Right" : L"Left") << std::endl;
        if (!play(devices.Get(), outputs[(side ? right : left) - 1], side))
        {
            std::wcout << L"Playback failed. Check device availability and shared mode.\n";
            return 2;
        }
        Sleep(400);
    }
    std::wcout << L"Both streams completed. Verify the order by ear.\n";
    return 0;
}

int main()
{
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return 2;
    const int result = check();
    CoUninitialize();
    std::wcout << L"Press Enter to close." << std::endl;
    if (std::wcin.good() && std::wcin.rdbuf()->in_avail() > 0)
        std::wcin.ignore(1024, L'\n');
    std::wcin.clear();
    std::wcin.get();
    return result;
}
