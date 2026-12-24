#include "modules/island/KeyListener.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace sunwave::island
{

void KeyListener::prepare (double sampleRate)
{
    const std::lock_guard lock (messageSide);
    state.store (State::idle);
    while (writing.load()) {}
    factor = std::max (1, static_cast<int> (std::lround (sampleRate / 12000.0)));
    rate = sampleRate / factor;
    data.assign (static_cast<size_t> (maxSeconds * rate), 0.0f);
    lowPass = dsp::SvfCoeffs::lowPass (3000.0, sampleRate, 0.7071);
    length.store (0);
}

void KeyListener::start() noexcept
{
    length.store (0);
    state.store (State::recording);
}

float KeyListener::progress() const noexcept
{
    return data.empty() ? 0.0f : static_cast<float> (length.load()) / static_cast<float> (data.size());
}

void KeyListener::push (const AudioView& io) noexcept
{
    writing.store (true);
    if (state.load() == State::recording && io.numChannels > 0)
    {
        int n = length.load (std::memory_order_relaxed);
        for (int i = 0; i < io.numSamples && n < static_cast<int> (data.size()); ++i)
        {
            float x = io.channel (0)[i];
            if (io.numChannels > 1)
                x = 0.5f * (x + io.channel (1)[i]);
            const double y = stage2.process (stage1.process (x, lowPass), lowPass);
            if (++count < factor)
                continue;
            count = 0;
            if (n > 0 || std::abs (y) > 1.0e-4)   // starts with the first sound, not with silence
                data[static_cast<size_t> (n++)] = static_cast<float> (y);
        }
        length.store (n);
        if (n == static_cast<int> (data.size()))
        {
            auto expected = State::recording;   // finish() or cancel() may have stopped it meanwhile
            state.compare_exchange_strong (expected, State::full);
        }
    }
    writing.store (false);
}

DetectedKey KeyListener::finish()
{
    const std::lock_guard lock (messageSide);
    state.store (State::idle);
    while (writing.load()) {}   // at most the block being copied right now
    const int n = length.load();
    if (n < static_cast<int> (minSeconds * rate))
        return {};

    constexpr int order = 13, size = 1 << order;   // 0.7 s: semitones apart down to 100 Hz
    juce::dsp::FFT fft (order);
    std::array<double, 12> chroma {};
    std::vector<float> buffer (2 * size);
    for (int start = 0; start < n; start += size / 2)
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        for (int i = 0; i < size && start + i < n; ++i)
            buffer[static_cast<size_t> (i)] = data[static_cast<size_t> (start + i)] * static_cast<float> (0.5 - 0.5 * std::cos (6.283185307179586 * i / size));
        fft.performFrequencyOnlyForwardTransform (buffer.data());
        for (int k = 2; k < size / 2 - 1; ++k)
        {
            const double hz = k * rate / size;
            const double m = buffer[static_cast<size_t> (k)];
            if (hz < 60.0 || hz > 2000.0 || m < buffer[static_cast<size_t> (k - 1)] || m < buffer[static_cast<size_t> (k + 1)])
                continue;   // spectral peaks only
            const double note = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int nearest = static_cast<int> (std::lround (note));
            const double closeness = 1.0 - 2.0 * std::abs (note - nearest);
            chroma[static_cast<size_t> (nearest % 12)] += std::sqrt (m) * closeness / (1.0 + hz / 500.0);
        }
    }

    // Correlation with the classic major and minor probe-tone profiles, over the 24 keys.
    constexpr std::array<double, 12> majorProfile { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    constexpr std::array<double, 12> minorProfile { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto correlation = [&chroma] (const std::array<double, 12>& profile, int root)
    {
        double mx = 0.0, my = 0.0, xy = 0.0, xx = 0.0, yy = 0.0;
        for (size_t i = 0; i < 12; ++i)
        {
            mx += chroma[i] / 12.0;
            my += profile[i] / 12.0;
        }
        for (int i = 0; i < 12; ++i)
        {
            const double x = chroma[static_cast<size_t> ((i + root) % 12)] - mx, y = profile[static_cast<size_t> (i)] - my;
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        return xx > 0.0 ? xy / std::sqrt (xx * yy) : 0.0;
    };
    DetectedKey best;
    double score = 0.35;   // below this nothing is clear
    for (int root = 0; root < 12; ++root)
        for (bool minor : { false, true })
            if (const double c = correlation (minor ? minorProfile : majorProfile, root); c > score)
            {
                score = c;
                best = { root, minor };
            }
    return best;
}

} // namespace sunwave::island
