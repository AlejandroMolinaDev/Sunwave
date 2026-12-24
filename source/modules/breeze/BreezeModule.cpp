#include "modules/breeze/BreezeModule.h"

#include "core/dsp/Hash.h"

#include <algorithm>
#include <cmath>

namespace sunwave::breeze
{

namespace
{
    constexpr double twoPi = 6.28318530717958647693;
    constexpr double maxAmplitudeMs = 3.0;
    constexpr double driftHz = 0.13, driftAmount = 0.2;   // of the voice amplitude
    constexpr double flutterHz = 6.3, flutterMaxCents = 4.0;
    constexpr std::uint64_t driftSeed = 0x4252455a;        // "BREZ"

    // Per voice: centre delay, start phase, rate offset at full spread.
    constexpr std::array<double, 4> centreMs { 8.0, 17.0, 12.5, 21.5 };
    constexpr std::array<double, 4> startPhase { 0.0, 0.5, 0.25, 0.75 };
    constexpr std::array<double, 4> rateOffset { 0.0, 0.13, -0.11, 0.07 };

    double fraction (double x) noexcept { return x - std::floor (x); }

    /** Delay amplitude (ms) of a sine at `hz` whose peak pitch deviation is `cents`. */
    double amplitudeFor (double cents, double hz) noexcept
    {
        return 1000.0 * (std::exp2 (cents / 1200.0) - 1.0) / (twoPi * hz);
    }
} // namespace

void BreezeModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    for (auto& l : line)
        l.prepare (static_cast<int> (lineSeconds * sampleRate));
    for (auto& v : voice)
    {
        v.gain.prepare (sampleRate, 0.050);
        v.pan.prepare (sampleRate, 0.050);
    }
    mix.prepare (sampleRate, 0.020);
    swayBlend.prepare (sampleRate, 0.030);
    for (auto* s : { &rate, &wowRate, &spread })
        s->prepare (sampleRate, 0.050);
    for (auto* s : { &amplitudeMs, &wowMs, &flutterMs })
        s->prepare (sampleRate / interval, 0.050);
    bridgeLength = std::max (1, static_cast<int> (0.050 * sampleRate));
    quietLimit = static_cast<int> (lineSeconds * sampleRate);
    reset();
}

void BreezeModule::reset() noexcept
{
    for (auto& l : line)
        l.reset();
    // Settings that moved while the module was off take effect at once: no pitch swoop on entry.
    for (auto& v : voice)
        for (auto* s : { &v.gain, &v.pan })
            s->snapTo (s->getTarget());
    for (auto* s : { &rate, &spread, &mix, &wowRate, &swayBlend })
        s->snapTo (s->getTarget());
    for (auto* g : { &amplitudeMs, &wowMs, &flutterMs })
        g->snapTo (g->getTarget());
    needsAnchor = true;
    wasPlaying = false;
    bridgeLeft = controlLeft = 0;
    quietSamples = quietLimit;
}

void BreezeModule::apply (const BreezeSettings& s, bool snap) noexcept
{
    auto set = [snap] (LinearSmoother& smoother, double v)
    {
        snap ? smoother.snapTo (static_cast<float> (v)) : smoother.setTarget (static_cast<float> (v));
    };
    auto glide = [snap] (dsp::DelayGlide& g, double v) { snap ? g.snapTo (v) : g.setTarget (v); };
    const int count = std::clamp (s.voices, 2, maxVoices);
    for (int i = 0; i < maxVoices; ++i)
    {
        constexpr double pans[] { -1.0, 1.0, -0.4, 0.4 };
        set (voice[static_cast<size_t> (i)].gain, i < count ? 1.0 / std::sqrt (count) : 0.0);
        set (voice[static_cast<size_t> (i)].pan, count == 3 && i == 2 ? 0.0 : pans[i]);
    }
    // Depth sets the pitch deviation; the delay excursion is capped so voices stay in 5-25 ms.
    const double cents = 8.0 + 22.0 * s.spread;
    set (rate, s.rateHz);
    glide (amplitudeMs, s.depth * std::min (maxAmplitudeMs, amplitudeFor (cents, s.rateHz)));
    set (spread, s.spread);
    set (mix, s.mix);
    set (wowRate, s.wowRateHz);
    glide (wowMs, amplitudeFor (s.wowCents, s.wowRateHz));
    glide (flutterMs, amplitudeFor (flutterMaxCents * s.flutter, flutterHz));
    set (swayBlend, s.wowCents > 0.0f || s.flutter > 0.0f ? 1.0 : 0.0);
}

void BreezeModule::anchor (double seconds) noexcept
{
    for (size_t i = 0; i < voice.size(); ++i)
        voice[i].phase = fraction (startPhase[i] + seconds * rate.getCurrent() * (1.0 + rateOffset[i] * spread.getCurrent()));
    drift = seconds * driftHz;
    wowPhase = fraction (seconds * wowRate.getCurrent());
    flutterPhase = fraction (seconds * flutterHz);
}

/**
 * Moves the LFOs on by `steps` samples and aims every read position and voice gain at its value
 * there; process() ramps towards them. The LFOs are slow (at most 6.3 Hz), so straight lines of
 * 16 samples follow them far below audibility at a fraction of the cost.
 */
