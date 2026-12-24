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
    constexpr double glassHoldSeconds = 0.050;     // longer than one period down to 20 Hz
    constexpr double measureCapSq = 16.0 * 16.0;   // +24 dBFS: the loudest legitimate level
    constexpr double spikeMinSq = 4.0 * 4.0;       // a spike is above +12 dBFS...
    constexpr double spikeRatio = 100.0;           // ...and 20 dB above the recent input power
    constexpr double spikeEnvSeconds = 0.050;
    constexpr double measureHighPassHz = 20.0;
    constexpr double glassEnvMax = 16.0;           // +24 dBFS
    constexpr double glassReleaseSeconds = 0.100;
    constexpr double glassHoldRefresh = 0.995;
    constexpr double trimWindowSeconds = 0.400;    // RMS windows of the adaptive auto-gain trim
    constexpr double trimRampSeconds = 0.050;
    constexpr double trimMin = 0.5, trimMax = 2.0; // +-6 dB around the static table

    /**
     * ADAA1 is a two-tap average for linear content (|H| = cos(w/2): -4 dB at 20 kHz at 2x). A
     * symmetric 4-tap FIR [a, b, b, a] (b = 0.5 - a) compensates it: with ADAA's half sample the
     * total delay is exactly 2 oversampled samples (linear phase), so WAVE's dry path can be a
     * plain 2-sample delay. `a` is chosen for the flattest response up to min(20 kHz, 0.45 fs).
     */
    double droopCompensationCoefficient (double baseRate, double osRate) noexcept
    {
        const double fMax = std::min (20000.0, 0.45 * baseRate);
        double bestA = 0.0, bestDev = 1.0e9;
        for (int k = 0; k <= 800; ++k)
        {
            const double a = -0.4 + 0.0005 * k, b = 0.5 - a;
            double dev = 0.0;
            for (int i = 1; i <= 100; ++i)
            {
                const double w = 2.0 * pi * fMax * i / 100.0 / osRate;
                const double mag = std::cos (0.5 * w) * (2.0 * b * std::cos (0.5 * w) + 2.0 * a * std::cos (1.5 * w));
                dev = std::max (dev, std::abs (std::log (std::max (mag, 1.0e-9))));
            }
            if (dev < bestDev)
            {
                bestDev = dev;
                bestA = a;
            }
        }
        return bestA;
    }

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
    {
        ch.dc.prepare (osRate, 5.0);
        ch.measureIn.prepare (osRate, measureHighPassHz);
        ch.measureWet.prepare (osRate, measureHighPassHz);
    }

    glassLpCoeffs = dsp::SvfCoeffs::lowPass (osRate / 12.0, osRate, 0.7071);
    glassHoldSamples = static_cast<int> (glassHoldSeconds * osRate);
    compA = droopCompensationCoefficient (baseRate, osRate);
    compB = 0.5 - compA;
    glassReleaseCoeff = std::exp (-1.0 / (glassReleaseSeconds * osRate));

    for (auto* s : { &driveSmoother, &mixSmoother, &morphSmoother, &symmetrySmoother, &agCurrentSmoother,
                     &agPreviousSmoother, &agRoundSmoother, &glassAmountSmoother, &toneSmoother, &toneBlendSmoother })
        s->prepare (osRate, rampSeconds);
    curveFade.prepare (osRate, curveFadeSeconds);
    trimSmoother.prepare (osRate, trimRampSeconds);
    envCoeff = std::exp (-1.0 / (trimWindowSeconds * osRate));
    measureFreezeSamples = static_cast<int> (0.010 * osRate);
    spikeEnvCoeff = std::exp (-1.0 / (spikeEnvSeconds * osRate));

    setTargetLatency (static_cast<int> (std::ceil (naturalLatency() - 1.0e-9)));
    snapToSettings (target);
    reset();
}

void WaveEngine::setTargetLatency (int targetLatency)
{
    // Total = up/down filters + the engine's internal delay (2 oversampled samples: ADAA's half
    // sample + the droop compensation's 1.5, or the dry path's plain 2) + padding.
    const double padOs = (static_cast<double> (targetLatency) - filterLatencySamples) * static_cast<double> (1 << factorLog2)
                         - static_cast<double> (internalDelayOs);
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
        // Keep the prepared coefficients, clear every state.
        const auto dc = ch.dc, measureIn = ch.measureIn, measureWet = ch.measureWet;
        ch = Channel {};
        ch.dc = dc;
        ch.measureIn = measureIn;
        ch.measureWet = measureWet;
        ch.dc.reset();
        ch.measureIn.reset();
        ch.measureWet.reset();
    }
    curveActive.fill (false);
    roundActive = false;
    chunkPhase = 0;
    envIn = envWet = 0.0;
    measureFreeze = 0;
    spikeEnv = 0.0;
    lastSymVarying = false;
    trimSmoother.snapTo (1.0f);
    neededCurves.fill (false);
    neededCurves[static_cast<size_t> (currentCurve)] = true;
    symAtChunk = symmetrySmoother.getCurrent();
    updateChunkCoefficients();
}

