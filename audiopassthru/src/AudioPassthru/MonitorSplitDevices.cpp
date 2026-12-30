// SPDX-License-Identifier: AGPL-3.0-or-later
#include <windows.h>
#include <initguid.h>
#include <ks.h>
#include <ksmedia.h>
#include "MonitorSplitDevices.h"
#include <devicetopology.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <memory>
#include <cwctype>

namespace MonitorSplit
{
using Microsoft::WRL::ComPtr;
namespace
{
int percent(float level)
{
    return level > 0 && level < 0.01f ? 1 : int(level * 100 + 0.5f);
}

struct WindowsMeter final : Meter
{
    ComPtr<IAudioEndpointVolume> endpoint;
    ComPtr<ISimpleAudioVolume> session;
    ComPtr<IAudioMeterInformation> signal;

    Levels read() const override
    {
        Levels levels;
        BOOL mute = FALSE;
        float value = 0;
        if (endpoint && SUCCEEDED(endpoint->GetMute(&mute)) &&
            SUCCEEDED(endpoint->GetMasterVolumeLevelScalar(&value)))
            levels.device = mute ? -2 : percent(value);
        if (session && SUCCEEDED(session->GetMute(&mute)) && SUCCEEDED(session->GetMasterVolume(&value)))
            levels.session = mute ? -2 : percent(value);
        if (signal && SUCCEEDED(signal->GetPeakValue(&value)))
            levels.peak = value;
        return levels;
    }
};

struct Property : PROPVARIANT
{
    Property() { PropVariantInit(this); }
    ~Property() { PropVariantClear(this); }
};

std::wstring adapterId(IMMDeviceEnumerator* devices, IMMDevice* endpoint)
{
    // Follow the endpoint's connector to the hardware adapter. Two identical
    // monitors and two identical GPUs can have the same friendly name.
    ComPtr<IDeviceTopology> topology;
    ComPtr<IConnector> connector;
    LPWSTR id = nullptr;
    if (FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void**>(topology.GetAddressOf()))) ||
        FAILED(topology->GetConnector(0, &connector)) ||
        FAILED(connector->GetDeviceIdConnectedTo(&id)) || !id)
        return {};

    ComPtr<IMMDevice> adapter;
    const auto hr = devices->GetDevice(id, &adapter);
    CoTaskMemFree(id);
    ComPtr<IPropertyStore> properties;
    Property instance;
    if (FAILED(hr) || FAILED(adapter->OpenPropertyStore(STGM_READ, &properties)) ||
        FAILED(properties->GetValue(PKEY_Device_InstanceId, &instance)) ||
        instance.vt != VT_LPWSTR || !instance.pwszVal)
        return {};

    std::wstring key(instance.pwszVal);
    for (auto& c : key)
        c = static_cast<wchar_t>(std::towupper(c));
    if (key.find(L"HDAUDIO\\") != 0 && key.find(L"INTELAUDIO\\") != 0)
        return {};
    return key;
}

}

std::unique_ptr<Meter> meter(const std::wstring& id)
{
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDevice(id.c_str(), &device)))
        return {};

    auto result = std::make_unique<WindowsMeter>();
    device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                     reinterpret_cast<void**>(result->endpoint.GetAddressOf()));
    device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr,
                     reinterpret_cast<void**>(result->signal.GetAddressOf()));
    // Match the process-local default audio session used by Outputs::Sink.
    ComPtr<IAudioSessionManager> manager;
    if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager), CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void**>(manager.GetAddressOf()))))
        manager->GetSimpleAudioVolume(nullptr, 0, &result->session);
    return result;
}

bool supported(const WAVEFORMATEX& f)
{
    if (f.nChannels != 2 || f.nSamplesPerSec != rate || f.wBitsPerSample != 32 || f.nBlockAlign != 8)
        return false;
    if (f.wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
        return true;
    if (f.wFormatTag != WAVE_FORMAT_EXTENSIBLE || f.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(f))
        return false;
    const auto& ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(f);
    const GUID ieeeFloat = { STATIC_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT };
    return IsEqualGUID(ext.SubFormat, ieeeFloat);
}

Format mixFormat(IAudioClient* client)
{
    WAVEFORMATEX* format = nullptr;
    if (FAILED(client->GetMixFormat(&format)))
        return Format(nullptr, CoTaskMemFree);
    return Format(format, CoTaskMemFree);
}

bool describe(IMMDeviceEnumerator* devices, IMMDevice* device, Output& output)
{
    ComPtr<IPropertyStore> properties;
    Property form, name;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &properties)) ||
        FAILED(properties->GetValue(PKEY_AudioEndpoint_FormFactor, &form)) ||
        form.vt != VT_UI4 || form.ulVal != DigitalAudioDisplayDevice ||
        FAILED(properties->GetValue(PKEY_Device_FriendlyName, &name)) ||
        name.vt != VT_LPWSTR || !name.pwszVal)
        return false;

    ComPtr<IAudioClient> client;
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(client.GetAddressOf()))))
        return false;
    auto f = mixFormat(client.Get());
    if (!f || !supported(*f))
        return false;

    output.adapter = adapterId(devices, device);
    LPWSTR id = nullptr;
    if (output.adapter.empty() || FAILED(device->GetId(&id)) || !id)
        return false;
    output.id = id;
    CoTaskMemFree(id);
    output.name = name.pwszVal;
    return true;
}

std::vector<Output> enumerate()
{
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> endpoints;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &endpoints)) ||
        FAILED(endpoints->GetCount(&count)))
        return {};

    std::vector<Output> outputs;
    for (UINT i = 0; i < count; ++i)
    {
        ComPtr<IMMDevice> device;
        Output output;
        if (SUCCEEDED(endpoints->Item(i, &device)) && describe(devices.Get(), device.Get(), output))
            outputs.push_back(output);
    }
    return outputs;
}

}
