#include "modules/shore/ShoreModule.h"

#include <algorithm>
#include <cmath>

namespace sunwave::shore
{

namespace
{
    constexpr double twoPi = 6.28318530717958647693;
    constexpr double maxPreDelaySeconds = 0.5;
    constexpr double modulationMs = 0.35;   // enough to blur the modes of the network, too little to detune

    // Mutually incommensurate line lengths (ms) at scale 1, and slow LFO rates (Hz).
    constexpr double lineMs[] { 29.71, 37.13, 41.17, 47.39, 53.03, 61.27, 67.43, 73.91 };
    constexpr double lfoHz[] { 0.31, 0.43, 0.37, 0.53, 0.47, 0.61, 0.41, 0.57 };
    constexpr double diffuserMs[] { 4.77, 3.59, 12.73, 9.31 };
    constexpr double tapMs[] { 4.1, 7.3, 11.9, 15.7, 21.1, 26.9, 33.7 };
    constexpr float tapGain[] { 0.9f, -0.75f, 0.65f, 0.55f, -0.45f, 0.35f, -0.3f };
    constexpr double maxScale = 1.7 * 1.6;

    struct SpaceShape
    {
        double scale;         // size of the room
        double highPassHz;    // of the reverb's input
        double lowPassHz;
        double splitHz;       // above it the decay is shortened...
        double highDecay;     // ...to this fraction of Decay (at Damping 50 %)
        float early;
        float diffusion;
        float level;
    };

    constexpr SpaceShape shapes[] {
        { 1.35, 260.0, 14000.0, 5000.0, 0.45, 0.03f, 0.72f, 1.1f },   // Open Air: diffuse, no early, lean lows
        { 0.45, 90.0, 7000.0, 2800.0, 0.35, 0.85f, 0.55f, 0.8f },     // Cabana: small, warm, clear reflections
        { 1.70, 45.0, 3800.0, 1800.0, 0.30, 0.30f, 0.65f, 1.0f },     // Cove: long, dark, resonant
        { 0.75, 140.0, 18000.0, 7000.0, 0.80, 0.0f, 0.75f, 0.9f },    // Plate: bright and smooth
    };
} // namespace

void ShoreModule::Line::prepare (int maxDelay)
{
    int size = 1;
    while (size < maxDelay + 4)
        size <<= 1;
    data.assign (static_cast<size_t> (size), 0.0f);
    mask = size - 1;
    write = written = 0;
}

float ShoreModule::Line::read (double delay) const noexcept
{
    const int whole = static_cast<int> (delay);
    const auto t = static_cast<float> (delay - whole);
    const float a = at (whole - 1), b = at (whole), c = at (whole + 1), d = at (whole + 2);
    const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
    return ((c3 * t + c2) * t + c1) * t + b;
}

void ShoreModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    const double ms = 0.001 * sampleRate;
    for (size_t i = 0; i < line.size(); ++i)
        line[i].prepare (static_cast<int> (lineMs[i] * maxScale * ms) + 32);
    for (size_t k = 0; k < static_cast<size_t> (numDiffusers); ++k)
    {
        diffuserDelay[k] = std::max (1, static_cast<int> (diffuserMs[k] * ms));
        for (auto& side : diffuser)
            side[k].prepare (diffuserDelay[k] + 1);
    }
    for (auto& e : early)
        e.prepare (static_cast<int> (tapMs[numTaps - 1] * maxScale * ms) + 4);
    for (auto& p : preDelay)
        p.prepare (static_cast<int> (maxPreDelaySeconds * sampleRate) + 32);
    preDelayGlide.prepare (sampleRate, 0.050);
    sizeGlide.prepare (sampleRate / interval, 0.150);
    mix.prepare (sampleRate, 0.030);
    spaceFade.prepare (sampleRate, 0.040);
    ducker.prepare (sampleRate);
    reset();
}

void ShoreModule::clearNetwork() noexcept
{
    for (auto& l : line)
        l.clear();
    for (auto& side : diffuser)
        for (auto& d : side)
            d.clear();
    for (auto& e : early)
        e.clear();
    split = {};
}

