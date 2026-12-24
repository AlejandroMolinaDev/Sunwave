#include "modules/width/WidthModule.h"

namespace sunwave
{

void WidthModule::prepare (const ProcessSpec& spec)
{
    hp = dsp::SvfCoeffs::highPass (crossoverHz, spec.sampleRate, 0.70710678118654752);
    width.prepare (spec.sampleRate, rampSeconds);
    monoBass.prepare (spec.sampleRate, monoBassFadeSeconds);
    reset();
}

void WidthModule::reset() noexcept
{
    hp1.reset();
    hp2.reset();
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

    const bool identity = ! width.isSmoothing() && ! monoBass.isSmoothing()
                          && exactlyEqual (width.getCurrent(), 1.0f) && exactlyEqual (monoBass.getCurrent(), 0.0f);
    if (identity)
    {
        if (! neutral)
            reset();
        return;
    }
    neutral = false;

    float* l = io.channel (0);
    float* r = io.channel (1);
    for (int i = 0; i < io.numSamples; ++i)
    {
        const double w = width.next();
        const double mb = monoBass.next();
        const double mid = 0.5 * (static_cast<double> (l[i]) + r[i]);
        const double side = 0.5 * (static_cast<double> (l[i]) - r[i]);
        const double sideHp = hp2.process (hp1.process (side, hp), hp);
        const double s = w * (side + mb * (sideHp - side));
        l[i] = static_cast<float> (mid + s);
        r[i] = static_cast<float> (mid - s);
    }
}

} // namespace sunwave
