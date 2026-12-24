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

    /** One note event with its time on the input's sample clock. */
    struct Event
    {
        enum class Type : std::uint8_t { noteOn, noteOff, allOff };
        std::int64_t time = 0;
        Type type = Type::noteOn;
        std::uint8_t note = 0;
    };

    /** Sample clock at the start of the chunk being processed. */
    [[nodiscard]] std::int64_t chunkStart() const noexcept { return clock; }
    /** Total events ever received; event(i) is valid for the last `historySize` of them. */
    [[nodiscard]] std::uint32_t numEvents() const noexcept { return eventCount; }
    [[nodiscard]] const Event& event (std::uint32_t index) const noexcept { return history[index % historySize]; }
    static constexpr std::uint32_t historySize = 256;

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

    void record (Event::Type type, int note, std::int64_t time) noexcept
    {
        history[eventCount++ % historySize] = { time, type, static_cast<std::uint8_t> (note) };
    }
    std::array<Event, historySize> history {};
    std::uint32_t eventCount = 0;
    std::int64_t clock = 0, nextClock = 0;
};

} // namespace sunwave