void WaveEngine::refreshNeeded() noexcept
{
    morphing = morphSmoother.isSmoothing() || morphSmoother.getCurrent() > 0.0f || target.morph > 0.0;
    std::array<bool, numCurves> needed {};
    needed[static_cast<size_t> (currentCurve)] = true;
    if (fadingCurve)
        needed[static_cast<size_t> (previousCurve)] = true;
    if (morphing)
        needed[static_cast<size_t> (Curve::round)] = true;

    for (int c = 0; c < numCurves; ++c)
    {
        if (needed[static_cast<size_t> (c)] && ! curveActive[static_cast<size_t> (c)])
        {
            chunkCurves[static_cast<size_t> (c)].set (static_cast<Curve> (c), symmetrySmoother.getCurrent());
            primeCurve (static_cast<Curve> (c), chunkCurves[static_cast<size_t> (c)]);
        }
        curveActive[static_cast<size_t> (c)] = needed[static_cast<size_t> (c)];
    }
    neededCurves = needed;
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

    if (snap)
        driveModActive = false;
    if (! driveModActive)
    {
        effectiveDriveDb = target.driveDb;
        set (driveSmoother, drive);
        set (agCurrentSmoother, ag (currentCurve));
        set (agPreviousSmoother, ag (previousCurve));
        set (agRoundSmoother, ag (Curve::round));
        set (glassAmountSmoother, glassAmount (target.driveDb));
    }
    set (mixSmoother, std::clamp (target.mix, 0.0, 1.0));
    set (morphSmoother, std::clamp (target.morph, 0.0, 1.0));
    set (symmetrySmoother, std::clamp (target.symmetry, -1.0, 1.0));
    set (toneSmoother, std::clamp (target.toneHz, 1000.0, 20000.0));
    set (toneBlendSmoother, target.toneHz < toneOpenHz ? 1.0 : 0.0);
}

void WaveEngine::setSettings (const WaveSettings& s) noexcept
{
    // A curve change is queued and started at the next absolute chunk boundary (one at a time:
    // a change during a fade waits for it to finish instead of cutting the oldest curve).
    requestedCurve = s.curve;
    target = s;
    updateTargets (false);
}

void WaveEngine::startCurveFade() noexcept
{
    previousCurve = currentCurve;
    currentCurve = requestedCurve;
    curveFade.snapTo (0.0f);
    curveFade.setTarget (1.0f);
    fadingCurve = true;
    agPreviousSmoother.snapTo (agCurrentSmoother.getCurrent());        // the old curve keeps its gain...
    agPreviousSmoother.setTarget (static_cast<float> (autoGainFor (previousCurve)));
    agCurrentSmoother.snapTo (static_cast<float> (autoGainFor (currentCurve)));  // ...the new one starts with its own
}

void WaveEngine::copyAdaptiveStateFrom (const WaveEngine& other) noexcept
{
    envIn = other.envIn;
    envWet = other.envWet;
    trimSmoother.snapTo (other.trimSmoother.getCurrent());
    trimSmoother.setTarget (other.trimSmoother.getTarget());
}

