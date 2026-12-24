#include "modules/width/WidthModule.h"

namespace sunwave
{

void WidthModule::prepare (const ProcessSpec& spec)
{
    hp = dsp::SvfCoeffs::highPass (crossoverHz, spec.sampleRate, 0.70710678118654752);
    lp = dsp::SvfCoeffs::lowPass (crossoverHz, spec.sampleRate, 0.70710678118654752);
    width.prepare (spec.sampleRate, rampSeconds);
    monoBass.prepare (spec.sampleRate, monoBassFadeSeconds);
    reset();
}

void WidthModule::reset() noexcept
{
    for (auto* f : { &sideHp1, &sideHp2, &midHp1, &midHp2, &midLp1, &midLp2 })
        f->reset();
    neutral = true;
}

void WidthModule::setSettings (float widthPercent, bool mb) noexcept
{
    width.setTarget (widthPercent * 0.01f);
    monoBass.setTarget (mb ? 1.0f : 0.0f);
}

void WidthModule::snapSettings (float widthPercent, bool mb) noexcept
{
    width.snapTo (widthPercent * 0.01f);
    monoBass.snapTo (mb ? 1.0f : 0.0f);
}

void WidthModule::process (const AudioView& io, const ProcessContext&) noexcept
{
    if (io.numChannels < 2)
        return;

    const bool settledIdentity = ! width.isSmoothing() && ! monoBass.isSmoothing()
                                 && exactlyEqual (width.getCurrent(), 1.0f) && exactlyEqual (monoBass.getCurrent(), 0.0f);
    if (settledIdentity && neutral)
        return;   // nothing to do (equivalent to the per-sample identity below)

    float* l = io.channel (0);
    float* r = io.channel (1);
    for (int i = 0; i < io.numSamples; ++i)
    {
        const float w = width.next();
        const float mb = monoBass.next();
        if (exactlyEqual (w, 1.0f) && exactlyEqual (mb, 0.0f))
        {
            // Identity, decided per sample (partition-independent); filters restart from silence.
            if (! neutral)
                reset();
            continue;
        }
        neutral = false;

        const double mid = 0.5 * (static_cast<double> (l[i]) + r[i]);
        const double side = 0.5 * (static_cast<double> (l[i]) - r[i]);
        const double sideHp = sideHp2.process (sideHp1.process (side, hp), hp);
        const double midAp = midHp2.process (midHp1.process (mid, hp), hp) + midLp2.process (midLp1.process (mid, lp), lp);
        const double m = mid + mb * (midAp - mid);
        const double s = w * (side + mb * (sideHp - side));
        l[i] = static_cast<float> (m + s);
        r[i] = static_cast<float> (m - s);
    }
}

} // namespace sunwave
