// Render harness (SPEC 13): renders synthetic inputs (and any WAV in the input
// folder) through Sunwave and writes WAV files the owner can listen to.
//
//   SunwaveRender <outputDir> [inputDir]
//
// Phase 1: there are no effect modules yet, so the "default" render must be
// identical to the input (the harness checks it). Later phases add one render
// per scene and per preset.
#include "PluginProcessor.h"
#include "helpers/SignalGen.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>

using namespace sunwave;

namespace
{
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    constexpr double bpm = 94.0;

    class RenderPlayHead final : public juce::AudioPlayHead
    {
    public:
        double ppq = 0.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm (bpm);
            info.setPpqPosition (ppq);
            info.setIsPlaying (true);
            info.setTimeSignature (TimeSignature { 4, 4 });
            return info;
        }
    };

    bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sr)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (file.createOutputStream().release());
        if (stream == nullptr)
            return false;
        juce::WavAudioFormat wav;
        auto options = juce::AudioFormatWriterOptions{}
                           .withSampleRate (sr)
                           .withNumChannels (buffer.getNumChannels())
                           .withBitsPerSample (24);
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
            return false;
        return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    }

    juce::AudioBuffer<float> toBuffer (const test::StereoSignal& s)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (s.left.size()));
        b.copyFrom (0, 0, s.left.data(), b.getNumSamples());
        b.copyFrom (1, 0, s.right.data(), b.getNumSamples());
        return b;
    }

    /** Renders `input` through a fresh processor configured by `configure`. */
    juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& input, double sr,
                                     const std::function<void (SunwaveAudioProcessor&)>& configure)
    {
        SunwaveAudioProcessor proc;
        RenderPlayHead playHead;
        proc.setPlayHead (&playHead);
        if (configure)
            configure (proc);
        proc.setRateAndBufferSizeDetails (sr, blockSize);
        proc.prepareToPlay (sr, blockSize);

        // Pad the end with the processor's tail so echoes/reverbs are not cut.
        const int tail = static_cast<int> (proc.getTailLengthSeconds() * sr) + proc.getLatencySamples();
        juce::AudioBuffer<float> buffer (2, input.getNumSamples() + tail);
        buffer.clear();
        for (int c = 0; c < 2; ++c)
            buffer.copyFrom (c, 0, input, juce::jmin (c, input.getNumChannels() - 1), 0, input.getNumSamples());

        juce::MidiBuffer midi;
        for (int pos = 0; pos < buffer.getNumSamples(); pos += blockSize)
        {
            const int len = juce::jmin (blockSize, buffer.getNumSamples() - pos);
            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, pos, len);
            proc.processBlock (view, midi);
            playHead.ppq += len * bpm / 60.0 / sr;
        }
        return buffer;
    }

    bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int numSamples)
    {
        for (int c = 0; c < 2; ++c)
            if (std::memcmp (a.getReadPointer (c), b.getReadPointer (juce::jmin (c, b.getNumChannels() - 1)),
                             sizeof (float) * static_cast<size_t> (numSamples)) != 0)
                return false;
        return true;
    }
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File outDir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])
                                       : juce::File::getCurrentWorkingDirectory().getChildFile ("renders");
    const juce::File inDir = argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]) : juce::File();

    int failures = 0;
    std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> inputs;
    for (auto& [name, signal] : test::standardInputs (sampleRate))
        inputs.emplace_back (juce::String (name), toBuffer (signal));

    // Owner-supplied files (tests/render/input/*.wav).
    if (inDir.isDirectory())
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (const auto& f : inDir.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac"))
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
            if (reader == nullptr || std::abs (reader->sampleRate - sampleRate) > 1.0)
            {
                std::cout << "skip (unreadable or not 48 kHz): " << f.getFileName() << "\n";
                continue;
            }
            juce::AudioBuffer<float> b (static_cast<int> (juce::jmin<juce::int64> (2, reader->numChannels)),
                                        static_cast<int> (reader->lengthInSamples));
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            inputs.emplace_back ("user_" + f.getFileNameWithoutExtension(), std::move (b));
        }
    }

    for (const auto& [name, input] : inputs)
    {
        if (! writeWav (outDir.getChildFile ("inputs/" + name + ".wav"), input, sampleRate))
        {
            std::cout << "ERROR writing input " << name << "\n";
            ++failures;
        }

        const auto out = render (input, sampleRate, {});
        const bool ok = writeWav (outDir.getChildFile ("phase1/" + name + "_default.wav"), out, sampleRate);
        const bool null = identical (out, input, input.getNumSamples());
        std::cout << name << ": peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()))
                  << " dBFS, " << (null ? "pass-through bit-exact" : "DIFFERS from input") << "\n";
        if (! ok || ! null)
            ++failures;
    }

    std::cout << (failures == 0 ? "renders OK" : "renders FAILED") << " -> " << outDir.getFullPathName() << "\n";
    return failures == 0 ? 0 : 1;
}
