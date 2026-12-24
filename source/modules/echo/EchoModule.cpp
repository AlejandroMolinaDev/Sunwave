#include "modules/echo/EchoModule.h"

#include <algorithm>
#include <cmath>

namespace sunwave::echo
{

namespace
{
    constexpr double twoPi = 6.28318530717958647693;
    constexpr double wowHz = 0.8;
    constexpr double springMs[] { 0.71, 1.13, 1.67, 2.39, 3.07 };
    constexpr float springGain = 0.62f;

    /** Limiter of the loop: transparent up to 0 dBFS, never above +6 dBFS. */
    float limit (float x) noexcept
    {
        const float a = std::abs (x);
        return a <= 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f), x);
    }
} // namespace

Character characterFor (Mode mode) noexcept
{
    switch (mode)
    {
        case Mode::clean: return {};
        case Mode::tape:  return { 6500.0, 45.0, 0.6, 0.45, 0.0 };
        case Mode::dub:   return { 3200.0, 170.0, 0.9, 0.12, 0.45 };
    }
    return {};
}

Character blend (const Character& a, const Character& b, double t) noexcept
{
    auto geometric = [t] (double x, double y) { return x * std::pow (y / x, t); };
    auto linear = [t] (double x, double y) { return x + t * (y - x); };
    return { geometric (a.lowPassHz, b.lowPassHz), geometric (a.highPassHz, b.highPassHz),
             linear (a.saturation, b.saturation), linear (a.wowMs, b.wowMs), linear (a.spring, b.spring) };
}

void EchoModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    maxDelay = static_cast<int> (maxSeconds * sampleRate);
    for (auto& c : ch)
    {
        c.line.prepare (maxDelay + static_cast<int> (0.01 * sampleRate));
        for (size_t k = 0; k < c.spring.size(); ++k)
            c.spring[k].assign (static_cast<size_t> (std::max (1.0, springMs[k] * 0.001 * sampleRate)), 0.0f);
    }
    for (auto& w : withheldData)
        w.assign (static_cast<size_t> (spec.maxBlockSize), 0.0f);
    for (auto* s : { &feedback, &pingPong, &mix, &withhold, &saturation, &spring, &lowOctave, &highOctave })
        s->prepare (sampleRate, 0.030);
    glide.prepare (sampleRate, 0.080);
    wowMs.prepare (sampleRate, 0.050);
    wowMotion.prepare (sampleRate, 0.010);
    fadeLength = std::max (1, static_cast<int> (0.030 * sampleRate));
    ducker.prepare (sampleRate);
    reset();
}

void EchoModule::reset() noexcept
{
    for (auto& c : ch)
    {
        c.line.reset();
        c.lowPass.reset();
        c.highPass.reset();
        for (auto& s : c.spring)
            std::fill (s.begin(), s.end(), 0.0f);
        c.springPos = {};
    }
    for (auto* s : { &feedback, &pingPong, &mix, &withhold, &saturation, &spring, &lowOctave, &highOctave })
        s->snapTo (s->getTarget());
    wowMs.snapTo (wowMs.getTarget());
    ducker.reset();
    fadeLeft = 0;
    fresh = true;
    wasPlaying = false;
    phase = 0;
    clearBus();
}

void EchoModule::apply (const EchoSettings& s, bool snap) noexcept
{
    settings = s;
    auto set = [snap] (LinearSmoother& smoother, double v)
    {
        snap ? smoother.snapTo (static_cast<float> (v)) : smoother.setTarget (static_cast<float> (v));
    };
    set (feedback, std::clamp (s.feedback, 0.0f, 0.95f));
    set (pingPong, s.pingPong ? 1.0 : 0.0);
    set (mix, s.mix);
    set (withhold, 1.0f - s.sendToShore);
    set (saturation, s.character.saturation);
    set (spring, s.character.spring);
    set (lowOctave, std::log2 (std::min (s.toneHz, s.character.lowPassHz)));
    set (highOctave, std::log2 (s.character.highPassHz));
    snap ? wowMs.snapTo (s.character.wowMs) : wowMs.setTarget (s.character.wowMs);
    ducker.setAmountDb (s.duckDb);
    if (snap)
        updateTail (settings.sync ? 60.0 / 120.0 * std::max (1.0, divisions[std::clamp (s.division, 0, numDivisions - 1)].beats) : s.timeMs * 0.001);
}

void EchoModule::updateTail (double seconds) noexcept
{
    // Repeats fall by `feedback` each; -60 dB, capped at a minute.
    const double fb = std::max (0.001, static_cast<double> (settings.feedback));
    tail.store (std::min (60.0, seconds * (1.0 + 3.0 / -std::log10 (fb))), std::memory_order_relaxed);
}

double EchoModule::targetDelay (const TransportState& t) const noexcept
{
    double seconds = settings.timeMs * 0.001;
    if (settings.sync)
    {
        const auto& d = divisions[std::clamp (settings.division, 0, numDivisions - 1)];
        seconds = (d.bars > 0.0 ? d.bars * t.beatsPerBar() : d.beats) * 60.0 / t.bpm;
        while (seconds > maxSeconds)   // very slow tempos: still on the grid
            seconds *= 0.5;
    }
    return std::clamp (seconds * sampleRate, static_cast<double> (dsp::SincDelay::minDelay), static_cast<double> (maxDelay));
}

