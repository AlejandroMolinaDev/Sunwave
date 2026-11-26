#pragma once

// Deterministic synthetic instruments for tests and the render harness:
// pluck, keys, pad, lead and a chord progression, at 94 BPM in F# minor.
// Header-only, plain C++ (band-limited oscillators via polyBLEP).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sunwave::test
{

struct StereoSignal
{
    std::vector<float> left, right;
    double sampleRate = 48000.0;
};

struct Note
{
    double startBeat, lengthBeats;
    int midi;
    float velocity;
};

enum class Voice { pluck, keys, pad, lead };

namespace detail
{
    constexpr double twoPi = 6.283185307179586;

    inline double midiToHz (int note) { return 440.0 * std::pow (2.0, (note - 69) / 12.0); }

    inline double polyBlep (double t, double dt)
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0;
        }
        if (t > 1.0 - dt)
        {
            t = (t - 1.0) / dt;
            return t * t + t + t + 1.0;
        }
        return 0.0;
    }

    struct Osc
    {
        double phase = 0.0;
        double saw (double dt)
        {
            const double v = 2.0 * phase - 1.0 - polyBlep (phase, dt);
            advance (dt);
            return v;
        }
        double square (double dt)
        {
            double v = phase < 0.5 ? 1.0 : -1.0;
            v += polyBlep (phase, dt);
            v -= polyBlep (std::fmod (phase + 0.5, 1.0), dt);
            advance (dt);
            return v;
        }
        double sine (double dt)
        {
            const double v = std::sin (twoPi * phase);
            advance (dt);
            return v;
        }
        void advance (double dt)
        {
            phase += dt;
            if (phase >= 1.0)
                phase -= 1.0;
        }
    };

    /** One-pole low-pass, cutoff set per sample. */
    struct OnePole
    {
        double z = 0.0;
        double process (double x, double cutoffHz, double sr)
        {
            const double a = 1.0 - std::exp (-twoPi * std::min (cutoffHz, 0.45 * sr) / sr);
            z += a * (x - z);
            return z;
        }
    };

    /** Renders one note of a voice into `out` (mono), starting at sample `start`. */
    inline void renderNote (Voice voice, const Note& n, double bpm, double sr, std::vector<float>& out, double detuneCents)
    {
        const double secondsPerBeat = 60.0 / bpm;
        const auto start = static_cast<size_t> (n.startBeat * secondsPerBeat * sr);
        const double holdSec = n.lengthBeats * secondsPerBeat;
        const double releaseSec = voice == Voice::pad ? 0.9 : (voice == Voice::keys ? 0.35 : 0.08);
        const auto total = static_cast<size_t> ((holdSec + releaseSec) * sr);
        const double f = midiToHz (n.midi) * std::pow (2.0, detuneCents / 1200.0);
        const double dt = f / sr;

        Osc o1, o2, o3, mod;
        o2.phase = 0.33;
        o3.phase = 0.71;
        OnePole lp1, lp2;

        for (size_t i = 0; i < total && start + i < out.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const double rel = t > holdSec ? std::exp (-(t - holdSec) / (releaseSec * 0.25)) : 1.0;
            double s = 0.0;

            switch (voice)
            {
                case Voice::pluck:
                {
                    const double env = std::exp (-t / 0.22);
                    const double cutoff = 600.0 + 7000.0 * std::exp (-t / 0.09);
                    s = lp2.process (lp1.process (o1.saw (dt), cutoff, sr), cutoff, sr) * env;
                    break;
                }
                case Voice::keys:
                {
                    // Two-operator FM "electric piano": index decays quickly.
                    const double env = std::exp (-t / 0.9) * std::min (1.0, t / 0.003);
                    const double index = 1.8 * std::exp (-t / 0.25);
                    const double m = mod.sine (dt) * index;
                    o1.phase = std::fmod (o1.phase + dt + m * dt * 0.5 + 1.0, 1.0);
                    s = std::sin (twoPi * o1.phase) * env;
                    break;
                }
                case Voice::pad:
                {
                    const double env = std::min (1.0, t / 0.6);
                    const double dtA = dt * std::pow (2.0, 9.0 / 1200.0);
                    const double dtB = dt * std::pow (2.0, -8.0 / 1200.0);
                    const double raw = (o1.saw (dt) + o2.saw (dtA) + o3.saw (dtB)) / 3.0;
                    s = lp2.process (lp1.process (raw, 2400.0, sr), 2400.0, sr) * env;
                    break;
                }
                case Voice::lead:
                {
                    const double vib = t > 0.2 ? 1.0 + 0.004 * std::sin (twoPi * 5.2 * t) : 1.0;
                    const double env = std::min (1.0, t / 0.01);
                    s = lp1.process (0.6 * o1.square (dt * vib) + 0.4 * o2.saw (dt * vib), 4000.0, sr) * env;
                    break;
                }
            }
            out[start + i] += static_cast<float> (s * rel * n.velocity);
        }
    }
} // namespace detail