void ShoreModule::reset() noexcept
{
    clearNetwork();
    for (auto& p : preDelay)
        p.reset();
    inputHigh = {};
    inputLow = {};
    for (size_t i = 0; i < lfo.size(); ++i)
        lfo[i] = static_cast<double> (i) / numLines;
    mix.snapTo (mix.getTarget());
    spaceFade.snapTo (1.0f);
    ducker.reset();
    current = settings.space;
    phase = 0;
    fresh = true;
}

void ShoreModule::apply (const ShoreSettings& s, bool snap) noexcept
{
    settings = s;
    snap ? mix.snapTo (s.mix) : mix.setTarget (s.mix);
    if (snap)
        current = s.space;
    ducker.setAmountDb (s.duckDb);
    tail.store (s.decaySeconds + maxPreDelaySeconds, std::memory_order_relaxed);
}

void ShoreModule::updateControls (bool snap) noexcept
{
    // A new space is swapped in while the reverb is faded out.
    if (settings.space != current)
    {
        if (exactlyEqual (spaceFade.getCurrent(), 0.0f))
        {
            current = settings.space;
            clearNetwork();
            snap = true;
        }
        spaceFade.setTarget (0.0f);
    }
    else
    {
        spaceFade.setTarget (1.0f);
    }

    const auto& shape = shapes[static_cast<size_t> (current)];
    const double follow = snap ? 1.0 : 1.0 - std::exp (-interval / (0.050 * sampleRate));
    decay += follow * (settings.decaySeconds - decay);
    damping += follow * (settings.damping - damping);

    const double sizeTarget = shape.scale * (0.4 + 1.2 * settings.size);
    if (snap)
        sizeGlide.snapTo (sizeTarget);
    sizeGlide.setTarget (sizeTarget);
    const double scale = sizeGlide.next();

    inputHighC = dsp::SvfCoeffs::highPass (shape.highPassHz, sampleRate, 0.7071);
    inputLowC = dsp::SvfCoeffs::lowPass (shape.lowPassHz, sampleRate, 0.7071);
    splitCoeff = static_cast<float> (1.0 - std::exp (-twoPi * shape.splitHz / sampleRate));
    earlyGain = shape.early;
    diffusion = shape.diffusion;

    const double ms = 0.001 * sampleRate;
    const double highDecay = decay * std::pow (shape.highDecay, 2.0 * damping);
    double lost = 0.0;
    for (size_t i = 0; i < line.size(); ++i)
    {
        lfo[i] += lfoHz[i] * interval / sampleRate;
        lfo[i] -= std::floor (lfo[i]);
        const double seconds = 0.001 * lineMs[i] * scale;
        const double target = lineMs[i] * scale * ms + modulationMs * ms * std::sin (twoPi * lfo[i]);
        if (snap)
            length[i] = target;
        lengthStep[i] = (target - length[i]) / interval;
        const double low = std::pow (10.0, -3.0 * seconds / decay), high = std::pow (10.0, -3.0 * seconds / highDecay);
        if (snap)
        {
            lowGain[i] = static_cast<float> (low);
            highGain[i] = static_cast<float> (high);
        }
        lowStep[i] = (static_cast<float> (low) - lowGain[i]) / interval;
        highStep[i] = (static_cast<float> (high) - highGain[i]) / interval;
        lost += (1.0 - low * low) / numLines;
    }
    for (size_t k = 0; k < tapDelay.size(); ++k)
        tapDelay[k] = static_cast<int> (tapMs[k] * scale * ms);

    // Same loudness for short and long decays: the network stores energy in proportion to them.
    const auto gain = static_cast<float> (shape.level * std::sqrt (lost));
    if (snap)
        outputGain = gain;
    outputStep = (gain - outputGain) / interval;
}

void ShoreModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int chans = std::min (io.numChannels, 2);
    const double beats = preDelays[std::clamp (settings.preDelaySync, 0, numPreDelays - 1)].beats;
    double preSeconds = beats > 0.0 ? beats * 60.0 / ctx.transport.bpm : settings.preDelayMs * 0.001;
    while (preSeconds > maxPreDelaySeconds)   // slow tempos: still on the grid
        preSeconds *= 0.5;
    preDelayGlide.setTarget (dsp::SincDelay::minDelay + preSeconds * sampleRate);

    for (int i = 0; i < io.numSamples; ++i)
    {
        if (phase == 0)
        {
            if (fresh)
                preDelayGlide.snapTo (preDelayGlide.getTarget());
            updateControls (fresh);
            fresh = false;
        }
        phase = (phase + 1) % interval;

        // --- input: minus the echoes not sent here, pre-delay, tone
        const float fade = spaceFade.next();   // on both ends: no step enters the new space
        float loudest = 0.0f;
        float x[2] {};
        const double pre = preDelayGlide.next();
        for (int c = 0; c < 2; ++c)
        {
            const auto k = static_cast<size_t> (c);
            const int source = std::min (c, chans - 1);
            float in = io.channel (source)[i];
            loudest = std::max (loudest, std::abs (in));
            if (echoBus != nullptr && echoBus->withheld[static_cast<size_t> (source)] != nullptr)
                in -= echoBus->withheld[static_cast<size_t> (source)][i];
            preDelay[k].push (in * (ctx.feed != nullptr ? ctx.feed[i] : 1.0f));
            const double y = inputHigh[k].process (preDelay[k].read (sinc, pre), inputHighC);
            x[c] = fade * static_cast<float> (inputLow[k].process (y, inputLowC));
        }

        // --- early reflections (each side hears both, at different times)
        float reflections[2] {};
        for (int c = 0; c < 2; ++c)
            early[static_cast<size_t> (c)].push (x[c]);
        if (earlyGain > 0.0f)
            for (size_t k = 0; k < tapDelay.size(); ++k)
            {
                reflections[0] += tapGain[k] * early[k & 1].at (tapDelay[k]);
                reflections[1] += tapGain[k] * early[1 - (k & 1)].at (tapDelay[k] + 3 * static_cast<int> (k) + 5);
            }

        // --- diffusion
        for (int c = 0; c < 2; ++c)
            for (size_t k = 0; k < static_cast<size_t> (numDiffusers); ++k)
            {
                auto& d = diffuser[static_cast<size_t> (c)][k];
                const float delayed = d.at (diffuserDelay[k] - 1);
                const float v = x[c] - diffusion * delayed;
                d.push (v);
                x[c] = delayed + diffusion * v;
            }

        // --- late network: read, two-band decay, orthogonal (Hadamard) feedback
        std::array<float, numLines> s, tap;
        for (size_t k = 0; k < s.size(); ++k)
        {
            length[k] += lengthStep[k];
            lowGain[k] += lowStep[k];
            highGain[k] += highStep[k];
            const float y = line[k].read (length[k] - 1.0);
            tap[k] = y;
            split[k] += splitCoeff * (y - split[k]);
            s[k] = lowGain[k] * split[k] + highGain[k] * (y - split[k]);
        }
        // The output is taken before the decay gains: its level does not depend on them.
        const float left = tap[0] - tap[2] + tap[4] - tap[6], right = tap[1] - tap[3] + tap[5] - tap[7];
        for (size_t half = 1; half < s.size(); half <<= 1)
            for (size_t a = 0; a < s.size(); a += 2 * half)
                for (size_t b = a; b < a + half; ++b)
                {
                    const float u = s[b], v = s[b + half];
                    s[b] = u + v;
                    s[b + half] = u - v;
                }
        for (size_t k = 0; k < s.size(); ++k)
            line[k].push (0.35355339f * s[k] + (k & 1 ? x[1] : x[0]));

        // --- output
        outputGain += outputStep;
        const float gain = mix.next() * fade * ducker.next (loudest) * (ctx.level != nullptr ? ctx.level[i] : 1.0f);
        const float wet[2] { gain * (0.5f * outputGain * left + 0.35f * earlyGain * reflections[0]),
                             gain * (0.5f * outputGain * right + 0.35f * earlyGain * reflections[1]) };
        if (chans > 1)
            for (int c = 0; c < 2; ++c)
                io.channel (c)[i] += wet[c];
        else
            io.channel (0)[i] += 0.70710678f * (wet[0] + wet[1]);
    }
}

} // namespace sunwave::shore
