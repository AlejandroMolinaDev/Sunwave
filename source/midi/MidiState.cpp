#include "midi/MidiState.h"

#include <juce_audio_basics/juce_audio_basics.h>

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
    held.fill (0);
    heldCount = 0;
}

void MidiState::process (const juce::MidiBuffer& midi) noexcept
{
    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
            noteOn (msg.getNoteNumber(), msg.getVelocity(), msg.getChannel());
        else if (msg.isNoteOff())
            noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            allNotesOff();
    }
}

} // namespace sunwave
