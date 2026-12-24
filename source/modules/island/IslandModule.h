#pragma once

#include "core/Module.h"
#include "core/Smoothing.h"
#include "modules/island/PitchTracker.h"
#include "modules/island/Tuning.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace sunwave::island
{

struct IslandSettings
{
    Model model = Model::steel;
    Tuning tuning = Tuning::key;
    int key = 9, scale = 1;
    bool hold = false;
    bool sympathetic = false;
    float sympatheticBlend = 0.0f;   // added to Strike by the Pad profile
    float sensitivity = 0.5f;   // 0 .. 1, how easily an attack strikes
    double decaySeconds = 1.0;  // RT60 of the lowest partial
    double brightness = 0.5;    // 0 .. 1
    int octave = 0;             // -1, 0, +1
    float spread = 0.5f;        // 0 .. 1
    float mix = 0.35f;          // level of the resonators; the direct signal is never touched
};

/**
 * ISLAND: four voices of eight modal resonators, tuned by the detected pitch (Follow), by a key
 * and scale (Key) or by MIDI notes, and excited by the attacks of the source (Strike) or by the
 * signal itself (Sympathetic). Additive, so the resonances ring out when it is switched off.
 *
 * A strike sounds at once, tuned to the last known pitch, and is corrected as soon as the
 * detector recognises the new note (about 40 ms): waiting for it would be heard as an echo.
 */
class IslandModule final : public Module
{
public:
    static constexpr int numVoices = 4;

    void prepare (const ProcessSpec& spec) override;
    void reset() noexcept override;
    void process (const AudioView& io, const ProcessContext& ctx) noexcept override;
    [[nodiscard]] bool hasTail() const noexcept override { return true; }
    [[nodiscard]] double tailSeconds() const noexcept override { return tail.load (std::memory_order_relaxed); }

    void setSettings (const IslandSettings& s) noexcept { apply (s, false); }
    void snapSettings (const IslandSettings& s) noexcept { apply (s, true); }

    /** Notes the voices are tuned to (-1 = idle), for the UI and tests. */
    [[nodiscard]] int voiceNote (int voice) const noexcept { return uiNote[static_cast<size_t> (voice)].load (std::memory_order_relaxed); }

private:
    static constexpr int interval = 32;   // samples between coefficient updates (absolute positions)

    struct Voice
    {
        double note = 60.0;                 // fractional: Follow keeps the exact pitch
        bool open = false;                  // receives excitation
        std::uint32_t age = 0;
        LinearSmoother gate;                // for the signal; the mallet hits `struck` voices ungated
        bool struck = false;
        bool sounding = false;
        alignas (16) std::array<float, numModes> re {}, im {}, cosine {}, sine {};
        alignas (16) std::array<float, numModes> strikeGain {}, ringGain {}, left {}, right {};
    };

    void apply (const IslandSettings& s, bool snap) noexcept;
    void tune (Voice& v) noexcept;
    int allocate() noexcept;
    void play (double note) noexcept;
    void openOnly (int index) noexcept;
    void openChord() noexcept;
    void onPitch (double hz) noexcept;
    void readMidi (const MidiState& midi, std::int64_t now) noexcept;
    void assignHeldNotes() noexcept;
    void replayMidi (const MidiState& midi) noexcept;
    void strike (float level) noexcept;

    std::array<Voice, numVoices> voices;
    IslandSettings settings;
    PitchTracker pitch;
    LinearSmoother mix, sympathetic, drive;
    double sampleRate = 48000.0;
    std::uint32_t ages = 0;
    int phase = 0;
    bool dirty = true, replay = true;

    // What the voices follow in Follow and Key.
    int current = 0;             // voice of the note being played
    double detected = 0.0;       // last clear pitch (fractional note), 0 = none
    double candidate = 0.0;      // a different pitch heard once: it counts when it is confirmed
    int unclear = 0;             // consecutive estimates without a clear pitch
    bool chord = false;
    bool unknown = true;         // nothing heard yet: neither a pitch nor a chord

    // Attack detector and mallet.
    static constexpr int nearest = 8, history = 30;   // ms
    std::array<double, history> recent {};   // `fast` once per ms
    int recentPos = 0, recentCount = 0, recentLength = 48;
    double recentMax = 0.0;                  // its maximum between 8 and 30 ms ago
    double fast = 0.0, slow = 0.0, fastAttack = 0.0, fastRelease = 0.0, slowCoeff = 0.0;
    int sinceStrike = 0, pendingStrike = 0;
    bool armed = true;
    float peak = 0.0f, strikeLevel = 0.0f;
    int strikePos = 0, strikeLength = 0;

    // MIDI notes in the order they were pressed (newest last; the last four sound), and the keys
    // that are down according to the events read so far.
    static constexpr int maxHeld = 32;
    std::array<int, maxHeld> held {};
    int numHeld = 0;
    std::array<std::uint8_t, 128> down {};
    int numDown = 0;
    std::uint32_t nextEvent = 0;
    bool heldReleased = false, voicesDirty = false;

    std::atomic<double> tail { 0.0 };
    std::array<std::atomic<int>, numVoices> uiNote;
};

} // namespace sunwave::island
