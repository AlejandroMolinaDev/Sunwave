#pragma once

#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <random>

namespace sunwave::test
{

/** Play head that simulates a host transport (default 94 BPM, 4/4). */
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    double bpm = 94.0;
    double ppq = 0.0;
    bool playing = true;
    bool looping = false;
    double loopStart = 0.0, loopEnd = 0.0;
    int sigNum = 4, sigDen = 4;
    double sampleRate = 48000.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        info.setTimeSignature (TimeSignature { sigNum, sigDen });
        info.setIsPlaying (playing);
        info.setIsLooping (looping);
        if (looping)
            info.setLoopPoints (LoopPoints { loopStart, loopEnd });
        const double bpb = sigNum * 4.0 / sigDen;
        info.setPpqPositionOfLastBarStart (std::floor (ppq / bpb) * bpb);
        return info;
    }

    /**
     * Advances like a host would after a block of n samples. As real hosts do, the
     * position is derived from an absolute sample count (not accumulated per block),
     * re-anchored when a test sets `ppq` directly or at a loop wrap.
     */
    void advance (int n)
    {
        if (! playing)
            return;
        if (ppq != lastComputed)
        {
            anchorPpq = ppq;
            samplesSinceAnchor = 0;
        }
        samplesSinceAnchor += n;
        ppq = anchorPpq + static_cast<double> (samplesSinceAnchor) * bpm / 60.0 / sampleRate;
        if (looping && ppq >= loopEnd)
        {
            ppq = loopStart + (ppq - loopEnd);
            anchorPpq = ppq;
            samplesSinceAnchor = 0;
        }
        lastComputed = ppq;
    }

private:
    double anchorPpq = 0.0, lastComputed = 0.0;
    long long samplesSinceAnchor = 0;
};

/** Owns a processor and drives it like a host. */
struct TestHost
{
    std::unique_ptr<SunwaveAudioProcessor> proc = std::make_unique<SunwaveAudioProcessor>();
    FakePlayHead playHead;
    double sampleRate = 48000.0;
    int blockSize = 512;

    explicit TestHost (int numIn = 2, int numOut = 2, double sr = 48000.0, int block = 512)
    {
        setLayout (numIn, numOut);
        prepare (sr, block);
    }

    void setLayout (int numIn, int numOut)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (numIn == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.outputBuses.add (numOut == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        const bool ok = proc->setBusesLayout (layout);
        jassert (ok);
        juce::ignoreUnused (ok);
    }

    /** Appends a test module to the chain (enabled) and re-prepares the processor. */
    ModuleSlot& addModule (std::unique_ptr<Module> module)
    {
        auto& slot = proc->getChain().add (std::move (module));
        slot.setEnabled (true);
        prepare (sampleRate, blockSize);
        return slot;
    }

    /** Processes buffer[start, start+len) in place (same block rules as process()). */
    void processRange (juce::AudioBuffer<float>& buffer, int start, int len, const std::function<int()>& nextBlockSize = {})
    {
        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), start, len);
        process (view, nextBlockSize);
    }

    void prepare (double sr, int block)
    {
        sampleRate = sr;
        blockSize = block;
        playHead.sampleRate = sr;
        proc->setPlayHead (&playHead);
        proc->setRateAndBufferSizeDetails (sr, block);
        proc->prepareToPlay (sr, block);
    }

    /** Sets a parameter by real value (e.g. dB or %), notifying like a host automation write. */
    void setParam (const char* id, float realValue)
    {
        auto* p = proc->getState().getParameter (id);
        jassert (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
    }

    /**
     * Processes `buffer` in place, split into blocks. `blockSizes` (optional) returns the size of
     * each successive block; by default the prepared block size is used.
     */
    void process (juce::AudioBuffer<float>& buffer, const std::function<int()>& nextBlockSize = {},
                  const std::function<void (juce::MidiBuffer&, int start, int len)>& midiFor = {})
    {
        juce::MidiBuffer midi;
        const int total = buffer.getNumSamples();
        int pos = 0;
        while (pos < total)
        {
            const int want = nextBlockSize ? nextBlockSize() : blockSize;
            const int len = juce::jmin (juce::jmax (1, want), total - pos);
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, len);
            midi.clear();
            if (midiFor)
                midiFor (midi, pos, len);
            proc->processBlock (view, midi);
            playHead.advance (len);
            pos += len;
        }
    }
};

/** Deterministic white noise + sine test signal. */
inline juce::AudioBuffer<float> makeTestSignal (int numChannels, int numSamples, double sr = 48000.0, unsigned seed = 1234)
{
    juce::AudioBuffer<float> b (numChannels, numSamples);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> dist (-0.25f, 0.25f);
    for (int c = 0; c < numChannels; ++c)
        for (int i = 0; i < numSamples; ++i)
            b.setSample (c, i, dist (rng) + 0.4f * static_cast<float> (std::sin (2.0 * juce::MathConstants<double>::pi * (220.0 + 110.0 * c) * i / sr)));
    return b;
}

/** `in` delayed by n samples (zeros first), same length: the expected output of a latent null. */
inline juce::AudioBuffer<float> delayedBy (const juce::AudioBuffer<float>& in, int n)
{
    juce::AudioBuffer<float> out (in.getNumChannels(), in.getNumSamples());
    out.clear();
    if (n < in.getNumSamples())
        for (int c = 0; c < in.getNumChannels(); ++c)
            out.copyFrom (c, n, in, c, 0, in.getNumSamples() - n);
    return out;
}

/** True if both buffers are bit-identical. On a mismatch it prints where (and the values), so a
 *  failure on a CI machine can be diagnosed from the log alone. */
inline bool bitIdentical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
    {
        std::fprintf (stderr, "bitIdentical: shape %dx%d vs %dx%d\n", a.getNumChannels(), a.getNumSamples(),
                      b.getNumChannels(), b.getNumSamples());
        return false;
    }
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * static_cast<size_t> (a.getNumSamples())) != 0)
        {
            int first = 0, count = 0;
            float maxDiff = 0.0f;
            for (int i = a.getNumSamples() - 1; i >= 0; --i)
                if (std::memcmp (a.getReadPointer (c) + i, b.getReadPointer (c) + i, sizeof (float)) != 0)
                {
                    first = i;
                    ++count;
                    maxDiff = std::max (maxDiff, std::abs (a.getSample (c, i) - b.getSample (c, i)));
                }
            std::fprintf (stderr, "bitIdentical: channel %d, %d samples differ, first at %d (%.9g vs %.9g), max |diff| %.3g\n",
                          c, count, first, static_cast<double> (a.getSample (c, first)),
                          static_cast<double> (b.getSample (c, first)), static_cast<double> (maxDiff));
            return false;
        }
    return true;
}

} // namespace sunwave::test
