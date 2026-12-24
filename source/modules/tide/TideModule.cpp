#include "modules/tide/TideModule.h"

#include <algorithm>
#include <cmath>

namespace sunwave::tide
{

void TideModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    lfo.prepare (sampleRate);
    filterRestLimit = static_cast<int> (0.1 * sampleRate);
    for (auto* s : { &volume, &pan, &filter, &filterBlend, &steep, &cutoffOctave, &resonance, &lowWeight, &bandWeight, &highWeight })
        s->prepare (sampleRate, rampSeconds);
    reset();
}

void TideModule::reset() noexcept
{
    lfo.reset();
    for (auto* s : { &volume, &pan, &filter, &filterBlend, &steep, &cutoffOctave, &resonance, &lowWeight, &bandWeight, &highWeight })
        s->snapTo (s->getTarget());
    ch = {};
    uiValue.store (0.0f, std::memory_order_relaxed);
}

void TideModule::apply (const TideSettings& s, bool snap) noexcept
{
    lfo.setSettings (s.lfo);
    auto set = [snap] (LinearSmoother& smoother, float v) { snap ? smoother.snapTo (v) : smoother.setTarget (v); };
    set (volume, s.volumeDepth);
    set (pan, s.panDepth);
    set (filter, s.filterDepth);
    if (! exactlyEqual (s.filterDepth, 0.0f))
    {
        filterRest = 0;
        set (filterBlend, 1.0f);
    }
    else if (snap)
    {
        set (filterBlend, 0.0f);
    }
    set (steep, s.steepFilter ? 1.0f : 0.0f);
    set (cutoffOctave, std::log2 (std::max (1.0f, s.cutoffHz)));
    set (resonance, s.resonance);
    set (lowWeight, s.filterType == FilterType::lowPass ? 1.0f : 0.0f);
    set (bandWeight, s.filterType == FilterType::bandPass ? 1.0f : 0.0f);
    set (highWeight, s.filterType == FilterType::highPass ? 1.0f : 0.0f);
}

void TideModule::processFilter (const AudioView& io, int start, int n, const float* mod) noexcept
{
    const int chans = std::min (io.numChannels, 2);
    const double maxHz = std::min (20000.0, 0.45 * sampleRate);

    for (int i = 0; i < n; ++i)
    {
        const double depth = filter.next(), octave = cutoffOctave.next(), reso = resonance.next();
        const double wl = lowWeight.next(), wb = bandWeight.next(), wh = highWeight.next();
        if (exactlyEqual (filter.getTarget(), 0.0f) && ++filterRest == filterRestLimit)
            filterBlend.setTarget (0.0f);
        const float blend = filterBlend.next();
        const float steepness = steep.next();
        if (exactlyEqual (blend, 0.0f))
        {
            ch = {};   // out of the path; it starts again from silence
            continue;
        }

        // Cutoff and coefficients per sample: fast shapes sweep without zipper noise.
        const double hz = std::clamp (std::exp2 (octave + filterOctaves * depth * mod[i]), 20.0, maxHz);
        const double g = dsp::SvfCoeffs::warp (hz, sampleRate);
        const double boost = std::exp2 (3.5 * reso);
        auto coeffs = [=] (double q)
        {
            const double k = 1.0 / q;   // the band output times k peaks at unity gain
            return dsp::SvfCoeffs::make (g, k, wh, k * (wb - wh), wl - wh);
        };

        const bool useGentle = steepness < 1.0f, useSteep = steepness > 0.0f;
        const auto cGentle = useGentle ? coeffs (0.70710678 * boost) : dsp::SvfCoeffs {};
        const auto cA = useSteep ? coeffs (0.54119610) : dsp::SvfCoeffs {};
        const auto cB = useSteep ? coeffs (1.30656296 * boost) : dsp::SvfCoeffs {};

        for (int c = 0; c < chans; ++c)
        {
            auto& st = ch[static_cast<size_t> (c)];
            float& x = io.channel (c)[start + i];
            double y = 0.0;
            if (useGentle)
                y = (1.0 - steepness) * st.gentle.process (x, cGentle);
            else
                st.gentle.reset();
            if (useSteep)
                y += steepness * st.steepB.process (st.steepA.process (x, cA), cB);
            else
            {
                st.steepA.reset();
                st.steepB.reset();
            }
            x = static_cast<float> (x + blend * (y - x));
        }
    }
}

void TideModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    float mod[chunk];
    for (int start = 0; start < io.numSamples; start += chunk)
    {
        const int n = std::min (chunk, io.numSamples - start);
        lfo.process (ctx.transport, start, n, mod);
        processFilter (io, start, n, mod);

        float gain[chunk], left[chunk], right[chunk];
        for (int i = 0; i < n; ++i)
        {
            // Volume only attenuates: gain 1 at the crest (depth > 0) or at the trough (depth < 0).
            const float v = volume.next();
            gain[i] = 1.0f - 0.5f * (std::abs (v) - v * mod[i]);
            // Constant-power pan: L^2 + R^2 does not change; exactly 1 in the centre.
            const float p = pan.next() * mod[i];
            const float angle = 0.785398163f * (1.0f + p);
            left[i] = exactlyEqual (p, 0.0f) ? 1.0f : 1.41421356f * std::cos (angle);
            right[i] = exactlyEqual (p, 0.0f) ? 1.0f : 1.41421356f * std::sin (angle);
        }

        const bool stereo = io.numChannels > 1;
        for (int c = 0; c < std::min (io.numChannels, 2); ++c)
        {
            float* x = io.channel (c) + start;
            const float* side = c == 0 ? left : right;
            for (int i = 0; i < n; ++i)
                x[i] *= stereo ? gain[i] * side[i] : gain[i];
        }
        uiValue.store (mod[n - 1], std::memory_order_relaxed);
        uiCycles.store (lfo.cyclesNow(), std::memory_order_relaxed);
    }
}

} // namespace sunwave::tide
