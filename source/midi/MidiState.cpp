#include "midi/MidiState.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <limits>

namespace sunwave
{

void MidiState::reset() noexcept
{
    allNotesOff();
    lastNoteNumber = -1;
    lastNoteVelocity = 0;
    lastNoteChannel = 0;
    noteOns = 0;
}

void MidiState::noteOn (int note, int velocity, int channel) noexcept
{
    if (note < 0 || note >= numNotes)
        return;

    auto& count = held[static_cast<std::size_t> (note)];
    if (count == 0)
        ++heldCount;
    if (count < 255)
        ++count;

    lastNoteNumber = note;
    lastNoteVelocity = velocity;
    lastNoteChannel = channel;
    ++noteOns;
}

void MidiState::noteOff (int note) noexcept
{
    if (note < 0 || note >= numNotes)
        return;

    auto& count = held[static_cast<std::size_t> (note)];
    if (count > 0 && --count == 0)
        --heldCount;
}

void MidiState::allNotesOff() noexcept
{
    record (Event::Type::allOff, 0, clock);
    held.fill (0);
    heldCount = 0;
}

void MidiState::process (const juce::MidiBuffer& midi) noexcept
{
    process (midi, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
}

void MidiState::process (const juce::MidiBuffer& midi, int startSample, int endSample) noexcept
{
    const bool bounded = startSample > std::numeric_limits<int>::min();
    clock = nextClock;
    nextClock += bounded ? endSample - startSample : 0;
    const std::int64_t start = clock;

    for (auto it = midi.findNextSamplePosition (startSample); it != midi.cend(); ++it)
    {
        const auto metadata = *it;
        if (metadata.samplePosition >= endSample)
            break;
        const auto msg = metadata.getMessage();
        const std::int64_t time = clock + (bounded ? metadata.samplePosition - startSample : 0);
        if (msg.isNoteOn())
        {
            noteOn (msg.getNoteNumber(), msg.getVelocity(), msg.getChannel());
            record (Event::Type::noteOn, msg.getNoteNumber(), time);
        }
        else if (msg.isNoteOff())
        {
            noteOff (msg.getNoteNumber());
            record (Event::Type::noteOff, msg.getNoteNumber(), time);
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            clock = time;   // the event carries its own time
            allNotesOff();
            clock = start;
        }
    }
}

} // namespace sunwave
