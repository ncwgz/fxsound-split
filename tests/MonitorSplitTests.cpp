// SPDX-License-Identifier: AGPL-3.0-or-later
#include "MonitorSplitBuffer.h"
#include <cassert>
#include <iostream>

using namespace MonitorSplit;

static Config pairConfig()
{
    Config c;
    c.enabled = true;
    c.channels[0].id = L"monitor A";
    c.channels[1].id = L"monitor B";
    return c;
}

static void validatePair()
{
    auto config = pairConfig();
    assert(config.valid());
    config.channels[0].volume = -1;
    assert(!config.valid());
    config.channels[0].volume = 101;
    assert(!config.valid());
    config.channels[0].volume = 100;
    config.channels[1].delayMs = maxDelayMs + 1;
    assert(!config.valid());
    config.channels[1] = config.channels[0];
    assert(!config.valid());
    Output a{L"1", L"Monitor", L"GPU 1"}, b{L"2", L"Monitor", L"GPU 1"};
    assert(compatible(a, b));
    assert(!compatible(a, a));
    b.adapter = L"GPU 2";
    assert(!compatible(a, b));
    a.adapter.clear();
    b.adapter.clear();
    assert(!compatible(a, b));
}

static void channels()
{
    auto config = pairConfig();
    config.channels[1].volume = 50;
    Buffer b(config);
    const float in[] = {1, 0, 0, -1, .25f, .75f};
    float l[6], r[6];
    assert(b.push(in, 3));
    b.read(l, r, 3, 3, 3, .5f);
    for (int i = 0; i < 6; ++i)
    {
        assert(l[i] == in[i / 2 * 2] * .5f);
        assert(r[i] == in[i / 2 * 2 + 1] * .25f);
    }
    assert(b.pending() == 0);
    assert(b.push(in, 3));
    b.read(l, r, 3, 3, 3, 0);
    for (int i = 0; i < 6; ++i)
        assert(l[i] == 0 && r[i] == 0);
}

static void delayAndWrap()
{
    auto config = pairConfig();
    config.channels[0].delayMs = 1;
    config.channels[1].delayMs = maxDelayMs;
    Buffer b(config);
    float in[2 * 137], l[2 * 137], r[2 * 137];
    unsigned pos = 0;
    for (unsigned packet = 0; packet < 1500; ++packet)
    {
        for (unsigned n = 0; n < 137; ++n)
        {
            in[2*n] = float(pos+n+1);
            in[2*n+1] = -in[2*n];
        }
        assert(b.push(in, 137));
        b.read(l, r, 137, 137, 137, 1);
        for (unsigned n = 0; n < 137; ++n, ++pos)
        {
            assert(l[2*n] == (pos < 48 ? 0 : float(pos-47)));
            assert(r[2*n] == (pos < 24000 ? 0 : -float(pos-23999)));
        }
    }

    unsigned drained = 0;
    while (auto frames = b.fillSilence(137))
    {
        b.read(l, r, frames, frames, frames, 1);
        drained += frames;
        assert(drained <= 24000);
    }
    assert(drained == 24000 && b.tail() == 0);
    assert(r[2 * ((drained-1) % 137)] == -float(pos));
    assert(b.push(nullptr, Buffer::capacity));
    assert(!b.push(nullptr, 1));
    assert(b.pending() == Buffer::capacity);
}

static void identification()
{
    auto c = pairConfig();
    c.channels[1].delayMs = 20;
    Buffer b(c);
    // Exercise both test buttons on the same running pair, including delay tails.
    for (unsigned side : {0u, 1u, 0u})
    {
        b.test(side);
        float l[960], r[960];
        unsigned duration = 0;
        float peak = 0;
        while (auto n = b.fillSilence(480))
        {
            b.read(l, r, n, n, n, 1);
            for (unsigned i = 0; i < n * 2; ++i)
            {
                assert((side ? l : r)[i] == 0);
                peak = (std::max)(peak, std::abs((side ? r : l)[i]));
            }
            duration += n;
            assert(duration <= 2 * rate + 960);
        }
        assert(peak > 0.07f && peak <= 0.08f && duration == 2 * rate + 960);
    }
}

static void playbackProgress()
{
    PlaybackProgress left, right;
    left.started(1000);
    right.started(1000);
    assert(left.check(1440, 960, 1010));
    assert(right.check(1440, 1440, 1010));
    assert(left.advanced() && !right.advanced());
    assert(!right.check(1440, 1440, 1500));
    assert(left.check(960, 0, 1500));
    assert(left.check(0, 0, 9000)); // Idle playback can remain stopped indefinitely.
    left.started(10000);
    assert(left.check(480, 480, 10499));
    assert(left.check(480, 240, 10500));
    assert(!left.check(240, 240, 11000));
}

static void clocks()
{
    for (int direction : { -1, 1 })
    {
        Drift drift;
        double right = 1440;
        // One simulated hour of 10 ms packets with 100 ppm relative drift.
        for (int n = 0; n < 360000; ++n)
        {
            right += direction * .048 + drift.correction(1440, int(right), 480);
            assert(std::abs(right - 1440) < 110);
        }
        Buffer b(pairConfig());
        float in[960], l[960], r[962];
        for (unsigned i = 0; i < 960; ++i)
            in[i] = float(i);
        assert(b.push(in, 480));
        b.read(l, r, 480, 480, 480 + direction, 1);
        assert(r[0] == 1 && r[2*(479+direction)] == 959);
        assert(l[0] == 0 && l[959] == 958 && b.pending() == 0);
    }
}

int main()
{
    validatePair();
    channels();
    delayAndWrap();
    identification();
    playbackProgress();
    clocks();
    std::cout << "Monitor split tests passed\n";
}
