#pragma once

#include <cmath>

namespace sunwave::dsp
{

/**
 * Smoother for delay times: a delay that moves is heard as pitch, so it needs a gentle start and
 * end and double precision (a 200 ms float ramp at 192 kHz ends with a jump of half a sample).
 */
class DelayGlide
{
public:
    void prepare (double sampleRate, double seconds) noexcept { coeff = 1.0 - std::exp (-1.0 / (seconds * sampleRate)); snapTo (target); }
    void snapTo (double v) noexcept { target = first = value = v; }
    void setTarget (double v) noexcept { target = v; }
    [[nodiscard]] double getTarget() const noexcept { return target; }
    double next() noexcept
    {
        first += coeff * (target - first);
        value += coeff * (first - value);
        return value;
    }

private:
    double target = 0.0, first = 0.0, value = 0.0, coeff = 1.0;
};

} // namespace sunwave::dsp
