#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace juce { class MidiBuffer; }

namespace sunwave
{

/**
 * Audio-thread-only view of the incoming MIDI notes (used by ISLAND in MIDI mode).
 * No allocation, no locks. Notes are tracked per note number across all channels.
 */
class MidiState
{
public:
    static constexpr int numNotes = 128;

    void reset() noexcept;

    /** Consumes the block's MIDI events. */
    void process (const juce::MidiBuffer& midi) noexcept;

    /** Consumes only the events with sample position in [startSample, endSample). */
    void process (const juce::MidiBuffer& midi, int startSample, int endSample) noexcept;

    void noteOn (int note, int velocity, int channel) noexcept;
    void noteOff (int note) noexcept;
    void allNotesOff() noexcept;

    [[nodiscard]] bool isHeld (int note) const noexcept { return note >= 0 && note < numNotes && held[static_cast<std::size_t> (note)] > 0; }
    [[nodiscard]] int numHeld() const noexcept { return heldCount; }
    [[nodiscard]] int lastNote() const noexcept { return lastNoteNumber; }        // -1 if none yet
    [[nodiscard]] int lastVelocity() const noexcept { return lastNoteVelocity; }  // 1..127
    [[nodiscard]] int lastChannel() const noexcept { return lastNoteChannel; }    // 1..16
    [[nodiscard]] std::uint32_t noteOnCount() const noexcept { return noteOns; }  // increments on every note-on

private:
    std::array<std::uint8_t, numNotes> held {};  // per-note reference count (overlapping channels)
    int heldCount = 0;
    int lastNoteNumber = -1, lastNoteVelocity = 0, lastNoteChannel = 0;
    std::uint32_t noteOns = 0;
};

} // namespace sunwave