float EchoModule::runSpring (Channel& c, float x) noexcept
{
    for (size_t k = 0; k < c.spring.size(); ++k)
    {
        auto& buffer = c.spring[k];
        int& p = c.springPos[k];
        const float delayed = buffer[static_cast<size_t> (p)];
        const float v = x - springGain * delayed;
        buffer[static_cast<size_t> (p)] = v;
        p = p + 1 < static_cast<int> (buffer.size()) ? p + 1 : 0;
        x = delayed + springGain * v;
    }
    return x;
}

void EchoModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const auto& t = ctx.transport;
    const int chans = std::min (io.numChannels, 2);
    const double target = targetDelay (t);

    if (fresh || (t.isPlaying && ! wasPlaying))
        wowPhase = std::fmod (std::abs (t.currentLinePpq()) * 60.0 / t.bpm * wowHz, 1.0);
    wasPlaying = t.isPlaying;
    if (fresh)
    {
        delay = target;
        glide.snapTo (target);
        gliding = false;
    }

    glide.setTarget (target);

    updateTail (target / sampleRate);

    for (int i = 0; i < io.numSamples; ++i)
    {
        if (phase == 0)
        {
            const double lowHz = std::exp2 (lowOctave.getCurrent());
            lowC = dsp::SvfCoeffs::lowPass (lowHz, sampleRate, 0.7071);
            // The loop's low-pass delays every repeat a little (3 samples at 5 kHz): read that
            // much earlier, so repeats stay on the grid however many there are.
            filterDelay = 1.0 / (std::sqrt (2.0) * dsp::SvfCoeffs::warp (lowHz, sampleRate));
            highC = dsp::SvfCoeffs::highPass (std::exp2 (highOctave.getCurrent()), sampleRate, 0.7071);
        }
        phase = (phase + 1) % interval;
        lowOctave.skip (1);
        highOctave.skip (1);

        // --- read position
        // Tape and Dub glide like a motor (at most 0.8 samples per sample, so a big jump does not
        // squeal); Clean crossfades, but follows small changes (tempo ramps) by gliding too:
        // chained crossfades would comb.
        const bool wantGlide = settings.character.wowMs > 0.0 || std::abs (target - delay) < 0.02 * delay;
        if (fadeLeft == 0 && wantGlide != gliding)
        {
            gliding = wantGlide;
            glide.snapTo (delay);
            glide.setTarget (target);
        }
        if (gliding)
        {
            delay += std::clamp (glide.next() - delay, -0.8, 0.8);
        }
        else if (fadeLeft == 0 && std::abs (target - delay) > 1.0e-6)
        {
            nextDelay = target;
            fadeLeft = fadeLength;
        }
        wowPhase += wowHz / sampleRate;
        if (wowPhase >= 1.0)
            wowPhase -= 1.0;
        wowMotion.setTarget (wowMs.next() * 0.001 * sampleRate * std::sin (twoPi * wowPhase) - filterDelay);
        if (fresh)
        {
            wowMotion.snapTo (wowMotion.getTarget());
            fresh = false;
        }
        const double wow = wowMotion.next();
        const float crossfade = fadeLeft > 0 ? 1.0f - static_cast<float> (fadeLeft) / static_cast<float> (fadeLength) : 0.0f;

        const float fbNow = feedback.next(), pp = pingPong.next(), sat = saturation.next(), spr = spring.next();
        const float level = mix.next(), held = withhold.next();

        const float feed = ctx.feed != nullptr ? ctx.feed[i] : 1.0f;
        float in[2] {}, repeat[2] {};
        float loudest = 0.0f;
        for (int c = 0; c < chans; ++c)
        {
            auto& channel = ch[static_cast<size_t> (c)];
            in[c] = io.channel (c)[i];
            loudest = std::max (loudest, std::abs (in[c]));

            float x = channel.line.read (sinc, delay - 1.0 + wow);   // -1: read before this sample is written
            if (fadeLeft > 0)
                x += crossfade * (channel.line.read (sinc, nextDelay - 1.0 + wow) - x);

            double y = channel.highPass.process (channel.lowPass.process (x, lowC), highC);
            if (sat > 0.0f)
                y += sat * (std::tanh (1.4 * y) / 1.4 - y);
            auto z = static_cast<float> (y);
            z += spr * (runSpring (channel, z) - z);   // always running: it never starts from empty
            repeat[c] = limit (z);
        }

        if (chans > 1)
        {
            const float mono = 0.5f * (in[0] + in[1]);
            ch[0].line.push (feed * (in[0] + pp * (mono - in[0])) + fbNow * (repeat[0] + pp * (repeat[1] - repeat[0])));
            ch[1].line.push (feed * in[1] * (1.0f - pp) + fbNow * (repeat[1] + pp * (repeat[0] - repeat[1])));
        }
        else
        {
            ch[0].line.push (feed * in[0] + fbNow * repeat[0]);
        }

        if (fadeLeft > 0 && --fadeLeft == 0)
            delay = nextDelay;

        const float gain = level * ducker.next (loudest) * (ctx.level != nullptr ? ctx.level[i] : 1.0f);
        for (int c = 0; c < chans; ++c)
        {
            const float wet = gain * repeat[c];
            io.channel (c)[i] = in[c] + wet;
            withheldData[static_cast<size_t> (c)][static_cast<size_t> (i)] = held * wet;
        }
    }
    for (int c = 0; c < chans; ++c)
        bus.withheld[static_cast<size_t> (c)] = withheldData[static_cast<size_t> (c)].data();
}

} // namespace sunwave::echo
