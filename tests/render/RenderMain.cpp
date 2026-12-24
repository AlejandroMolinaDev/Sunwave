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
#include "params/ParamIDs.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <cmath>
#include <cstring>
#include <functional>
#include <algorithm>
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
        // The preset collection is long: FLAC (16 bits) keeps its download small.
        const bool flac = file.hasFileExtension ("flac");
        std::unique_ptr<juce::AudioFormat> format;
        if (flac)
            format = std::make_unique<juce::FlacAudioFormat>();
        else
            format = std::make_unique<juce::WavAudioFormat>();
        auto options = juce::AudioFormatWriterOptions{}
                           .withSampleRate (sr)
                           .withNumChannels (buffer.getNumChannels())
                           .withBitsPerSample (flac ? 16 : 24);
        auto writer = format->createWriterFor (stream, options);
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

        // Latency-compensated (like a host with delay compensation): renders line up with the
        // inputs sample for sample, ready for A/B in any DAW.
        const int latency = proc.getLatencySamples();
        juce::AudioBuffer<float> out (2, buffer.getNumSamples() - latency);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, 0, buffer, c, latency, out.getNumSamples());
        return out;
    }

    void setParam (SunwaveAudioProcessor& p, const char* paramId, float value)
    {
        auto* param = p.getState().getParameter (paramId);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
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
            juce::AudioBuffer<float> b (static_cast<int> (std::min<juce::int64> (2, static_cast<juce::int64> (reader->numChannels))),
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
        // Defaults (every module off, limiter transparent below -1 dBFS): latency-compensated output
        // must equal the input bit for bit.
        const bool null = identical (out, input, input.getNumSamples());
        std::cout << name << ": peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()))
                  << " dBFS, " << (null ? "pass-through bit-exact" : "DIFFERS from input") << "\n";
        if (! ok || ! null)
            ++failures;
    }

    // ---- Phase 2: A/B of the four WAVE curves on the synthetic sources (+ TONE / WIDTH) ----
    const char* curveNames[] = { "warm", "round", "fold", "glass" };
    for (const auto& [name, input] : inputs)
    {
        if (name.startsWith ("user_") || name == "chords")
            continue;
        for (int curve = 0; curve < 4; ++curve)
        {
            const auto out = render (input, sampleRate, [curve] (SunwaveAudioProcessor& p)
            {
                setParam (p, params::id::waveOn, 1.0f);
                setParam (p, params::id::waveCurve, static_cast<float> (curve));
                setParam (p, params::id::waveDrive, 12.0f);
            });
            const auto file = "phase2/wave_" + juce::String (curveNames[curve]) + "_" + name + ".wav";
            if (! writeWav (outDir.getChildFile (file), out, sampleRate))
                ++failures;
            std::cout << file << ": peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " dBFS\n";
        }
    }
    for (const auto& [name, input] : inputs)
    {
        if (name == "chords")
        {
            const auto bright = render (input, sampleRate, [] (SunwaveAudioProcessor& p)
            {
                setParam (p, params::id::toneOn, 1.0f);
                setParam (p, params::id::toneSunlight, 4.0f);
                setParam (p, params::id::toneAir, 3.0f);
            });
            const auto warm = render (input, sampleRate, [] (SunwaveAudioProcessor& p)
            {
                setParam (p, params::id::toneOn, 1.0f);
                setParam (p, params::id::toneSunlight, -4.0f);
            });
            failures += writeWav (outDir.getChildFile ("phase2/tone_sunlight_bright_chords.wav"), bright, sampleRate) ? 0 : 1;
            failures += writeWav (outDir.getChildFile ("phase2/tone_sunlight_warm_chords.wav"), warm, sampleRate) ? 0 : 1;
        }
        if (name == "pad")
        {
            const auto wide = render (input, sampleRate, [] (SunwaveAudioProcessor& p)
            {
                setParam (p, params::id::widthOn, 1.0f);
                setParam (p, params::id::widthAmount, 170.0f);
            });
            failures += writeWav (outDir.getChildFile ("phase2/width_170_monobass_pad.wav"), wide, sampleRate) ? 0 : 1;
        }
    }

    // ---- Phases 3 and 4: BREEZE, TIDE, ECHO, SHORE (94 BPM, like the play head) ----
    struct Example
    {
        const char* source;
        const char* file;
        std::vector<std::pair<const char*, float>> params;
    };
    std::vector<Example> examples {
        { "pad", "phase3/breeze_ensemble_pad", { { params::id::breezeOn, 1 }, { params::id::breezeVoices, 4 - 2 }, { params::id::breezeSpread, 100 } } },
        { "keys", "phase3/breeze_sway_keys", { { params::id::breezeOn, 1 }, { params::id::breezeMix, 0 }, { params::id::breezeWow, 12 }, { params::id::breezeFlutter, 40 } } },
        { "pad", "phase3/tide_dembow_volume_pad", { { params::id::tideOn, 1 }, { params::id::tideShape, 3 }, { params::id::tideVolume, 90 } } },
        { "pad", "phase3/tide_dembow_swing_volume_pad", { { params::id::tideOn, 1 }, { params::id::tideShape, 3 }, { params::id::tideVolume, 90 }, { params::id::tideSwing, 25 } } },
        { "chords", "phase3/tide_swell_filter_chords", { { params::id::tideOn, 1 }, { params::id::tideShape, 2 }, { params::id::tideRate, 8 }, { params::id::tideVolume, 0 },
                                                  { params::id::tideFilter, 60 }, { params::id::tideCutoff, 900 }, { params::id::tideResonance, 35 }, { params::id::tideFilterSlope, 1 } } },
        { "pluck", "phase3/tide_random_pan_pluck", { { params::id::tideOn, 1 }, { params::id::tideShape, 4 }, { params::id::tideRate, 2 }, { params::id::tideVolume, 0 }, { params::id::tidePan, 80 } } },
        { "lead", "phase3/tide_wave_drive_lead", { { params::id::waveOn, 1 }, { params::id::waveCurve, 2 }, { params::id::waveDrive, 10 }, { params::id::tideOn, 1 },
                                            { params::id::tideRate, 5 }, { params::id::tideVolume, 0 }, { params::id::tideWave, 100 } } },
    };
    using namespace params;
    const std::vector<Example> spaces {
        { "pluck", "phase4/echo_clean_dotted_pluck", { { id::echoOn, 1 }, { id::echoFeedback, 45 }, { id::echoPingPong, 1 }, { id::echoMix, 45 } } },
        { "keys", "phase4/echo_tape_keys", { { id::echoOn, 1 }, { id::echoMode, 1 }, { id::echoTime, 7 }, { id::echoFeedback, 55 }, { id::echoMix, 45 } } },
        { "chords", "phase4/echo_dub_chords", { { id::echoOn, 1 }, { id::echoMode, 2 }, { id::echoFeedback, 75 }, { id::echoDuck, 9 }, { id::echoMix, 60 } } },
        { "pluck", "phase4/shore_open_air_pluck", { { id::shoreOn, 1 }, { id::shoreSpace, 0 }, { id::shoreDecay, 2.5f }, { id::shoreMix, 40 } } },
        { "pluck", "phase4/shore_cabana_pluck", { { id::shoreOn, 1 }, { id::shoreSpace, 1 }, { id::shoreDecay, 0.7f }, { id::shoreMix, 40 } } },
        { "pluck", "phase4/shore_cove_pluck", { { id::shoreOn, 1 }, { id::shoreSpace, 2 }, { id::shoreDecay, 5 }, { id::shoreMix, 40 } } },
        { "pluck", "phase4/shore_plate_pluck", { { id::shoreOn, 1 }, { id::shoreSpace, 3 }, { id::shoreDecay, 2 }, { id::shoreMix, 40 } } },
        { "lead", "phase4/echo_into_shore_ducked_lead", { { id::echoOn, 1 }, { id::echoFeedback, 50 }, { id::echoDuck, 12 }, { id::shoreOn, 1 }, { id::shoreDuck, 9 }, { id::shoreMix, 45 } } },
    };
    examples.insert (examples.end(), spaces.begin(), spaces.end());

    // ISLAND: the standard sources are in F# minor (key 6).
    const std::vector<Example> islands {
        { "pluck", "phase5/island_steel_follow_pluck", { { id::islandOn, 1 }, { id::islandTuning, 0 }, { id::islandMix, 60 }, { id::islandDecay, 1.5f } } },
        { "pluck", "phase5/island_marimba_follow_pluck", { { id::islandOn, 1 }, { id::islandModel, 1 }, { id::islandTuning, 0 }, { id::islandMix, 60 } } },
        { "pluck", "phase5/island_kalimba_follow_pluck", { { id::islandOn, 1 }, { id::islandModel, 2 }, { id::islandTuning, 0 }, { id::islandMix, 60 }, { id::islandOctave, 2 } } },
        { "pluck", "phase5/island_bamboo_follow_pluck", { { id::islandOn, 1 }, { id::islandModel, 3 }, { id::islandTuning, 0 }, { id::islandMix, 60 }, { id::islandDecay, 0.5f } } },
        { "chords", "phase5/island_steel_key_strike_chords", { { id::islandOn, 1 }, { id::islandKey, 6 }, { id::islandMix, 50 }, { id::islandDecay, 2 } } },
        { "pad", "phase5/island_kalimba_key_sympathetic_pad", { { id::islandOn, 1 }, { id::islandModel, 2 }, { id::islandKey, 6 }, { id::islandExcite, 1 }, { id::islandMix, 70 }, { id::islandDecay, 3 } } },
    };
    examples.insert (examples.end(), islands.begin(), islands.end());

    for (const auto& e : examples)
        for (const auto& [name, input] : inputs)
            if (name == e.source)
            {
                const auto out = render (input, sampleRate, [&e] (SunwaveAudioProcessor& p)
                {
                    for (const auto& [pid, v] : e.params)
                        setParam (p, pid, v);
                });
                const auto file = juce::String (e.file) + ".wav";
                failures += writeWav (outDir.getChildFile (file), out, sampleRate) ? 0 : 1;
                std::cout << file << ": peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " dBFS\n";
            }

    // ---- Phase 6: the eight scenes on every source, and SEA alone ----
    for (size_t scene = 0; scene < presets::factoryScenes().size(); ++scene)
        for (const auto& [name, input] : inputs)
        {
            if (name != "pluck" && name != "chords" && ! name.startsWith ("user_"))
                continue;
            const auto out = render (input, sampleRate, [scene] (SunwaveAudioProcessor& p) { setParam (p, id::islandKey, 6); p.applyScene (static_cast<int> (scene) + 1); });
            const auto file = "phase6/scene" + juce::String (scene + 1) + "_" + juce::String (presets::factoryScenes()[scene].name).replaceCharacter (' ', '_').toLowerCase() + "_" + name + ".wav";
            failures += writeWav (outDir.getChildFile (file), out, sampleRate) ? 0 : 1;
            std::cout << file << ": peak " << juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())) << " dBFS\n";
        }
    {
        juce::AudioBuffer<float> nothing (2, static_cast<int> (24 * sampleRate));
        nothing.clear();
        const auto out = render (nothing, sampleRate, [] (SunwaveAudioProcessor& p) { setParam (p, id::seaOn, 1); setParam (p, id::seaLevel, -16); });
        failures += writeWav (outDir.getChildFile ("phase6/sea_alone.wav"), out, sampleRate) ? 0 : 1;
    }

    // ---- Phase 8: every factory preset on the source it is meant for ----
    {
        const char* const sources[] { "pluck", "keys", "pad", "lead", "chords", "pad" };   // one per category
        size_t category = 0;
        int number = 0;
        for (const auto& group : presets::factoryPresets())
        {
            for (const auto& preset : group.presets)
            {
                ++number;
                for (const auto& [name, input] : inputs)
                {
                    if (name != sources[category])
                        continue;
                    const auto out = render (input, sampleRate, [&preset] (SunwaveAudioProcessor& p)
                    {
                        setParam (p, id::islandKey, 6);
                        presets::apply (p.getState(), preset, p.getLocks());
                    });
                    const float peak = out.getMagnitude (0, out.getNumSamples());
                    const auto file = "phase8/" + juce::String (number).paddedLeft ('0', 2) + "_" + juce::String (preset.name).replaceCharacter (' ', '_').toLowerCase() + ".flac";
                    failures += writeWav (outDir.getChildFile (file), out, sampleRate) && peak > 0.01f && peak <= 1.0f ? 0 : 1;
                    std::cout << file << ": peak " << juce::Decibels::gainToDecibels (peak) << " dBFS\n";
                }
            }
            ++category;
        }
    }

    std::cout << (failures == 0 ? "renders OK" : "renders FAILED") << " -> " << outDir.getFullPathName() << "\n";
    return failures == 0 ? 0 : 1;
}
