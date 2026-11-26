// TransportTracker: sample-accurate PPQ, jumps, loops, stopped transport (simulated 94 BPM).
#include "core/Transport.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cstring>
#include <vector>

using namespace sunwave;
using Catch::Matchers::WithinAbs;

namespace
{
    constexpr double sr = 48000.0;
    constexpr double bpm = 94.0;
    constexpr double ppqPerSample = bpm / 60.0 / sr;

    HostTimeInfo playingAt (double ppq)
    {
        HostTimeInfo h;
        h.bpm = bpm;
        h.ppq = ppq;
        h.isPlaying = true;
        return h;
    }
} // namespace

TEST_CASE ("PPQ per sample is exact at 94 BPM", "[transport]")
{
    TransportTracker t;
    t.prepare (sr);
    double hostPpq = 3.25;
    for (int block = 0; block < 100; ++block)
    {
        const auto& s = t.update (playingAt (hostPpq), 512);
        CHECK (s.hostSync);
        CHECK (s.jumped == (block == 0));
        for (int i : { 0, 1, 255, 511 })
            CHECK_THAT (s.ppqAt (i), WithinAbs (hostPpq + i * ppqPerSample, 1.0e-12));
        hostPpq += 512 * ppqPerSample;
    }
}

TEST_CASE ("A host jump is detected once and realigns", "[transport]")
{
    TransportTracker t;
    t.prepare (sr);
    double ppq = 0.0;
    for (int b = 0; b < 4; ++b, ppq += 512 * ppqPerSample)
        t.update (playingAt (ppq), 512);

    const auto& jumped = t.update (playingAt (32.0), 512);   // user clicks on bar 9
    CHECK (jumped.jumped);
    CHECK_THAT (jumped.ppqStart, WithinAbs (32.0, 1.0e-12));

    const auto& after = t.update (playingAt (32.0 + 512 * ppqPerSample), 512);
    CHECK_FALSE (after.jumped);
}

TEST_CASE ("Loop end inside a block wraps sample-accurately without a false jump", "[transport][loop]")
{
    TransportTracker t;
    t.prepare (sr);
    HostTimeInfo h = playingAt (4.0 - 100 * ppqPerSample);   // 100 samples before loop end
    h.isLooping = true;
    h.loopStartPpq = 0.0;
    h.loopEndPpq = 4.0;

    t.update (playingAt (h.ppq.value() - 512 * ppqPerSample), 512);   // previous block, no loop flag
    const auto& s = t.update (h, 512);
    CHECK (s.looping);
    CHECK_THAT (s.ppqAt (99), WithinAbs (4.0 - ppqPerSample, 1.0e-9));
    CHECK_THAT (s.ppqAt (100), WithinAbs (0.0, 1.0e-9));
    CHECK_THAT (s.ppqAt (300), WithinAbs (200 * ppqPerSample, 1.0e-9));

    // The host reports the wrapped position on the next block: no jump.
    HostTimeInfo next = h;
    next.ppq = (512 - 100) * ppqPerSample;
    const auto& n = t.update (next, 512);
    CHECK_FALSE (n.jumped);
}

TEST_CASE ("Loop restart reported only at the next block is flagged as a jump", "[transport][loop]")
{
    // Hosts that do not report loop points (common in FL pattern mode) just jump back.
    TransportTracker t;
    t.prepare (sr);
    double ppq = 16.0 - 2 * 512 * ppqPerSample;
    t.update (playingAt (ppq), 512);
    t.update (playingAt (ppq + 512 * ppqPerSample), 512);
    const auto& wrapped = t.update (playingAt (0.0), 512);
    CHECK (wrapped.jumped);
    CHECK_THAT (wrapped.ppqStart, WithinAbs (0.0, 1.0e-12));
}

TEST_CASE ("Stopped transport free-runs from the last position", "[transport][stopped]")
{
    TransportTracker t;
    t.prepare (sr);
    t.update (playingAt (10.0), 480);
    const double expected = 10.0 + 480 * ppqPerSample;

    HostTimeInfo stopped;
    stopped.bpm = bpm;
    stopped.ppq = 10.0;   // many hosts keep reporting the cursor position when stopped
    stopped.isPlaying = false;

    const auto& s1 = t.update (stopped, 480);
    CHECK_FALSE (s1.isPlaying);
    CHECK_FALSE (s1.hostSync);
    CHECK (s1.jumped);
    CHECK_THAT (s1.ppqStart, WithinAbs (expected, 1.0e-12));

    const auto& s2 = t.update (stopped, 480);
    CHECK_FALSE (s2.jumped);
    CHECK_THAT (s2.ppqStart, WithinAbs (expected + 480 * ppqPerSample, 1.0e-12));

    // Restarting playback is a discontinuity.
    const auto& s3 = t.update (playingAt (0.0), 480);
    CHECK (s3.jumped);
    CHECK (s3.isPlaying);
}

TEST_CASE ("Free-running clock is independent of block partition (bit-identical)", "[transport][determinism]")
{
    HostTimeInfo none;   // no host info at all (e.g. standalone)
    TransportTracker a, b;
    a.prepare (sr);
    b.prepare (sr);

    // a: blocks of 64. b: blocks of 1, 63, 64... sample counts line up every 64 samples.
    for (int k = 0; k < 2000; ++k)
    {
        const double pa = a.update (none, 64).ppqStart;
        const double pb = b.update (none, 1).ppqStart;
        b.update (none, 63);
        REQUIRE (std::memcmp (&pa, &pb, sizeof (double)) == 0);
    }
}

TEST_CASE ("Invalid tempo keeps the last valid value", "[transport]")
{
    TransportTracker t;
    t.prepare (sr);
    t.update (playingAt (0.0), 512);
    HostTimeInfo bad = playingAt (512 * ppqPerSample);
    bad.bpm = 0.0;
    CHECK_THAT (t.update (bad, 512).bpm, WithinAbs (bpm, 1.0e-12));
    bad.bpm = std::numeric_limits<double>::quiet_NaN();
    CHECK_THAT (t.update (bad, 512).bpm, WithinAbs (bpm, 1.0e-12));
    bad.bpm.reset();
    CHECK_THAT (t.update (bad, 512).bpm, WithinAbs (bpm, 1.0e-12));
}

TEST_CASE ("Bar start for 4/4 and 3/4", "[transport]")
{
    TransportTracker t;
    t.prepare (sr);
    auto h = playingAt (9.5);
    CHECK_THAT (t.update (h, 64).barStartPpq, WithinAbs (8.0, 1.0e-9));

    h.timeSigNumerator = 3;
    h.ppq = 9.5 + 64 * ppqPerSample;
    const auto& s = t.update (h, 64);
    CHECK_THAT (s.beatsPerBar(), WithinAbs (3.0, 1.0e-12));
    CHECK_THAT (s.barStartPpq, WithinAbs (9.0, 1.0e-9));

    h.timeSigNumerator = 6;
    h.timeSigDenominator = 8;
    h.ppq = 7.25;
    CHECK_THAT (t.update (h, 64).barStartPpq, WithinAbs (6.0, 1.0e-9));
}
