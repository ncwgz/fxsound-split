// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace MonitorSplit
{
constexpr int rate = 48000;
constexpr int maxDelayMs = 500;

struct Output
{
    std::wstring id;
    std::wstring name;
    std::wstring adapter;
};

struct Channel
{
    std::wstring id;
    int volume = 100;
    int delayMs = 0;
};

struct Config
{
    bool enabled = false;
    Channel channels[2];

    bool valid() const
    {
        for (const auto& c : channels)
            if (c.id.empty() || c.volume < 0 || c.volume > 100 || c.delayMs < 0 || c.delayMs > maxDelayMs)
                return false;
        return channels[0].id != channels[1].id;
    }
};

enum class State { Off, Waiting, Starting, Ready, Failed };

// Read only from the settings pane or checker. No mixer calls on the audio thread.
struct Levels
{
    int device = -1; // Percent, -1 when unavailable, -2 when muted
    int session = -1;
    float peak = -1;
};

struct Meter
{
    virtual ~Meter() = default;
    virtual Levels read() const = 0;
};

std::unique_ptr<Meter> meter(const std::wstring& id);

inline bool compatible(const Output& left, const Output& right)
{
    return !left.id.empty() && !right.id.empty() && left.id != right.id &&
           !left.adapter.empty() && left.adapter == right.adapter;
}

std::vector<Output> enumerate();
}
