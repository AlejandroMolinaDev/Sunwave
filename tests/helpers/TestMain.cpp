// Custom Catch2 main: JUCE needs its message manager for AudioProcessorValueTreeState
// (timers) and for the editor smoke test.
#include <catch2/catch_session.hpp>
#include <juce_events/juce_events.h>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    return Catch::Session().run (argc, argv);
}
