#pragma once

#include "core/DryDelay.h"
#include "core/Module.h"
#include "core/Smoothing.h"
#include "core/dsp/FirOversampler.h"
#include "core/dsp/Svf.h"
#include "modules/wave/WaveShapers.h"

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>
#include <vector>

namespace sunwave::wave
{

/** All WAVE settings for one block (targets; the engine smooths them). */
struct WaveSettings
{
    Curve curve = Curve::warm;
    double driveDb = 6.0;      // 0..24
    double symmetry = 0.0;     // -1..+1
    double toneHz = 20000.0;   // 1k..20k, 20k = open
    double morph = 0.0;        // 0..1 (blend with Round)
    double mix = 1.0;          // 0..1 (WAVE's own dry/wet, done at the oversampled rate)
    bool autoGain = true;
};

/**
 * WAVE processing at one oversampling factor: linear-phase FIR up/down sampling
 * (D-021), curves with ADAA, Glass harmonic synthesis, Tone low-pass, Morph,
 * static auto-gain, DC blocking and WAVE's own mix, all at the oversampled rate.
 * An extra integer delay at the oversampled rate pads the latency to a whole
 * number of base-rate samples (`targetLatency`), equal for every factor.
 */
class WaveEngine
{
public:
    /** factorLog2: 1 = 2x, 2 = 4x. Allocates. */
    void prepare (double baseSampleRate, int maxBlock, int numChannels, int factorLog2);

    /** JUCE's own (possibly fractional) latency of the up/down chain, base-rate samples. */
    /** Natural latency in base-rate samples: up/down filters + the engine's internal delay. */
    [[nodiscard]] double naturalLatency() const noexcept
    {
        return filterLatencySamples + static_cast<double> (internalDelayOs) / static_cast<double> (1 << factorLog2);
    }

    /**
     * Drive offset in dB for each base-rate sample of the next process() call, or nullptr for none
     * (TIDE's Wave destination). Read once per chunk, at absolute positions.
     */
    void setDriveModulation (const float* offsetsDb) noexcept { driveMod = offsetsDb; }

    /** Pads the total latency to `targetLatency` base-rate samples (must be >= naturalLatency()). */
    void setTargetLatency (int targetLatency);

    void reset() noexcept;
    void setSettings (const WaveSettings& s) noexcept;
    void snapToSettings (const WaveSettings& s) noexcept;

    /** In place, base rate, numSamples <= maxBlock. */
    void process (const AudioView& io) noexcept;

    /** Copies the adaptive auto-gain state (used when switching factor, avoids a level dip). */
    void copyAdaptiveStateFrom (const WaveEngine& other) noexcept;

    /** Linear-phase delay inside the engine, oversampled samples (ADAA half + compensation 1.5). */
    static constexpr int internalDelayOs = 2;
    [[nodiscard]] int factor() const noexcept { return 1 << factorLog2; }

    static constexpr double rampSeconds = 0.020;
    static constexpr double curveFadeSeconds = 0.030;
    static constexpr int chunk = 64;   // per-sample parameter values are generated in stack chunks

private:
    struct Channel
    {
        std::array<Adaa1, 3> adaa {};   // warm, round, fold
        dsp::SvfState roundLp, glassLp, toneLp;
        dsp::DcBlocker dc;
        dsp::DcBlocker measureIn, measureWet;   // 20 Hz high-pass of the auto-gain measurement
        double glassEnv = 0.0;
        int glassHold = 0;
        double glassPrev = 0.0;         // 2-tap average of the Glass output (matches ADAA's delay)
        double lastU = 0.0;
        double w1 = 0.0, w2 = 0.0, w3 = 0.0;   // droop compensation history (wet)
        double x1 = 0.0, x2 = 0.0;             // WAVE's dry path (2-sample delay)
    };

    void updateTargets (bool snap) noexcept;
    void applyDriveModulation (int baseIndex) noexcept;
    [[nodiscard]] double autoGainFor (Curve c) const noexcept;
    void updateChunkCoefficients() noexcept;
    void refreshNeeded() noexcept;
    void startCurveFade() noexcept;
    double curveSample (Channel& ch, Curve c, const BiasedCurve& bc, double u, double x, double glassAmountNow,
                        const std::array<double, 5>& glassW, bool varying) noexcept;
    void primeCurve (Curve c, const BiasedCurve& bc) noexcept;

    dsp::FirOversampler os;
    bool prepared = false;
    std::vector<Channel> channels;
    DryDelay padding;
    double baseRate = 48000.0, osRate = 96000.0, filterLatencySamples = 0.0;
    int factorLog2 = 1, maxBlockSize = 0, numCh = 2;

    WaveSettings target;
    Curve currentCurve = Curve::warm, previousCurve = Curve::warm, requestedCurve = Curve::warm;
    bool morphing = false;
    float symAtChunk = 0.0f;
    double compA = 0.0, compB = 0.5;
    std::array<std::array<BiasedCurve, chunk>, numCurves> varCurves {};   // per-sample curves while Symmetry ramps
    LinearSmoother curveFade;            // 0 -> 1 while switching from previousCurve to currentCurve
    bool fadingCurve = false;
    bool roundActive = false;
    std::array<bool, numCurves> curveActive {};

    LinearSmoother driveSmoother, mixSmoother, morphSmoother, symmetrySmoother;
    LinearSmoother agCurrentSmoother, agPreviousSmoother, agRoundSmoother, glassAmountSmoother;
    LinearSmoother toneSmoother, toneBlendSmoother;

    dsp::SvfCoeffs roundLpCoeffs, glassLpCoeffs, toneLpCoeffs;
    double roundLpHz = -1.0;
    int glassHoldSamples = 0;
    double glassReleaseCoeff = 0.0;
    // Adaptive auto-gain trim on top of the static table (D-024): linked RMS envelopes of the
    // input and of the wet signal (before Tone), compared at chunk boundaries.
    double envIn = 0.0, envWet = 0.0, envCoeff = 0.9999;
    int measureFreeze = 0, measureFreezeSamples = 1920;   // auto-gain measurement pause after a spike
    double spikeEnv = 0.0, spikeEnvCoeff = 0.9999;        // ~50 ms input power, for spike detection
    bool lastSymVarying = false;                           // last sample of the previous chunk used per-sample curves
    LinearSmoother trimSmoother;

    // Drive modulation: while active, the drive-dependent smoothers follow target.driveDb (glided)
    // plus the offset, refreshed every chunk; the block-level targets leave them alone.
    const float* driveMod = nullptr;
    bool driveModActive = false;
    double glidedDriveDb = 0.0, effectiveDriveDb = 0.0, glidedAutoGain = 1.0;

    int chunkPhase = 0;                                   // position inside the current absolute chunk
    std::array<bool, numCurves> neededCurves {};
    std::array<BiasedCurve, numCurves> chunkCurves {};
    std::array<double, 5> chunkGlassWeights = glassWeights;
};

} // namespace sunwave::wave
