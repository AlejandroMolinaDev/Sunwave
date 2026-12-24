// Presets: the 48 factory sounds, user files, favourites, A/B, search, locks; MIDI Learn.
#include "helpers/Analysis.h"
#include "helpers/SignalGen.h"
#include "helpers/TestHost.h"
#include "params/ParamIDs.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>

using namespace sunwave;
using namespace sunwave::test;
using Catch::Matchers::WithinAbs;
namespace id = sunwave::params::id;

namespace
{
    /** A manager whose files live in a temporary folder. */
    struct Rig
    {
        TestHost host;
        juce::File folder = juce::File::createTempFile ("sunwave");
        presets::PresetManager manager { host.proc->getState(), host.proc->getLocks(), folder.getChildFile ("Presets"), folder.getChildFile ("Settings") };
        ~Rig() { folder.deleteRecursively(); }
        float value (const char* pid) { return host.proc->getState().getRawParameterValue (pid)->load(); }
    };
} // namespace

TEST_CASE ("Factory presets: 48, unique, described, inside range and clean to render", "[presets]")
{
    const auto& categories = presets::factoryPresets();
    REQUIRE (categories.size() == 6);
    std::set<std::string> names;
    TestHost host;
    const auto& signals = standardInputs (48000.0);
    for (const auto& c : categories)
    {
        CHECK (c.presets.size() == 8);
        for (const auto& p : c.presets)
        {
            CAPTURE (c.name, p.name);
            CHECK (names.insert (p.name).second);
            const juce::String description (juce::CharPointer_UTF8 (p.description));
            CHECK (description.length() > 20);
            CHECK (description.length() < 90);
            CHECK (juce::CharPointer_UTF8::isValidString (p.description, static_cast<int> (std::strlen (p.description))));
            std::set<std::string> seen;
            for (const auto& [pid, v] : p.values)
            {
                CAPTURE (pid, v);
                auto* param = host.proc->getState().getParameter (pid);
                REQUIRE (param != nullptr);
                CHECK (seen.insert (pid).second);
                CHECK_FALSE (presets::belongsToSong (pid));
                CHECK_THAT (param->convertFrom0to1 (param->convertTo0to1 (v)), WithinAbs (v, 0.02 + 1.0e-3 * std::abs (v)));
            }

            // Renders: finite, under the limiter's ceiling, audible, and not absurdly loud or quiet.
            TestHost h;
            presets::apply (h.proc->getState(), p, h.proc->getLocks());
            h.prepare (48000.0, 512);
            const auto& s = signals[1].signal;   // keys
            juce::AudioBuffer<float> in (2, 96000);
            in.copyFrom (0, 0, s.left.data(), 96000);
            in.copyFrom (1, 0, s.right.data(), 96000);
            auto y = in;
            h.process (y);
            const float peak = y.getMagnitude (0, 96000);
            CHECK (std::isfinite (peak));
            CHECK (peak <= 0.9661f);   // -0.3 dBFS
            const double change = toDb (rms (y.getReadPointer (0) + 24000, 72000) / rms (in.getReadPointer (0) + 24000, 72000));
            CAPTURE (change);
            CHECK (change > -9.0);
            CHECK (change < 9.0);
        }
    }
    CHECK (names.size() == 48);
}

TEST_CASE ("User presets: save, reload, import, export, delete; files cannot break the state", "[presets]")
{
    Rig r;
    r.host.setParam (id::echoOn, 1.0f);
    r.host.setParam (id::echoFeedback, 63.0f);
    r.host.setParam (id::inputGain, 5.0f);
    CHECK (r.manager.save ("").failed());
    CHECK (r.manager.save ("Lagoon Pad").failed());     // a factory name
    REQUIRE (r.manager.save ("Mi Playa").wasOk());
    CHECK (r.manager.currentName() == "Mi Playa");
    const auto mine = r.manager.find ("User", "playa");
    REQUIRE (mine.size() == 1);

    r.host.setParam (id::echoFeedback, 10.0f);
    r.host.setParam (id::inputGain, -2.0f);
    REQUIRE (r.manager.load (mine[0]));
    CHECK_THAT (r.value (id::echoFeedback), WithinAbs (63.0, 0.05));
    CHECK_THAT (r.value (id::inputGain), WithinAbs (-2.0, 0.01));   // gains belong to the song

    const auto exported = r.folder.getChildFile ("Copia.sunwave");
    REQUIRE (r.manager.exportTo (exported).wasOk());
    r.host.setParam (id::echoFeedback, 20.0f);
    REQUIRE (r.manager.importFile (exported).wasOk());
    CHECK_THAT (r.value (id::echoFeedback), WithinAbs (63.0, 0.05));
    CHECK (r.manager.find ("User", "").size() == 2);
    REQUIRE (r.manager.importFile (exported).wasOk());               // same name again: nothing is replaced
    CHECK (r.manager.find ("User", "").size() == 3);

    // Hostile or broken files.
    const auto bad = r.folder.getChildFile ("bad.sunwave");
    for (const char* text : { "", "not xml", "<Other/>", "<SunwavePreset version=\"99\"/>" })
    {
        bad.replaceWithText (text);
        CHECK (r.manager.importFile (bad).failed());
    }
    bad.replaceWithText ("<SunwavePreset version=\"1\"><PARAM id=\"echo_feedback\" value=\"1e30\"/><PARAM id=\"nope\" value=\"1\"/><PARAM id=\"echo_tone\" value=\"nan\"/></SunwavePreset>");
    CHECK (r.manager.importFile (bad).wasOk());
    CHECK_THAT (r.value (id::echoFeedback), WithinAbs (95.0, 0.05));
    CHECK (std::isfinite (r.value (id::echoTone)));
}

