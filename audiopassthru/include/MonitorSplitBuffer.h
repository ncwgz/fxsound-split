// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "MonitorSplit.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MonitorSplit
{
// Single audio thread. Keep the delay history and a bounded pending block
// in one circular buffer. No allocation or device calls while moving samples.
class Buffer
{
public:
    static constexpr unsigned capacity = rate / 4;
    explicit Buffer(const Config& config) : samples(2 * size, 0.0f)
    {
        for (unsigned i = 0; i < 2; ++i)
        {
            delay[i] = config.channels[i].delayMs * (rate / 1000);
            gain[i] = config.channels[i].volume / 100.0f;
        }
    }

    unsigned pending() const { return queued; }
    unsigned tail() const { return remaining; }

    void test(unsigned channel)
    {
        testChannel = channel;
        tone = toneLength;
        remaining = tone + (std::max)(delay[0], delay[1]);
    }

    bool push(const float* stereo, unsigned frames)
    {
        if (frames > capacity - queued)
            return false;
        for (unsigned n = 0; n < frames; ++n)
        {
            const auto index = 2 * ((head + queued++) % size);
            float l = stereo ? stereo[2 * n] : 0;
            float r = stereo ? stereo[2 * n + 1] : 0;
            if (tone)
            {
                const auto pos = toneLength - tone;
                const auto fade = (std::min)(240u, (std::min)(pos, tone)) / 240.0f;
                const auto value = 0.08f * fade * std::sin(pos * (6.28318530718f * 660 / rate));
                l = testChannel == 0 ? value : 0;
                r = testChannel == 1 ? value : 0;
                --tone;
            }
            samples[index] = l;
            samples[index + 1] = r;
        }
        if (stereo)
            remaining = (std::max)(delay[0], delay[1]) + tone;
        else
            remaining -= (std::min)(frames, remaining);
        return true;
    }

    // With no loopback packets (paused player), finish any tone and delay tail.
    unsigned fillSilence(unsigned limit)
    {
        const unsigned frames = (std::min)(capacity - queued, (std::min)(limit, remaining));
        if (frames)
            push(nullptr, frames);
        return frames;
    }

    // Consume one timeline for both outputs. A clock correction changes the
    // number of rendered frames, never the channel or source block boundaries.
    void read(float* left, float* right, unsigned frames, unsigned leftFrames, unsigned rightFrames, float master)
    {
        render(left, 0, frames, leftFrames, master);
        render(right, 1, frames, rightFrames, master);
        head = (head + frames) % size;
        queued -= frames;
    }

private:
    void render(float* dst, unsigned ch, unsigned frames, unsigned count, float master) const
    {
        for (unsigned i = 0; i < count; ++i)
        {
            float value;
            if (frames == count)
                value = sample(i, ch);
            else
            {
                const float pos = float(i) * (frames - 1) / (count - 1);
                const unsigned a = static_cast<unsigned>(pos);
                const unsigned b = (std::min)(a + 1, frames - 1);
                value = sample(a, ch) + (pos - a) * (sample(b, ch) - sample(a, ch));
            }
            dst[2 * i] = dst[2 * i + 1] = value * master;
        }
    }

    static constexpr unsigned toneLength = 2 * rate; // Allow sleeping display speakers time to wake.
    static constexpr unsigned size = capacity + rate * maxDelayMs / 1000;
    float sample(unsigned offset, unsigned ch) const
    {
        return samples[2 * ((head + offset + size - delay[ch]) % size) + ch] * gain[ch];
    }
    std::vector<float> samples;
    unsigned delay[2], head = 0, queued = 0, remaining = 0, tone = 0, testChannel = 0;
    float gain[2];
};

// Compare each engine's reported padding to the last poll plus submitted frames.
// A quiet stream has nothing to drain and must never time out.
class PlaybackProgress
{
public:
    void started(std::uint64_t now) { lastAdvance = now; }
    bool advanced() const { return seen; }

    bool check(unsigned expected, unsigned actual, std::uint64_t now)
    {
        if (actual < expected)
            seen = true;
        if (!expected || actual < expected)
            lastAdvance = now;
        return now - lastAdvance < 500;
    }

private:
    std::uint64_t lastAdvance = 0;
    bool seen = false;
};

class Drift
{
public:
    int correction(int target, int queuedFrames, unsigned frames)
    {
        // Smooth out asynchronous Windows engine periods. Never adjust tiny blocks.
        average += (target - queuedFrames - average) / 64.0;
        if (frames < 240)
            return 0;
        return average > 96 ? 1 : (average < -96 ? -1 : 0);
    }
private:
    double average = 0;
};
}
