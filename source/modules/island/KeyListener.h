#pragma once

#include "core/Module.h"
#include "core/dsp/Svf.h"

#include <atomic>
#include <mutex>
#include <vector>

namespace sunwave::island
{

struct DetectedKey
{
    int root = -1;        // 0 = C .. 11 = B, -1 = nothing clear was heard
    bool minor = false;
};

/**
 * The Listen button. The audio thread only copies a decimated mono version of the input into a
 * preallocated buffer; the analysis (FFT, pitch-class profile) runs on the message thread.
 */
class KeyListener
{
public:
    static constexpr double maxSeconds = 8.0, minSeconds = 1.5;
    enum class State { idle, recording, full };

    void prepare (double sampleRate);
    void push (const AudioView& io) noexcept;            // audio thread

    void start() noexcept;                               // message thread
    void cancel() noexcept { state.store (State::idle); }
    [[nodiscard]] State getState() const noexcept { return state.load(); }
    [[nodiscard]] float progress() const noexcept;
    /** Stops recording and analyses what was heard. Message thread; allocates. */
    [[nodiscard]] DetectedKey finish();

private:
    std::mutex messageSide;   // prepare() against finish(); never taken by the audio thread
    std::vector<float> data;
    std::atomic<int> length { 0 };
    std::atomic<State> state { State::idle };
    std::atomic<bool> writing { false };
    dsp::SvfCoeffs lowPass;
    dsp::SvfState stage1, stage2;
    double rate = 12000.0;
    int factor = 4, count = 0;
};

} // namespace sunwave::island