TEST_CASE ("Preset browser: search, favourites, previous and next, A/B, locks", "[presets]")
{
    Rig r;
    CHECK (r.manager.find ("All", "").size() == 48);
    CHECK (r.manager.find ("Pads", "").size() == 8);
    CHECK (r.manager.find ("All", "cueva marina").size() == 1);   // every word, in names and descriptions
    CHECK (r.manager.find ("All", "zzz").empty());
    r.manager.settings().setFavourite ("Lagoon Pad", true);
    CHECK (r.manager.find ("Favourites", "").size() == 1);
    presets::GlobalSettings again (r.folder.getChildFile ("Settings"));
    CHECK (again.isFavourite ("Lagoon Pad"));                      // survives in the file
    again.setTheme ("Night Swim");
    r.manager.settings().setFavourite ("Lagoon Pad", false);       // does not lose what another instance wrote
    CHECK (r.manager.settings().theme() == "Night Swim");

    r.manager.step (1);
    CHECK (r.manager.currentName() == "Salt Air Pluck");
    r.manager.step (-1);
    CHECK (r.manager.current() == 47);
    CHECK (r.manager.currentDescription().isNotEmpty());

    r.manager.load (0);
    const float decayA = r.value (id::shoreDecay);
    r.manager.toggleAB();                                          // B starts as a copy
    CHECK (r.manager.isB());
    CHECK (r.value (id::shoreDecay) == decayA);
    r.manager.load (21);
    const float decayB = r.value (id::shoreDecay);
    CHECK (decayA != decayB);
    r.manager.toggleAB();
    CHECK_THAT (r.value (id::shoreDecay), WithinAbs (decayA, 0.011));
    CHECK (r.manager.currentName() == "Salt Air Pluck");
    r.manager.toggleAB();
    CHECK_THAT (r.value (id::shoreDecay), WithinAbs (decayB, 0.011));

    // A scene and a preset never claim the same sound.
    auto& own = r.host.proc->getPresets();
    r.host.proc->applyScene (3);
    CHECK (own.currentName() == "Cabana Night");
    own.load (5);
    CHECK (r.value (id::scene) == 0.0f);
    const float feedback = r.value (id::echoFeedback);
    r.host.proc->applyPendingScene();
    CHECK (r.value (id::echoFeedback) == feedback);

    r.host.setParam (id::mix, 40.0f);
    r.host.proc->getLocks().set (id::mix, true);
    r.manager.step (1);
    CHECK_THAT (r.value (id::mix), WithinAbs (40.0, 0.05));
}

TEST_CASE ("MIDI Learn: the next controller moves the parameter, and the project remembers it", "[presets][midi][state]")
{
    TestHost host;
    host.proc->startMidiLearn (id::summer);
    CHECK (host.proc->isLearning (id::summer));
    auto send = [&host] (TestHost& h, int cc, int value)
    {
        juce::ignoreUnused (host);
        juce::AudioBuffer<float> b (2, 64);
        b.clear();
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (1, cc, value), 10);
        h.proc->processBlock (b, m);
        h.proc->applyPendingChanges();
    };
    auto summer = [] (TestHost& h) { return h.proc->getState().getRawParameterValue (id::summer)->load(); };
    send (host, 21, 64);
    CHECK_FALSE (host.proc->isLearning (id::summer));
    CHECK (host.proc->controllerFor (id::summer) == 21);
    CHECK_THAT (summer (host), WithinAbs (50.4, 0.2));
    send (host, 22, 0);
    CHECK_THAT (summer (host), WithinAbs (50.4, 0.2));

    juce::MemoryBlock state;
    host.proc->getStateInformation (state);
    TestHost other;
    other.proc->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    send (other, 21, 127);
    CHECK_THAT (summer (other), WithinAbs (100.0, 0.01));
    other.proc->clearMidiLearn (id::summer);
    send (other, 21, 0);
    CHECK_THAT (summer (other), WithinAbs (100.0, 0.01));
}
