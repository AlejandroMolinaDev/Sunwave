#include "modules/sea/SeaModule.h"

#include "core/dsp/Hash.h"

#include <algorithm>
#include <cmath>

namespace sunwave::sea
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr std::uint64_t noiseSeed = 0x534541, waveSeed = 0x57415645, windSeed = 0x57494e44;
    constexpr double breakPoint = 0.55;   // part of the cycle spent rising

    double smooth (double x) noexcept
    {
        x = std::clamp (x, 0.0, 1.0);
        return x * x * (3.0 - 2.0 * x);
    }
} // namespace

void SeaModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    level.prepare (sampleRate, 0.050);
    width.prepare (sampleRate, 0.050);
    balance.prepare (sampleRate, 0.050);
    ducker.prepare (sampleRate);
    rumbleC = dsp::SvfCoeffs::highPass (55.0, sampleRate, 0.7071);
    reset();
}

void SeaModule::reset() noexcept
{
    waves = {};
    wind = far1 = far2 = rumble = {};
    for (auto* s : { &level, &width, &balance })
        s->snapTo (s->getTarget());
    ducker.reset();
    phase = 0;
    fresh = true;
    wasPlaying = false;
}

void SeaModule::apply (const SeaSettings& s, bool snap) noexcept
{
    settings = s;
    auto set = [snap] (LinearSmoother& smoother, double v)
    {
        snap ? smoother.snapTo (static_cast<float> (v)) : smoother.setTarget (static_cast<float> (v));
    };
    set (level, s.amount * std::pow (10.0, s.levelDb / 20.0));
    set (width, s.width);
    set (balance, s.balance);
    ducker.setAmountDb (s.duckDb);
}

void SeaModule::updateControls (double cycles, bool snap) noexcept
{
    // Play, jumps and loops move the sea to another moment: it gets there in about 50 ms.
    const auto follow = static_cast<float> (1.0 - std::exp (-interval / (0.015 * sampleRate)));
    const double farHz = 14000.0 * std::pow (0.07, settings.distance);
    farC = dsp::SvfCoeffs::lowPass (farHz, sampleRate, 0.6);

    for (size_t s = 0; s < static_cast<size_t> (numSets); ++s)
    {
        // The second set is half a wave behind and quieter; each wave has its own size and, when
        // free, its own timing.
        const double c = cycles + breakPoint - 0.5 * static_cast<double> (s);
        const double n = std::floor (c);
        const auto index = static_cast<std::int64_t> (n);
        const double size = (s == 0 ? 1.0 : 0.5) * (0.8 + 0.2 * dsp::hashBipolar (waveSeed + s, index));
        const double late = settings.sync ? 0.0 : 0.06 * dsp::hashBipolar (waveSeed + 7 + s, index);
        const double x = c - n, crest = breakPoint + late;

        double body, foam, hz;
        if (x < crest)
        {
            const double rise = x / crest;
            body = rise * rise * rise;
            foam = 0.05 * smooth (1.0 - rise * 4.0);
            hz = 260.0 + 500.0 * rise * rise;
        }
        else
        {
            const double after = (x - crest) / (1.0 - crest);
            body = std::exp (-5.0 * after) * (1.0 - smooth ((after - 0.8) / 0.2));
            foam = smooth (after / 0.12) * std::exp (-2.6 * after) * (1.0 - 0.95 * smooth ((after - 0.6) / 0.4)) + 0.05 * smooth ((after - 0.8) / 0.2);
            hz = 760.0 + 6500.0 * smooth (after / 0.08) * std::exp (-3.0 * after);
        }
        bodyOctave[s] += (snap ? 1.0 : follow) * (std::log2 (hz) - bodyOctave[s]);
        hz = std::exp2 (bodyOctave[s]);
        bodyC[s] = dsp::SvfCoeffs::lowPass (hz, sampleRate, 0.8);
        foamC[s] = dsp::SvfCoeffs::highPass (1800.0, sampleRate, 0.7071);
        // Equal loudness for a dull and a bright body (noise power grows with the bandwidth).
        const auto b = static_cast<float> (size * body * std::sqrt (0.4 * sampleRate / hz) * 1.95), f = static_cast<float> (size * foam * 1.75);
        if (snap)
        {
            bodyGain[s] = b;
            foamGain[s] = f;
        }
        bodyStep[s] = follow * (b - bodyGain[s]) / interval;
        foamStep[s] = follow * (f - foamGain[s]) / interval;
    }

    const double gust = 0.55 + 0.45 * dsp::smoothNoise (windSeed, 0.23 * windTime) + 0.2 * dsp::smoothNoise (windSeed + 1, 0.9 * windTime);
    windC = dsp::SvfCoeffs::make (dsp::SvfCoeffs::warp (520.0 * std::exp2 (0.8 * dsp::smoothNoise (windSeed + 2, 0.17 * windTime)), sampleRate), 0.7, 0.0, 0.7, 0.0);
    const auto w = static_cast<float> (std::max (0.05, gust) * 8.5 * std::sqrt (sampleRate / 48000.0));
    if (snap)
        windGain = w;
    windStep = follow * (w - windGain) / interval;
}

void SeaModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const auto& t = ctx.transport;
    const int chans = std::min (io.numChannels, 2);
    if (fresh || (t.isPlaying && ! wasPlaying))
    {
        const double seconds = t.currentLinePpq() * 60.0 / t.bpm;
        freeCycles = seconds / settings.waveSeconds;
        windTime = seconds;
        noisePosition = std::llround (seconds * sampleRate);
    }
    wasPlaying = t.isPlaying;

    const double beatsPerBar = t.beatsPerBar();
    const double barIndex = std::floor (t.barStartPpq / beatsPerBar + 1.0e-6);

    for (int i = 0; i < io.numSamples; ++i)
    {
        if (phase == 0)
        {
            const double cycles = settings.sync ? (barIndex + (t.ppqAt (i) - t.barStartPpq) / beatsPerBar) / settings.waveBars : freeCycles;
            updateControls (cycles, fresh);
            fresh = false;
        }
        phase = (phase + 1) % interval;
        freeCycles += 1.0 / (settings.waveSeconds * sampleRate);
        windTime += 1.0 / sampleRate;

        const float w = width.next(), wind01 = balance.next();
        const double mid = dsp::hashBipolar (noiseSeed, noisePosition);
        const double side[2] { dsp::hashBipolar (noiseSeed + 1, noisePosition), dsp::hashBipolar (noiseSeed + 2, noisePosition) };
        ++noisePosition;
        const float keep = std::sqrt (1.0f - w);
        const float open = std::sqrt (w);

        for (size_t s = 0; s < static_cast<size_t> (numSets); ++s)
        {
            bodyGain[s] += bodyStep[s];
            foamGain[s] += foamStep[s];
        }
        windGain += windStep;

        float loudest = 0.0f;
        for (int c = 0; c < chans; ++c)
            loudest = std::max (loudest, std::abs (io.channel (c)[i]));
        float gain = level.next() * ducker.next (loudest) * (ctx.feed != nullptr ? ctx.feed[i] : 1.0f);
        if (ctx.level != nullptr)
            gain *= ctx.level[i];

        for (int c = 0; c < chans; ++c)
        {
            const auto k = static_cast<size_t> (c);
            const double noise = keep * mid + open * side[c];
            double sea = 0.0;
            for (size_t s = 0; s < static_cast<size_t> (numSets); ++s)
                sea += bodyGain[s] * waves[s][k].body.process (noise, bodyC[s]) + foamGain[s] * waves[s][k].foam.process (noise, foamC[s]);
            const double air = windGain * wind[k].process (noise, windC);
            const double sum = std::sqrt (1.0f - wind01) * sea + std::sqrt (wind01) * air;
            const double y = rumble[k].process (far2[k].process (far1[k].process (sum, farC), farC), rumbleC);
            io.channel (c)[i] += gain * static_cast<float> (y);
        }
    }
}

} // namespace sunwave::sea
