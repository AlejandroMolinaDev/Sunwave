#include "modules/wave/WaveEngine.h"

#include "modules/wave/AutoGainTable.h"

#include <cassert>
#include <cmath>

namespace sunwave::wave
{

namespace
{
    constexpr double roundLpBaseHz = 5000.0;      // Round's post low-pass at 0 dB drive...
    constexpr double roundLpOctavesPer12dB = 1.0; // ...one octave lower per 12 dB of drive
    constexpr double toneOpenHz = 19999.0;        // at the top of the range the Tone filter is bypassed
    constexpr double glassHoldSeconds = 0.020;
    constexpr double glassReleaseSeconds = 0.100;
    constexpr double glassHoldRefresh = 0.995;
    constexpr double trimWindowSeconds = 0.400;    // RMS windows of the adaptive auto-gain trim
    constexpr double trimRampSeconds = 0.050;
    constexpr double trimMin = 0.5, trimMax = 2.0; // +-6 dB around the static table

    int adaaIndex (Curve c) noexcept { return c == Curve::warm ? 0 : (c == Curve::round ? 1 : 2); }

    double roundLpHzFor (double driveDb) noexcept
    {
        return roundLpBaseHz * std::pow (2.0, -roundLpOctavesPer12dB * driveDb / 12.0);
    }
} // namespace

void WaveEngine::prepare (double baseSampleRate, int maxBlock, int numChannels, int fl2)
{
    baseRate = baseSampleRate;
    factorLog2 = fl2;
    maxBlockSize = maxBlock;
    numCh = std::max (1, numChannels);
    osRate = baseRate * static_cast<double> (1 << factorLog2);

    os = std::make_unique<juce::dsp::Oversampling<float>> (static_cast<size_t> (numCh), static_cast<size_t> (factorLog2),
                                                            juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                                            true /* max quality */, false /* our own integer padding */);
    os->initProcessing (static_cast<size_t> (maxBlock));
    filterLatencySamples = static_cast<double> (os->getLatencyInSamples());

    channels.assign (static_cast<size_t> (numCh), Channel {});
    for (auto& ch : channels)
        ch.dc.prepare (osRate, 5.0);

    glassLpCoeffs = dsp::SvfCoeffs::lowPass (osRate / 12.0, osRate, 0.7071);
    glassHoldSamples = static_cast<int> (glassHoldSeconds * osRate);
    glassReleaseCoeff = std::exp (-1.0 / (glassReleaseSeconds * osRate));

    for (auto* s : { &driveSmoother, &mixSmoother, &morphSmoother, &symmetrySmoother, &agCurrentSmoother,
                     &agPreviousSmoother, &agRoundSmoother, &glassAmountSmoother, &toneSmoother, &toneBlendSmoother })
        s->prepare (osRate, rampSeconds);
    curveFade.prepare (osRate, curveFadeSeconds);
    trimSmoother.prepare (osRate, trimRampSeconds);
    envCoeff = std::exp (-1.0 / (trimWindowSeconds * osRate));

    setTargetLatency (static_cast<int> (std::ceil (filterLatencySamples - 1.0e-9)));
    snapToSettings (target);
    reset();
}

void WaveEngine::setTargetLatency (int targetLatency)
{
    const double padOs = (static_cast<double> (targetLatency) - filterLatencySamples) * static_cast<double> (1 << factorLog2);
    const int pad = static_cast<int> (std::lround (padOs));
    assert (pad >= 0 && std::abs (padOs - pad) < 1.0e-6);   // must land on a whole oversampled sample
    padding.prepare (numCh, std::max (0, pad));
    padding.setDelay (std::max (0, pad));
}

void WaveEngine::reset() noexcept
{
    if (os != nullptr)
        os->reset();
    padding.reset();
    for (auto& ch : channels)
    {
        const auto dc = ch.dc;   // keep the prepared coefficient
        ch = Channel {};
        ch.dc = dc;
        ch.dc.reset();
    }
    curveActive.fill (false);
    roundActive = false;
    chunkPhase = 0;
    envIn = envWet = 0.0;
    trimSmoother.snapTo (1.0f);
    neededCurves.fill (false);
    neededCurves[static_cast<size_t> (currentCurve)] = true;
    updateChunkCoefficients();
}

void WaveEngine::updateTargets (bool snap) noexcept
{
    const double drive = std::pow (10.0, target.driveDb / 20.0);
    auto ag = [this] (Curve c) { return target.autoGain ? autogain::lookup (c, target.driveDb, target.symmetry) : 1.0; };

    auto set = [snap] (LinearSmoother& s, double v)
    {
        if (snap)
            s.snapTo (static_cast<float> (v));
        else
            s.setTarget (static_cast<float> (v));
    };

    set (driveSmoother, drive);
    set (mixSmoother, std::clamp (target.mix, 0.0, 1.0));
    set (morphSmoother, std::clamp (target.morph, 0.0, 1.0));
    set (symmetrySmoother, std::clamp (target.symmetry, -1.0, 1.0));
    set (agCurrentSmoother, ag (currentCurve));
    set (agPreviousSmoother, ag (previousCurve));
    set (agRoundSmoother, ag (Curve::round));
    set (glassAmountSmoother, glassAmount (target.driveDb));
    set (toneSmoother, std::clamp (target.toneHz, 1000.0, 20000.0));
    set (toneBlendSmoother, target.toneHz < toneOpenHz ? 1.0 : 0.0);
}

void WaveEngine::setSettings (const WaveSettings& s) noexcept
{
    if (s.curve != currentCurve)
    {
        previousCurve = currentCurve;
        currentCurve = s.curve;
        curveFade.snapTo (0.0f);
        curveFade.setTarget (1.0f);
        fadingCurve = true;
        agPreviousSmoother.snapTo (agCurrentSmoother.getCurrent());   // the old curve keeps its gain
    }
    target = s;
    updateTargets (false);
}

void WaveEngine::snapToSettings (const WaveSettings& s) noexcept
{
    currentCurve = previousCurve = s.curve;
    fadingCurve = false;
    curveFade.snapTo (1.0f);
    target = s;
    updateTargets (true);
}

void WaveEngine::primeCurve (Curve c, const BiasedCurve& bc) noexcept
{
    for (auto& ch : channels)
    {
        if (c == Curve::glass)
        {
            ch.glassLp.reset();
            ch.glassEnv = 0.0;
            ch.glassHold = 0;
            ch.glassPrev = 0.0;
        }
        else
        {
            ch.adaa[static_cast<size_t> (adaaIndex (c))].reset (bc, ch.lastU);
            if (c == Curve::round)
                ch.roundLp.reset();
        }
    }
}

double WaveEngine::curveSample (Channel& ch, Curve c, const BiasedCurve& bc, double u, double x, double glassAmountNow,
                                const std::array<double, 5>& glassW, bool varying) noexcept
{
    if (c == Curve::glass)
    {
        // Harmonics are generated from a band-limited copy (below osRate / 12) so that even
        // T6 stays under the oversampled Nyquist: no aliasing by construction. The copy is
        // normalised by a peak-hold envelope so the timbre does not depend on the level.
        const double xb = ch.glassLp.process (x, glassLpCoeffs);
        const double a = std::abs (xb);
        if (a >= glassHoldRefresh * ch.glassEnv)
        {
            // A peak within 0.5 % of the held one refreshes the hold: a steady tone (whose
            // sampled peaks differ by rounding) keeps a constant envelope, so its harmonics
            // stay exact instead of being modulated by a release/re-catch sawtooth.
            ch.glassEnv = std::max (ch.glassEnv, a);
            ch.glassHold = glassHoldSamples;
        }
        else if (ch.glassHold > 0)
        {
            --ch.glassHold;
        }
        else
        {
            ch.glassEnv *= glassReleaseCoeff;
        }
        const double env = std::max (ch.glassEnv, 1.0e-9);
        const double n = std::clamp (xb / env, -1.0, 1.0);
        const double out = x + glassAmountNow * env * chebyshevSum (n, glassW);
        const double avg = 0.5 * (out + ch.glassPrev);   // same half-sample delay as the ADAA curves
        ch.glassPrev = out;
        return avg;
    }

    auto& a = ch.adaa[static_cast<size_t> (adaaIndex (c))];
    const double y = varying ? a.processVarying (bc, u) : a.process (bc, u);
    return c == Curve::round ? ch.roundLp.process (y, roundLpCoeffs) : y;
}

void WaveEngine::updateChunkCoefficients() noexcept
{
    // Symmetry, Glass weights, Round low-pass and Tone low-pass follow their smoothed values
    // once per chunk of `chunk` oversampled samples (at absolute positions).
    const double sym = symmetrySmoother.getCurrent();
    for (int c = 0; c < numCurves; ++c)
    {
        if (! neededCurves[static_cast<size_t> (c)])
            continue;
        auto& bc = chunkCurves[static_cast<size_t> (c)];
        const double oldBias = bc.b;
        bc.set (static_cast<Curve> (c), sym);
        // The ADAA cache G(u[n-1]) was computed with the old bias: recompute it, otherwise the
        // first difference after a bias change mixes two curves and produces a spike (click).
        if (static_cast<Curve> (c) != Curve::glass && ! exactlyEqual (oldBias, bc.b))
            for (auto& ch : channels)
            {
                auto& a = ch.adaa[static_cast<size_t> (adaaIndex (static_cast<Curve> (c)))];
                a.G1 = bc.G (a.u1);
            }
    }
    chunkGlassWeights = glassWeightsFor (sym);

    const double driveDb = 20.0 * std::log10 (std::max (1.0e-6, static_cast<double> (driveSmoother.getCurrent())));
    const double rHz = roundLpHzFor (driveDb);
    if (std::abs (rHz - roundLpHz) > 0.5)
    {
        roundLpHz = rHz;
        roundLpCoeffs = dsp::SvfCoeffs::lowPass (rHz, osRate, 0.7071);
    }

    toneLpCoeffs = dsp::SvfCoeffs::lowPass (toneSmoother.getCurrent(), osRate, 0.7071);

    // Adaptive trim: bring the wet RMS to the input RMS (feed-forward, measured before the trim).
    if (! target.autoGain)
        trimSmoother.setTarget (1.0f);
    else if (envIn > 1.0e-10 && envWet > 1.0e-10)   // hold the last trim in silence
        trimSmoother.setTarget (static_cast<float> (std::clamp (std::sqrt (envIn / envWet), trimMin, trimMax)));
}

void WaveEngine::process (const AudioView& io) noexcept
{
    const int n = std::min (io.numSamples, maxBlockSize);
    if (n <= 0 || os == nullptr)
        return;

    juce::dsp::AudioBlock<float> block (io.channels, static_cast<size_t> (std::min (io.numChannels, numCh)), static_cast<size_t> (n));
    auto osBlock = os->processSamplesUp (block);
    const int nOs = static_cast<int> (osBlock.getNumSamples());
    const int chans = static_cast<int> (osBlock.getNumChannels());

    // Which curves run in this block (a curve that starts running is primed first).
    const bool morphing = morphSmoother.isSmoothing() || morphSmoother.getCurrent() > 0.0f || target.morph > 0.0;
    std::array<bool, numCurves> needed {};
    needed[static_cast<size_t> (currentCurve)] = true;
    if (fadingCurve)
        needed[static_cast<size_t> (previousCurve)] = true;
    if (morphing)
        needed[static_cast<size_t> (Curve::round)] = true;

    neededCurves = needed;
    for (int c = 0; c < numCurves; ++c)
    {
        if (needed[static_cast<size_t> (c)] && ! curveActive[static_cast<size_t> (c)])
        {
            chunkCurves[static_cast<size_t> (c)].set (static_cast<Curve> (c), symmetrySmoother.getCurrent());
            primeCurve (static_cast<Curve> (c), chunkCurves[static_cast<size_t> (c)]);
        }
        curveActive[static_cast<size_t> (c)] = needed[static_cast<size_t> (c)];
    }

    float drive[chunk], mixv[chunk], morph[chunk], agCur[chunk], agPrev[chunk], agRound[chunk];
    float gAmount[chunk], fade[chunk], toneBlend[chunk], trim[chunk];
    double sqIn[chunk], sqWet[chunk];

    // Chunks are aligned to absolute (oversampled) sample positions, not to the block start,
    // so per-chunk coefficient updates happen at the same samples whatever the host's block
    // partition: the output stays bit-identical for any block sizes.
    int len = 0;
    for (int start = 0; start < nOs; start += len)
    {
        len = std::min (chunk - chunkPhase, nOs - start);
        if (chunkPhase == 0)
            updateChunkCoefficients();
        chunkPhase = (chunkPhase + len) % chunk;

        for (int i = 0; i < len; ++i)
        {
            drive[i] = driveSmoother.next();
            mixv[i] = mixSmoother.next();
            morph[i] = morphSmoother.next();
            agCur[i] = agCurrentSmoother.next();
            agPrev[i] = agPreviousSmoother.next();
            agRound[i] = agRoundSmoother.next();
            gAmount[i] = glassAmountSmoother.next();
            fade[i] = curveFade.next();
            toneBlend[i] = toneBlendSmoother.next();
            trim[i] = trimSmoother.next();
            sqIn[i] = sqWet[i] = 0.0;
        }

        // Symmetry: constant over the chunk when settled; while it ramps the bias follows it
        // per sample (time-varying ADAA), so the curve shape glides instead of stepping.
        const bool symVarying = symmetrySmoother.isSmoothing();
        float sym[chunk];
        for (int i = 0; i < len; ++i)
            sym[i] = symmetrySmoother.next();
        BiasedCurve varCurves[numCurves][chunk];
        if (symVarying)
            for (int c = 0; c < numCurves; ++c)
                if (needed[static_cast<size_t> (c)])
                    for (int i = 0; i < len; ++i)
                        varCurves[c][i].set (static_cast<Curve> (c), sym[i]);
        toneSmoother.skip (len);

        for (int c = 0; c < chans; ++c)
        {
            auto& ch = channels[static_cast<size_t> (c)];
            float* x = osBlock.getChannelPointer (static_cast<size_t> (c)) + start;
            for (int i = 0; i < len; ++i)
            {
                const double xi = x[i];
                const double u = drive[i] * xi;
                const auto glassW = symVarying ? glassWeightsFor (sym[i]) : chunkGlassWeights;
                auto curveFor = [&] (Curve cv) -> const BiasedCurve&
                {
                    return symVarying ? varCurves[static_cast<int> (cv)][i] : chunkCurves[static_cast<size_t> (cv)];
                };

                double roundVal = 0.0;
                if (needed[static_cast<size_t> (Curve::round)])
                    roundVal = curveSample (ch, Curve::round, curveFor (Curve::round), u, xi, gAmount[i], glassW, symVarying);

                auto curveOut = [&] (Curve cv) -> double
                {
                    return cv == Curve::round ? roundVal
                                              : curveSample (ch, cv, curveFor (cv), u, xi, gAmount[i], glassW, symVarying);
                };

                double wet = agCur[i] * curveOut (currentCurve);
                if (fadingCurve && fade[i] < 1.0f)
                {
                    const double old = agPrev[i] * curveOut (previousCurve);
                    wet = old + fade[i] * (wet - old);
                }
                if (morphing && currentCurve != Curve::round)
                    wet += morph[i] * (agRound[i] * roundVal - wet);

                // DC is removed before the trim measures the wet signal: the even Chebyshev terms
                // (and asymmetric curves) create DC that the blocker would remove afterwards anyway.
                wet = ch.dc.process (wet);
                sqIn[i] += xi * xi;     // linked envelopes (summed over channels)
                sqWet[i] += wet * wet;
                wet *= trim[i];

                // The Tone filter runs exactly while its blend is above 0, and starts from a clean
                // state at the first such sample (decided per sample: no partial-chunk lag).
                if (toneBlend[i] > 0.0f)
                {
                    const double lp = ch.toneLp.process (wet, toneLpCoeffs);
                    wet += toneBlend[i] * (lp - wet);
                }
                else
                {
                    ch.toneLp.reset();
                }

                x[i] = static_cast<float> (xi + mixv[i] * (wet - xi));
                ch.lastU = u;
            }
        }

        if (target.autoGain)
            for (int i = 0; i < len; ++i)
            {
                envIn = envCoeff * envIn + (1.0 - envCoeff) * sqIn[i];
                envWet = envCoeff * envWet + (1.0 - envCoeff) * sqWet[i];
            }

    }

    if (fadingCurve && ! curveFade.isSmoothing())
        fadingCurve = false;

    for (int c = 0; c < chans; ++c)
        padding.process (c, osBlock.getChannelPointer (static_cast<size_t> (c)), osBlock.getChannelPointer (static_cast<size_t> (c)), nOs);

    os->processSamplesDown (block);
}

} // namespace sunwave::wave
