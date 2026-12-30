// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "MonitorSplit.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <memory>

namespace MonitorSplit
{
using Format = std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)>;
Format mixFormat(IAudioClient* client);
bool supported(const WAVEFORMATEX& format);
bool describe(IMMDeviceEnumerator* devices, IMMDevice* device, Output& output);
}
