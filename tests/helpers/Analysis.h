#pragma once

// Spectral analysis helpers for DSP tests: windowed single-bin DFT, FFT magnitude
// spectrum, harmonic levels, aliasing ratio, RMS/DC and a click detector.

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace sunwave::test
{

inline constexpr double twoPi = 6.283185307179586;

/** 4-term Blackman-Harris window value (sidelobes ~ -92 dB). */
inline double blackmanHarris (int i, int n)
{
    const double a = twoPi * i / (n - 1);
    return 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a);
}

/** Amplitude of the component at `freq` (Blackman-Harris window, amplitude-corrected). */
inline double toneAmplitude (const float* x, int n, double freq, double sampleRate)
{
    std::complex<double> acc = 0.0;
    double wsum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (i, n);
        acc += w * static_cast<double> (x[i]) * std::polar (1.0, -twoPi * freq * i / sampleRate);
        wsum += w;
    }
    return 2.0 * std::abs (acc) / wsum;
}

inline double toDb (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-20)); }

inline double rms (const float* x, int n)
{
    double s = 0.0;
    for (int i = 0; i < n; ++i)
        s += static_cast<double> (x[i]) * x[i];
    return std::sqrt (s / std::max (1, n));
}

inline double mean (const float* x, int n)
{
    double s = 0.0;
    for (int i = 0; i < n; ++i)
        s += x[i];
    return s / std::max (1, n);
}

/** Power spectrum (Blackman-Harris) of n = 2^order samples. */
inline std::vector<double> powerSpectrum (const float* x, int order)
{
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf (static_cast<size_t> (2 * n), 0.0f);
    for (int i = 0; i < n; ++i)
        buf[static_cast<size_t> (i)] = static_cast<float> (x[i] * blackmanHarris (i, n));
    fft.performFrequencyOnlyForwardTransform (buf.data());
    std::vector<double> p (static_cast<size_t> (n / 2));
    for (int k = 0; k < n / 2; ++k)
        p[static_cast<size_t> (k)] = static_cast<double> (buf[static_cast<size_t> (k)]) * buf[static_cast<size_t> (k)];
    return p;
}

/**
 * Energy that is neither DC, the fundamental nor one of its (non-aliased) harmonics,
 * relative to the total, in dB. With a bin-centred fundamental every legitimate
 * component lands on a multiple of its bin; anything else is aliasing (or noise).
 */
inline double aliasingRatioDb (const float* x, int order, double f0, double sampleRate)
{
    const auto p = powerSpectrum (x, order);
    const int n = 1 << order;
    const double binHz = sampleRate / n;
    double total = 0.0, alias = 0.0;
    for (size_t k = 3; k < p.size(); ++k)   // skip DC
    {
        total += p[k];
        const double f = static_cast<double> (k) * binHz;
        const double h = f / f0;
        const double nearest = std::round (h);
        const bool harmonic = nearest >= 1.0 && std::abs (f - nearest * f0) <= 4.0 * binHz;
        if (! harmonic)
            alias += p[k];
    }
    return 10.0 * std::log10 (std::max (alias, 1.0e-30) / std::max (total, 1.0e-30));
}

/** Largest absolute second difference in [from, to): a click shows up as a spike. */
inline double maxSecondDifference (const float* x, int from, int to)
{
    double m = 0.0;
    for (int i = std::max (2, from); i < to; ++i)
        m = std::max (m, std::abs (static_cast<double> (x[i]) - 2.0 * x[i - 1] + x[i - 2]));
    return m;
}

/** Bin-centred sine: frequency is rounded so that it falls exactly on a 1 Hz bin of 1 s. */
inline juce::AudioBuffer<float> sine (int channels, int n, double freq, double amplitude, double sampleRate)
{
    juce::AudioBuffer<float> b (channels, n);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            b.setSample (c, i, static_cast<float> (amplitude * std::sin (twoPi * freq * i / sampleRate)));
    return b;
}

/** Band-limited sawtooth (additive, harmonics below Nyquist). */
inline juce::AudioBuffer<float> saw (int channels, int n, double freq, double amplitude, double sampleRate)
{
    juce::AudioBuffer<float> b (channels, n);
    b.clear();
    for (int k = 1; k * freq < 0.45 * sampleRate; ++k)
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c)
                b.addSample (c, i, static_cast<float> (amplitude * (2.0 / 3.14159265358979) * std::sin (twoPi * k * freq * i / sampleRate) / k));
    return b;
}

} // namespace sunwave::test
