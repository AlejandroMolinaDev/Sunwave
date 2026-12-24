#pragma once

#include <cstdint>
#include <optional>

namespace juce { class AudioPlayHead; }

namespace sunwave
{

/** Plain snapshot of what the host reported for one block (no JUCE types, easy to fake in tests). */
struct HostTimeInfo
{
    std::optional<double> bpm;
    std::optional<double> ppq;
    std::optional<double> barStartPpq;
    std::optional<double> loopStartPpq, loopEndPpq;
    bool isPlaying = false;
    bool isLooping = false;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;

    /** Reads the host play head. Safe to call on the audio thread (no allocation). */
    static HostTimeInfo fromPlayHead (juce::AudioPlayHead* playHead) noexcept;
};

/**
 * Musical time for the current block, sample-accurate.
 *
 * Modules compute their phase from ppqAt(i) instead of accumulating it, so
 * loops and jumps in the host realign them automatically and renders are
 * deterministic.
 */
struct TransportState
{
    double sampleRate = 48000.0;
    double bpm = 120.0;
    double ppqStart = 0.0;           // musical position (quarter notes) of sample 0 of this block
    double ppqPerSample = 120.0 / 60.0 / 48000.0;
    bool isPlaying = false;          // host transport running
    bool hostSync = false;           // ppqStart comes from the host (false: internal free-running clock)
    bool jumped = true;              // discontinuity at the start of this block (start, jump, loop)
    bool looping = false;
    double loopStartPpq = 0.0, loopEndPpq = 0.0;
    double barStartPpq = 0.0;        // start of the bar containing ppqAt(0)
    int timeSigNumerator = 4, timeSigDenominator = 4;
    int sampleOffset = 0;            // offset of this (sub-)block inside the host block

    // Musical line that was playing before the last discontinuity (jump or loop wrap), so audio
    // delayed by the chain latency still gets the position it was played at (D-028).
    static constexpr int noOldLine = 1 << 29;
    double oldLinePpq = 0.0;         // old line extrapolated to sample 0 of the host block
    double oldLinePpqPerSample = 0.0;
    int newLineAgo = noOldLine;      // samples between the discontinuity and the host block start

    // What the host itself reported (also when stopped) -- for the UI readout only.
    double hostPpq = 0.0;
    bool hostPpqValid = false;

    [[nodiscard]] double beatsPerBar() const noexcept
    {
        return static_cast<double> (timeSigNumerator) * 4.0 / static_cast<double> (timeSigDenominator);
    }

    /** Musical position of sample `index` of the block, wrapping at the host loop end. Samples from
     *  before the last jump or loop wrap (negative offsets) stay on the line they were played on. */
    [[nodiscard]] double ppqAt (int index) const noexcept;

    /** Position of this (sub-)block's first sample on the line that plays now, even if that sample
     *  was played before a jump: what a free-running LFO is anchored to when playback starts. */
    [[nodiscard]] double currentLinePpq() const noexcept { return ppqStart + static_cast<double> (sampleOffset) * ppqPerSample; }

    /**
     * State for a sub-block starting `offset` samples later (used when the processor
     * splits oversized host blocks). ppqAt() stays bit-identical to the unsplit block.
     * A negative offset gives the musical time of audio delayed by that many samples
     * (SignalChain uses it so modules after a latent one stay on the beat).
     */
    [[nodiscard]] TransportState atOffset (int offset) const noexcept;
};

/** Turns per-block host information into a robust, sample-accurate TransportState. */
class TransportTracker
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    const TransportState& update (const HostTimeInfo& info, int numSamples) noexcept;
    [[nodiscard]] const TransportState& state() const noexcept { return st; }

    /**
     * Tolerance (in samples) between the predicted and the reported ppq before a jump is
     * declared. A tempo change adds (previous block length x tempo delta) on top.
     */
    static constexpr double jumpToleranceSamples = 2.0;

private:
    void reanchorFreeClock (double ppq) noexcept;
    void updateOldLine (const TransportState& previous, bool hadPrevious) noexcept;

    TransportState st;
    double expectedNextPpq = 0.0;
    double lastPpqPerSample = 0.0;
    int lastBlockSamples = 0;
    bool hasExpected = false;
    bool wasHostSync = false;

    // Free-running clock: ppq = origin + samples * ppqPerSample (partition-independent).
    double freeOriginPpq = 0.0;
    std::int64_t freeSamples = 0;
    double freePpqPerSample = 0.0;
};

} // namespace sunwave
