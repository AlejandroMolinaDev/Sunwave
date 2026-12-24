#include "modules/tone/ToneModule.h"

#include <algorithm>

namespace sunwave
{

void ToneModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    sunlight.prepare (sampleRate, rampSeconds);
    air.prepare (sampleRate, rampSeconds);
    reset();
}

void ToneModule::reset() noexcept
{
    for (auto& c : ch)
        c = Channel {};
    neutral = true;
    phase = 0;
    updateCoeffs (0.0, 0.0);   // flat coefficients (identity) until the first update
}

void ToneModule::setGains (float sunlightDb, float airDb) noexcept
{
    sunlight.setTarget (sunlightDb);
    air.setTarget (airDb);
}

void ToneModule::snapGains (float sunlightDb, float airDb) noexcept
{
    sunlight.snapTo (sunlightDb);
    air.snapTo (airDb);
}

void ToneModule::updateCoeffs (double sunlightDb, double airDb) noexcept
{
    lowC = dsp::SvfCoeffs::lowShelf (pivotHz, sampleRate, tiltQ, -sunlightDb);
    highC = dsp::SvfCoeffs::highShelf (pivotHz, sampleRate, tiltQ, sunlightDb);
    airC = dsp::SvfCoeffs::highShelf (airHz, sampleRate, airQ, airDb);
}

void ToneModule::process (const AudioView& io, const ProcessContext&) noexcept
{
    auto flat = [this]
    {
        return ! sunlight.isSmoothing() && ! air.isSmoothing()
               && exactlyEqual (sunlight.getCurrent(), 0.0f) && exactlyEqual (air.getCurrent(), 0.0f);
    };

    // Neutral (bit-exact bypass) is entered only at an absolute interval boundary and left as soon
    // as a gain moves; the interval phase keeps running while bypassed. Every decision depends on
    // absolute sample positions only, so the output does not depend on the host's block partition.
    const int chans = std::min (io.numChannels, 2);
    int len = 0;
    for (int start = 0; start < io.numSamples; start += len)
    {
        len = std::min (coeffInterval - phase, io.numSamples - start);
        if (phase == 0)
        {
            if (flat())
            {
                if (! neutral)
                {
                    for (auto& c : ch)
                        c = Channel {};
                    updateCoeffs (0.0, 0.0);   // flat, in case a gain starts moving mid-interval
                    neutral = true;
                }
            }
            else
            {
                neutral = false;
                updateCoeffs (sunlight.getCurrent(), air.getCurrent());
            }
        }
        else if (neutral && ! flat())
        {
            neutral = false;   // a gain started moving mid-interval: run (coefficients were flat)
        }
        phase = (phase + len) % coeffInterval;
        sunlight.skip (len);
        air.skip (len);
        if (neutral)
            continue;

        for (int c = 0; c < chans; ++c)
        {
            auto& st = ch[static_cast<size_t> (c)];
            float* x = io.channel (c) + start;
            for (int i = 0; i < len; ++i)
            {
                double y = st.low.process (x[i], lowC);
                y = st.high.process (y, highC);
                y = st.air.process (y, airC);
                x[i] = static_cast<float> (y);
            }
        }
    }
}

} // namespace sunwave