/** Renders a note list with a voice; slight stereo detune for width. */
inline StereoSignal renderVoice (Voice voice, const std::vector<Note>& notes, double bpm, double sr, double seconds,
                                 float gain = 0.25f)
{
    StereoSignal s;
    s.sampleRate = sr;
    const auto n = static_cast<size_t> (seconds * sr);
    s.left.assign (n, 0.0f);
    s.right.assign (n, 0.0f);
    for (const auto& note : notes)
    {
        detail::renderNote (voice, note, bpm, sr, s.left, -3.0);
        detail::renderNote (voice, note, bpm, sr, s.right, +3.0);
    }
    for (size_t i = 0; i < n; ++i)
    {
        s.left[i] *= gain;
        s.right[i] *= gain;
    }
    return s;
}

/** The standard set of synthetic inputs (94 BPM, 4 bars, F# minor). */
struct NamedSignal
{
    std::string name;
    StereoSignal signal;
};

inline std::vector<NamedSignal> standardInputs (double sr = 48000.0)
{
    constexpr double bpm = 94.0;
    const double seconds = 16 * 60.0 / bpm + 1.5;   // 4 bars + tail room

    // F# minor: i - VI - III - VII (F#m, D, A, E).
    const int chords[4][3] = { { 54, 57, 61 }, { 50, 54, 57 }, { 49, 52, 57 }, { 52, 56, 59 } };

    std::vector<Note> pluck, keys, pad, lead, progression;
    for (int bar = 0; bar < 4; ++bar)
    {
        const double b0 = bar * 4.0;
        // Pluck arpeggio in 8ths with a 3-3-2 accent feel.
        for (int step = 0; step < 8; ++step)
        {
            const int note = chords[bar][step % 3] + 12;
            const float vel = (step == 0 || step == 3 || step == 6) ? 1.0f : 0.7f;
            pluck.push_back ({ b0 + step * 0.5, 0.25, note, vel });
        }
        // Keys: off-beat stabs.
        for (double beat : { 0.5, 1.5, 2.5, 3.25 })
            for (int k = 0; k < 3; ++k)
                keys.push_back ({ b0 + beat, 0.4, chords[bar][k] + 12, 0.8f });
        // Pad: whole-bar chords.
        for (int k = 0; k < 3; ++k)
            pad.push_back ({ b0, 4.0, chords[bar][k], 0.7f });
        // Progression: half-note voicings with bass.
        progression.push_back ({ b0, 4.0, chords[bar][0] - 12, 0.8f });
        for (int k = 0; k < 3; ++k)
            for (double beat : { 0.0, 2.0 })
                progression.push_back ({ b0 + beat, 1.8, chords[bar][k] + 12, 0.6f });
    }
    // Lead melody (F# minor pentatonic).
    const int melody[] = { 73, 76, 78, 76, 73, 71, 69, 71, 73, 73, 76, 78, 81, 78, 76, 73 };
    for (int i = 0; i < 16; ++i)
        lead.push_back ({ i * 1.0, 0.9, melody[i], 0.9f });

    return {
        { "pluck", renderVoice (Voice::pluck, pluck, bpm, sr, seconds, 0.35f) },
        { "keys", renderVoice (Voice::keys, keys, bpm, sr, seconds, 0.12f) },
        { "pad", renderVoice (Voice::pad, pad, bpm, sr, seconds, 0.2f) },
        { "lead", renderVoice (Voice::lead, lead, bpm, sr, seconds, 0.3f) },
        { "chords", renderVoice (Voice::keys, progression, bpm, sr, seconds, 0.1f) },
    };
}

} // namespace sunwave::test