void WaveEngine::snapToSettings (const WaveSettings& s) noexcept
{
    requestedCurve = s.curve;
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
            ch.glassEnv = std::min (std::max (ch.glassEnv, a), glassEnvMax);   // garbage can't stall it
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
    // Curve fades start and end at absolute chunk boundaries (partition-independent).
    if (fadingCurve && ! curveFade.isSmoothing())
        fadingCurve = false;
    if (! fadingCurve && requestedCurve != currentCurve)
        startCurveFade();
    refreshNeeded();

    // Symmetry, Glass weights, Round low-pass and Tone low-pass follow their smoothed values
    // once per chunk of `chunk` oversampled samples (at absolute positions).
    symAtChunk = symmetrySmoother.getCurrent();
    const double sym = symAtChunk;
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

/** Static auto-gain of a curve now. Under drive modulation its on/off switch and Symmetry glide
 *  (the gains then follow the drive every chunk, too fast to hide a step). */
double WaveEngine::autoGainFor (Curve c) const noexcept
{
    if (! driveModActive)
        return target.autoGain ? autogain::lookup (c, target.driveDb, target.symmetry) : 1.0;
    return 1.0 + glidedAutoGain * (autogain::lookup (c, effectiveDriveDb, symmetrySmoother.getCurrent()) - 1.0);
}

void WaveEngine::applyDriveModulation (int baseIndex) noexcept
{
    const double autoGainTarget = target.autoGain ? 1.0 : 0.0;
    const double offset = driveMod != nullptr ? driveMod[baseIndex] : 0.0;
    if (driveMod == nullptr)
    {
        // Leave only once the smoothers rest on the plain Drive: until then a missing buffer acts
        // like one full of zeros, so the block where TIDE stops sending it makes no difference.
        if (driveModActive && exactlyEqual (effectiveDriveDb, target.driveDb) && exactlyEqual (glidedDriveDb, target.driveDb)
            && exactlyEqual (glidedAutoGain, autoGainTarget) && ! symmetrySmoother.isSmoothing())
        {
            driveModActive = false;
            updateTargets (false);
        }
        if (! driveModActive)
            return;
    }
    if (! driveModActive)
    {
        driveModActive = true;
        glidedAutoGain = autoGainTarget;
        glidedDriveDb = 20.0 * std::log10 (std::max (1.0e-6, static_cast<double> (driveSmoother.getCurrent())));
    }

    // One value per chunk (1/3 ms at 48 kHz), reached with a linear ramp at the end of the chunk.
    const double glide = std::min (1.0, 3.0 * chunk / (rampSeconds * osRate));
    glidedDriveDb += (target.driveDb - glidedDriveDb) * glide;
    glidedAutoGain += (autoGainTarget - glidedAutoGain) * glide;
    if (std::abs (autoGainTarget - glidedAutoGain) < 1.0e-5)
        glidedAutoGain = autoGainTarget;
    if (std::abs (target.driveDb - glidedDriveDb) < 1.0e-4)
        glidedDriveDb = target.driveDb;
    effectiveDriveDb = std::clamp (glidedDriveDb + offset, 0.0, 24.0);
    driveSmoother.rampTo (static_cast<float> (std::pow (10.0, effectiveDriveDb / 20.0)), chunk);
    agCurrentSmoother.rampTo (static_cast<float> (autoGainFor (currentCurve)), chunk);
    agPreviousSmoother.rampTo (static_cast<float> (autoGainFor (previousCurve)), chunk);
    agRoundSmoother.rampTo (static_cast<float> (autoGainFor (Curve::round)), chunk);
    glassAmountSmoother.rampTo (static_cast<float> (glassAmount (effectiveDriveDb)), chunk);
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

    // Curves that start running in this block are primed first (a Morph change arrives here).
    refreshNeeded();

    float drive[chunk], mixv[chunk], morph[chunk], agCur[chunk], agPrev[chunk], agRound[chunk];
    float gAmount[chunk], fade[chunk], toneBlend[chunk], trim[chunk], sym[chunk];
    bool symVar[chunk];
    double rawSq[chunk], maxSq[chunk];
    double sqIn[chunk], sqWet[chunk];

    // Chunks are aligned to absolute (oversampled) sample positions, not to the block start,
    // so per-chunk updates happen at the same samples whatever the host's block partition.
    int len = 0;
    for (int start = 0; start < nOs; start += len)
    {
        len = std::min (chunk - chunkPhase, nOs - start);
        if (chunkPhase == 0)
        {
            updateChunkCoefficients();
            applyDriveModulation (start >> factorLog2);
        }
        chunkPhase = (chunkPhase + len) % chunk;

        bool anySymVar = false;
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
            sym[i] = symmetrySmoother.next();
            // Symmetry: where it differs from the chunk's value (a ramp, wherever it starts or
            // ends) the bias follows it per sample with time-varying ADAA; elsewhere the chunk's
            // precomputed curve is used. Decided per sample: no partition dependence, no steps.
            symVar[i] = ! exactlyEqual (sym[i], symAtChunk);
            anySymVar = anySymVar || symVar[i];
            sqIn[i] = sqWet[i] = rawSq[i] = maxSq[i] = 0.0;
        }
        if (anySymVar)
            for (int c = 0; c < numCurves; ++c)
                if (neededCurves[static_cast<size_t> (c)])
                    for (int i = 0; i < len; ++i)
                        if (symVar[i])
                            varCurves[static_cast<size_t> (c)][static_cast<size_t> (i)].set (static_cast<Curve> (c), sym[i]);
        toneSmoother.skip (len);

        for (int c = 0; c < chans; ++c)
        {
            auto& ch = channels[static_cast<size_t> (c)];
            float* x = osBlock.getChannelPointer (static_cast<size_t> (c)) + start;
            for (int i = 0; i < len; ++i)
            {
                const double xi = x[i];
                const double u = drive[i] * xi;
                const bool varying = symVar[i];
                // The first chunk-curve sample after per-sample ones: ADAA's cached G1 belongs to
                // the previous sample's curve, so it is recomputed (time-varying step) once.
                const bool adaaVarying = varying || (i > 0 ? symVar[i - 1] : lastSymVarying);
                const auto glassW = varying ? glassWeightsFor (sym[i]) : chunkGlassWeights;
                auto curveFor = [&] (Curve cv) -> const BiasedCurve&
                {
                    return varying ? varCurves[static_cast<size_t> (cv)][static_cast<size_t> (i)]
                                   : chunkCurves[static_cast<size_t> (cv)];
                };

                double roundVal = 0.0;
                if (neededCurves[static_cast<size_t> (Curve::round)])
                    roundVal = curveSample (ch, Curve::round, curveFor (Curve::round), u, xi, gAmount[i], glassW, adaaVarying);

                auto curveOut = [&] (Curve cv) -> double
                {
                    return cv == Curve::round ? roundVal
                                              : curveSample (ch, cv, curveFor (cv), u, xi, gAmount[i], glassW, adaaVarying);
                };

                // Morph blends each curve with Round before the curve crossfade, so a change to (or
                // from) Round while Morph is up stays continuous. For Round itself the blend adds
                // morph * (agRound - agCur) * round, exactly 0 once both gains have settled.
                auto morphed = [&] (double v) { return morphing ? v + morph[i] * (agRound[i] * roundVal - v) : v; };
                double wet = morphed (agCur[i] * curveOut (currentCurve));
                if (fadingCurve && fade[i] < 1.0f)
                {
                    const double old = morphed (agPrev[i] * curveOut (previousCurve));
                    wet = old + fade[i] * (wet - old);
                }

                // ADAA droop compensation (linear phase, delay 1.5): wet total delay = 2 samples.
                const double comp = compA * (wet + ch.w3) + compB * (ch.w1 + ch.w2);
                ch.w3 = ch.w2;
                ch.w2 = ch.w1;
                ch.w1 = wet;
                wet = comp;

                // DC is removed before the trim measures the wet signal: the even Chebyshev terms
                // (and asymmetric curves) create DC that the blocker would remove afterwards anyway.
                wet = ch.dc.process (wet);
                // Linked envelopes (summed over channels) of what is heard: both signals go through
                // a 20 Hz high-pass (measurement only), so infrasonic offsets (even-order DC tails)
                // do not count; values are capped at +24 dBFS. Spikes pause it (see below).
                const double mIn = ch.measureIn.process (xi), mWet = ch.measureWet.process (wet);
                sqIn[i] += std::min (mIn * mIn, measureCapSq);
                sqWet[i] += std::min (mWet * mWet, measureCapSq);
                rawSq[i] += xi * xi;
                maxSq[i] = std::max (maxSq[i], xi * xi);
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

                // WAVE's own dry path: a plain 2-sample delay, aligned with the wet path.
                const double dry = ch.x2;
                ch.x2 = ch.x1;
                ch.x1 = xi;

                x[i] = static_cast<float> (dry + mixv[i] * (wet - dry));
                ch.lastU = u;
            }
        }

        // A spike (an input sample above +12 dBFS and 20 dB above the input power of the last
        // ~50 ms: a garbage sample, or an isolated click) pauses the 400 ms measurement for 10 ms,
        // with the oversampler's ringing and the high-pass tail around it, so it cannot hijack the
        // trim. A sustained hot signal is not a spike: it keeps being measured.
        for (int i = 0; i < len; ++i)
        {
            const bool spike = maxSq[i] > spikeMinSq && maxSq[i] > spikeRatio * spikeEnv;
            spikeEnv = spikeEnvCoeff * spikeEnv + (1.0 - spikeEnvCoeff) * std::min (rawSq[i], measureCapSq);
            measureFreeze = spike ? measureFreezeSamples : std::max (0, measureFreeze - 1);
            if (! target.autoGain || measureFreeze > 0)
                continue;
            envIn = envCoeff * envIn + (1.0 - envCoeff) * sqIn[i];
            envWet = envCoeff * envWet + (1.0 - envCoeff) * sqWet[i];
        }
        lastSymVarying = symVar[len - 1];
    }

    for (int c = 0; c < chans; ++c)
        padding.process (c, osBlock.getChannelPointer (static_cast<size_t> (c)), osBlock.getChannelPointer (static_cast<size_t> (c)), nOs);

    os->processSamplesDown (block);
}

} // namespace sunwave::wave