void BreezeModule::updateControls (int steps, bool jump) noexcept
{
    const double dt = steps / sampleRate, msToSamples = 0.001 * sampleRate;
    const double wow = wowMs.next(), flutter = flutterMs.next(), amp = amplitudeMs.next();
    for (auto* smoother : { &rate, &spread, &wowRate })
        smoother->skip (steps);
    const double r = rate.getCurrent(), sp = spread.getCurrent();
    wowPhase = fraction (wowPhase + wowRate.getCurrent() * dt);
    flutterPhase = fraction (flutterPhase + flutterHz * dt);
    drift += driftHz * dt;
    const double sway = wow * (1.0 + std::sin (twoPi * wowPhase)) + flutter * (1.0 + std::sin (twoPi * flutterPhase));

    std::array<double, maxVoices + 1> target;   // [0 .. 3] voices, [4] the direct signal through Sway
    for (size_t v = 0; v < maxVoices; ++v)
    {
        auto& vo = voice[v];
        vo.phase = fraction (vo.phase + r * (1.0 + rateOffset[v] * sp) * dt);
        const double wander = driftAmount * dsp::smoothNoise (driftSeed + v, drift);
        target[v] = msToSamples * (centreMs[v] + sway + amp * ((1.0 - driftAmount) * std::sin (twoPi * vo.phase) + wander));

        vo.gain.skip (steps);
        vo.pan.skip (steps);
        const float p = vo.pan.getCurrent() * static_cast<float> (sp), g = vo.gain.getCurrent();
        const float side[2] { g * std::sqrt (1.0f - p), g * std::sqrt (1.0f + p) };
        for (size_t c = 0; c < 2; ++c)
        {
            if (jump)
                vo.level[c] = side[c];
            vo.levelStep[c] = (side[c] - vo.level[c]) / static_cast<float> (steps);
        }
    }
    target[maxVoices] = dsp::SincDelay::minDelay + msToSamples * sway;

    // After a re-anchoring while something sounds, positions glide over from where they were.
    if (bridgeLeft > 0)
    {
        bridgeLeft = std::max (0, bridgeLeft - steps);
        const double x = static_cast<double> (bridgeLeft) / bridgeLength;
        for (size_t k = 0; k < target.size(); ++k)
            target[k] += bridge[k] * x * x * (3.0 - 2.0 * x);
    }
    for (size_t k = 0; k < target.size(); ++k)
    {
        if (jump)
            delay[k] = target[k];
        delayStep[k] = (target[k] - delay[k]) / steps;
    }
}

void BreezeModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const auto& t = ctx.transport;
    const bool playStarted = t.isPlaying && ! wasPlaying;
    wasPlaying = t.isPlaying;
    if (needsAnchor || playStarted)
    {
        const auto before = delay;
        const bool sounding = ! needsAnchor && quietSamples < quietLimit;
        anchor (t.currentLinePpq() * 60.0 / t.bpm);
        bridgeLeft = 0;
        updateControls (1, true);
        if (sounding)
        {
            for (size_t k = 0; k < delay.size(); ++k)
                bridge[k] = before[k] - delay[k];
            bridgeLeft = bridgeLength;
            delay = before;
        }
        controlLeft = 0;
        needsAnchor = false;
    }

    const int chans = std::min (io.numChannels, 2);
    for (int i = 0; i < io.numSamples; ++i)
    {
        if (controlLeft == 0)
        {
            updateControls (interval, false);
            controlLeft = interval;
        }
        --controlLeft;

        float in[2] {};
        bool loud = false;
        for (int c = 0; c < chans; ++c)
        {
            in[c] = io.channel (c)[i];
            line[static_cast<size_t> (c)].push (in[c]);
            loud = loud || std::abs (in[c]) > 1.0e-5f;
        }
        quietSamples = loud ? 0 : std::min (quietLimit, quietSamples + 1);

        for (size_t k = 0; k < delay.size(); ++k)
            delay[k] += delayStep[k];
        const float m = mix.next(), swayOn = swayBlend.next();

        float wet[2] {};
        for (size_t v = 0; v < maxVoices; ++v)
        {
            auto& vo = voice[v];
            for (size_t c = 0; c < 2; ++c)
                vo.level[c] += vo.levelStep[c];
            if (m <= 0.0f || (vo.level[0] <= 1.0e-6f && vo.level[1] <= 1.0e-6f))
                continue;
            if (chans > 1)
                for (size_t c = 0; c < 2; ++c)
                    wet[c] += vo.level[c] * line[c].read (sinc, delay[v]);
            else
                wet[0] += 0.70710678f * std::sqrt (vo.level[0] * vo.level[0] + vo.level[1] * vo.level[1]) * line[0].read (sinc, delay[v]);
        }

        // Constant power with finite slopes at both ends (a square-root law would click there).
        if (! exactlyEqual (m, lawMix))
        {
            lawMix = m;
            dryGain = m >= 1.0f ? 0.0f : static_cast<float> (std::cos (0.25 * twoPi * m));
            wetGain = m >= 1.0f ? 1.0f : static_cast<float> (std::sin (0.25 * twoPi * m));
        }
        for (int c = 0; c < chans; ++c)
        {
            float direct = in[c];
            if (swayOn > 0.0f)
                direct += swayOn * (line[static_cast<size_t> (c)].read (sinc, delay[maxVoices]) - direct);
            io.channel (c)[i] = dryGain * direct + wetGain * wet[c];
        }
    }
}

} // namespace sunwave::breeze
