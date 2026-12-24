#pragma once

#include <array>
#include <atomic>

namespace sunwave
{

/**
 * Lock-free single-producer / single-consumer capture of short signal frames for
 * the UI (WAVE visor). The audio thread fills a frame starting at a rising zero
 * crossing and publishes it through a triple buffer: neither side ever waits and
 * the reader always gets a complete, consistent frame.
 */
class ScopeTap
{
public:
    static constexpr int frameSize = 2048;

    struct Frame
    {
        std::array<float, frameSize> samples {};
        int length = 0;
    };

    /** Audio thread. `cooldownSamples` limits how often frames are published. */
    void push (const float* data, int numSamples, int cooldownSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float x = data[i];
            if (cooldown > 0)
            {
                --cooldown;
            }
            else if (! capturing)
            {
                if (previous <= 0.0f && x > 0.0f)   // rising zero crossing: start a frame
                {
                    capturing = true;
                    frames[static_cast<size_t> (writeIndex)].length = 0;
                }
            }
            if (capturing)
            {
                auto& f = frames[static_cast<size_t> (writeIndex)];
                f.samples[static_cast<size_t> (f.length++)] = x;
                if (f.length == frameSize)
                {
                    writeIndex = middle.exchange (writeIndex, std::memory_order_acq_rel);
                    fresh.store (true, std::memory_order_release);
                    capturing = false;
                    cooldown = cooldownSamples;
                }
            }
            previous = x;
        }
    }

    /** UI thread: returns the newest complete frame (or nullptr if nothing new). */
    const Frame* pull() noexcept
    {
        if (! fresh.exchange (false, std::memory_order_acq_rel))
            return nullptr;
        readIndex = middle.exchange (readIndex, std::memory_order_acq_rel);
        return &frames[static_cast<size_t> (readIndex)];
    }

    /** Audio thread (prepare/reset). */
    void reset() noexcept
    {
        capturing = false;
        cooldown = 0;
        previous = 0.0f;
    }

private:
    std::array<Frame, 3> frames {};
    std::atomic<int> middle { 1 };
    std::atomic<bool> fresh { false };
    int writeIndex = 0;   // audio thread only
    int readIndex = 2;    // UI thread only
    bool capturing = false;
    int cooldown = 0;
    float previous = 0.0f;
};

} // namespace sunwave
