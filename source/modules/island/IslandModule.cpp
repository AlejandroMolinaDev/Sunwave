#include "modules/island/IslandModule.h"

#include "midi/MidiState.h"

#include <algorithm>
#include <cmath>

namespace sunwave::island
{

namespace
{
    constexpr double pi = 3.14159265358979323846;

    float limit (float x) noexcept
    {
        const float a = std::abs (x);
        return a <= 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f), x);
    }
} // namespace

void IslandModule::prepare (const ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    pitch.prepare (sampleRate);
    for (auto* s : { &mix, &sympathetic, &drive })
        s->prepare (sampleRate, 0.030);
    for (auto& v : voices)
        v.gate.prepare (sampleRate, 0.004);
    fastAttack = 1.0 - std::exp (-1.0 / (0.001 * sampleRate));
    fastRelease = 1.0 - std::exp (-1.0 / (0.030 * sampleRate));
    recentLength = std::max (1, static_cast<int> (0.001 * sampleRate));
    slowCoeff = 1.0 - std::exp (-1.0 / (0.080 * sampleRate));
    reset();
}

void IslandModule::reset() noexcept
{
    pitch.reset();
    for (auto* s : { &mix, &sympathetic, &drive })
        s->snapTo (s->getTarget());
    for (auto& v : voices)
    {
        v.re.fill (0.0f);
        v.im.fill (0.0f);
        v.open = v.sounding = v.struck = false;
        v.gate.snapTo (0.0f);
        v.age = 0;
    }
    ages = 0;
    phase = 0;
    dirty = true;
    current = 0;
    detected = candidate = 0.0;
    unclear = 0;
    chord = false;
    unknown = true;
    recent.fill (0.0);
    recentPos = recentCount = 0;
    recentMax = 0.0;
    fast = slow = 0.0;
    sinceStrike = static_cast<int> (sampleRate);
    pendingStrike = 0;
    armed = true;
    strikePos = strikeLength = 0;
    replay = true;
    if (settings.tuning == Tuning::key)
        openChord();
}

void IslandModule::apply (const IslandSettings& s, bool snap) noexcept
{
    const bool retune = s.tuning != settings.tuning || s.key != settings.key || s.scale != settings.scale;
    dirty = dirty || s.model != settings.model || ! exactlyEqual (s.decaySeconds, settings.decaySeconds)
            || ! exactlyEqual (s.brightness, settings.brightness) || s.octave != settings.octave || ! exactlyEqual (s.spread, settings.spread);
    settings = s;
    auto set = [snap] (LinearSmoother& smoother, float v) { snap ? smoother.snapTo (v) : smoother.setTarget (v); };
    set (mix, s.mix);
    set (sympathetic, s.sympathetic ? 1.0f : s.sympatheticBlend);
    set (drive, 0.5f + 2.5f * s.sensitivity * s.sensitivity);
    tail.store (s.decaySeconds * 1.2 + 0.05, std::memory_order_relaxed);

    if (retune)
    {
        chord = false;
        if (settings.tuning == Tuning::midi)
        {
            openOnly (-1);
            voicesDirty = true;   // the keys already down
        }
        else if (detected > 0.0)
            play (detected);
        else if (settings.tuning == Tuning::key)
            openChord();
    }
}

/** Coefficients of one voice from its note and the model. State is kept: no click. */
void IslandModule::tune (Voice& v) noexcept
{
    const auto& shape = modelShapes[static_cast<size_t> (settings.model)];
    const double base = noteToHz (v.note + 12.0 * settings.octave);
    const double tilt = std::exp2 (2.4 * (settings.brightness - 0.5));        // per octave of partial
    const double damping = shape.upperDamping * std::exp2 (-2.0 * (settings.brightness - 0.5));
    // Brightness moves energy between partials, not the overall level.
    double plain = 0.0, tilted = 0.0;
    for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
    {
        if (base * shape.ratio[k] >= std::min (0.45 * sampleRate, 19000.0))
            continue;
        plain += shape.weight[k];
        tilted += shape.weight[k] * std::pow (tilt, std::log2 (shape.ratio[k]));
    }
    // (Not in full: a mallet excites the high partials less, and they die sooner.)
    const double balance = std::pow (plain / std::max (1.0e-9, tilted), 0.78);
    for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
    {
        const double hz = base * shape.ratio[k];
        const bool audible = hz < 0.45 * sampleRate && hz < 19000.0;
        const double seconds = std::max (0.02, settings.decaySeconds / (1.0 + damping * (shape.ratio[k] - 1.0)));
        const double r = std::exp (-6.907755 / (seconds * sampleRate));
        const double w = 2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate;
        v.cosine[k] = static_cast<float> (r * std::cos (w));
        v.sine[k] = static_cast<float> (r * std::sin (w));
        const double weight = audible ? shape.weight[k] * std::pow (tilt, std::log2 (shape.ratio[k])) * balance : 0.0;
        v.strikeGain[k] = static_cast<float> (0.6 * weight);
        // A resonator gains 1 / (2 (1 - r)) at its pitch: compensate most of it, so long decays ring
        // louder than short ones without running away.
        v.ringGain[k] = static_cast<float> (0.5 * weight * std::pow (1.0 - r, 0.85));
        const double side = settings.spread * ((k & 1) != 0 ? 0.8 : -0.35) * ((v.age & 1) != 0 ? 1.0 : -1.0);
        v.left[k] = static_cast<float> (std::sqrt (1.0 - side));
        v.right[k] = static_cast<float> (std::sqrt (1.0 + side));
    }
}

/** The quietest voice; ties go to the oldest. */
int IslandModule::allocate() noexcept
{
    int best = 0;
    double bestEnergy = 1.0e30;
    for (int i = 0; i < numVoices; ++i)
    {
        const auto& v = voices[static_cast<size_t> (i)];
        double energy = v.open ? 1.0e6 : 0.0;
        for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
            energy += static_cast<double> (v.re[k]) * v.re[k] + static_cast<double> (v.im[k]) * v.im[k];
        if (energy < bestEnergy || (exactlyEqual (energy, bestEnergy) && v.age < voices[static_cast<size_t> (best)].age))
        {
            best = i;
            bestEnergy = energy;
        }
    }
    voices[static_cast<size_t> (best)].age = ++ages;
    return best;
}

void IslandModule::openOnly (int index) noexcept
{
    for (int i = 0; i < numVoices; ++i)
    {
        auto& v = voices[static_cast<size_t> (i)];
        v.open = i == index;
        v.gate.setTarget (v.open ? 1.0f : 0.0f);
    }
}

/** Follow / Key: one voice on the note being played; the previous ones ring on. */
void IslandModule::play (double note) noexcept
{
    if (settings.tuning == Tuning::key)
        note = nearestInScale (note, settings.key, settings.scale);
    openOnly (-1);
    current = allocate();
    voices[static_cast<size_t> (current)].note = note;
    tune (voices[static_cast<size_t> (current)]);
    openOnly (current);
    chord = false;
}

/** Key with a polyphonic source: the notes that sum up the scale, around middle C. */
void IslandModule::openChord() noexcept
{
    const int root = 54 + ((settings.key - 54) % 12 + 12) % 12;
    for (size_t i = 0; i < voices.size(); ++i)
    {
        auto& v = voices[i];
        v.note = root + scaleChord[static_cast<size_t> (settings.scale)][i];
        v.age = ++ages;
        v.open = true;
        v.gate.setTarget (1.0f);
        tune (v);
    }
    chord = true;
}

void IslandModule::onPitch (double hz) noexcept
{
    if (hz < 0.0 || fast < 0.4 * slow)
        return;   // the note is ending: what it was tuned to keeps ringing
    if (exactlyEqual (hz, 0.0))
    {
        // About 60 ms without a clear pitch while something plays: chords. Back to the key.
        if (fast < 1.0e-3)
            unclear = 0;
        if (++unclear > 6 && fast > 1.0e-3 && (! chord || unknown) && settings.tuning != Tuning::midi)
        {
            detected = 0.0;
            openChord();
            if (unknown && ! settings.sympathetic && sinceStrike < static_cast<int> (0.12 * sampleRate))
                strike (strikeLevel);
            unknown = false;
        }
        return;
    }
    unclear = 0;
    const double note = hzToNote (hz);
    if (std::abs (note - detected) > 0.5 && std::abs (note - candidate) > 0.5)
    {
        candidate = note;
        return;
    }
    candidate = note;
    const double before = detected;
    detected = note;
    if (settings.tuning == Tuning::midi)
        return;

    auto& v = voices[static_cast<size_t> (current)];
    const double wanted = settings.tuning == Tuning::key ? nearestInScale (note, settings.key, settings.scale) : note;
    unknown = false;
    // In Key a note has to move clearly past the middle before the voice follows: no flutter.
    const bool moved = settings.tuning == Tuning::key ? std::abs (wanted - v.note) > 0.5 && std::abs (note - v.note) > std::abs (note - wanted) + 0.3
                                                      : std::abs (wanted - v.note) > 0.5;
    if (chord || before <= 0.0)
    {
        play (note);
        if (! settings.sympathetic && sinceStrike < static_cast<int> (0.1 * sampleRate))
            strike (strikeLevel);   // the attack that started this note, now that its pitch is known
    }
    else if (moved)
    {
        if (sinceStrike < static_cast<int> (0.1 * sampleRate))
        {
            v.note = wanted;        // just struck: correct its pitch
            tune (v);
        }
        else
        {
            play (note);            // legato: a new voice, struck softly
            if (! settings.sympathetic)
                strike (0.5f * strikeLevel);
        }
    }
    else if (settings.tuning == Tuning::follow)
    {
        v.note += 0.5 * (wanted - v.note);   // vibrato and slides
        tune (v);
    }
}

/** After a reset the keys that are down are recovered from the event history. */
void IslandModule::replayMidi (const MidiState& midi) noexcept
{
    nextEvent = midi.numEvents() > MidiState::historySize ? midi.numEvents() - MidiState::historySize : 0;
    down.fill (0);
    numDown = numHeld = 0;
    heldReleased = false;
    voicesDirty = true;
    replay = false;
}

/** Follows the keys (in every mode, so switching to MIDI finds the notes that are down). */
void IslandModule::readMidi (const MidiState& midi, std::int64_t now) noexcept
{
    if (midi.numEvents() - nextEvent > MidiState::historySize)
        replayMidi (midi);
    while (nextEvent != midi.numEvents() && midi.event (nextEvent).time <= now)
    {
        const auto& e = midi.event (nextEvent++);
        const int note = e.note;
        auto forget = [this] (int n)
        {
            const auto end = held.begin() + numHeld;
            if (const auto found = std::find (held.begin(), end, n); found != end)
            {
                std::rotate (found, found + 1, end);
                --numHeld;
            }
        };
        auto& count = down[static_cast<size_t> (note)];
        if (e.type == MidiState::Event::Type::noteOn)
        {
            if (count++ == 0)
                ++numDown;
            if (heldReleased)
                numHeld = 0;   // Hold: the first new note replaces the held chord
            heldReleased = false;
            forget (note);
            if (numHeld == maxHeld)
                forget (held[0]);
            held[static_cast<size_t> (numHeld++)] = note;
        }
        else if (e.type == MidiState::Event::Type::allOff)
        {
            down.fill (0);
            numDown = 0;
            heldReleased = true;
        }
        else if (count > 0 && --count == 0)
        {
            --numDown;
            heldReleased = numDown == 0;
            if (! settings.hold)
                forget (note);
        }
        voicesDirty = true;
    }
    if (! settings.hold && heldReleased && numHeld > 0)
    {
        numHeld = 0;           // Hold was switched off, or everything was released at once
        voicesDirty = true;
    }
    if (voicesDirty && settings.tuning == Tuning::midi)
        assignHeldNotes();
}

/** Voices already on a sounding note stay, the others close, new notes take the quietest ones. */
void IslandModule::assignHeldNotes() noexcept
{
    voicesDirty = false;
    chord = false;
    const int first = std::max (0, numHeld - numVoices);
    std::array<bool, numVoices> covered {};
    for (auto& v : voices)
    {
        v.open = false;
        for (int h = first; h < numHeld; ++h)
            if (! covered[static_cast<size_t> (h - first)] && v.age > 0 && exactlyEqual (v.note, static_cast<double> (held[static_cast<size_t> (h)])))
            {
                covered[static_cast<size_t> (h - first)] = v.open = true;
                break;
            }
    }
    for (int h = first; h < numHeld; ++h)
        if (! covered[static_cast<size_t> (h - first)])
        {
            auto& v = voices[static_cast<size_t> (allocate())];
            v.note = held[static_cast<size_t> (h)];
            v.open = true;
            tune (v);
        }
    for (auto& v : voices)
        v.gate.setTarget (v.open ? 1.0f : 0.0f);
}

void IslandModule::strike (float level) noexcept
{
    const auto& shape = modelShapes[static_cast<size_t> (settings.model)];
    strikeLevel = level;
    strikePos = 0;
    double highest = 0.0;
    for (auto& v : voices)
    {
        v.struck = v.open;   // latched: the mallet hits these at full strength even while gates move
        if (v.open)
            highest = std::max (highest, noteToHz (v.note + 12.0 * settings.octave));
    }
    // A mallet softer than the note's period would not move it: high notes get a harder one.
    const double seconds = std::min (shape.strikeMs * 0.001 * std::exp2 (1.0 - 2.0 * settings.brightness), 0.7 / std::max (highest, 50.0));
    strikeLength = std::max (4, static_cast<int> (seconds * sampleRate));
}

void IslandModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int chans = std::min (io.numChannels, 2);
    const std::int64_t start = ctx.midi.chunkStart() - ctx.inputDelay;
    // Rise of the envelope that counts as an attack: x1.8 at 0 %, x1.35 at 50 %, x1.12 at 100 %.
    const double threshold = 1.12 + 0.68 * std::pow (1.0 - settings.sensitivity, 1.55);
    if (replay)
        replayMidi (ctx.midi);
    const int refractory = static_cast<int> (0.045 * sampleRate), settle = static_cast<int> (0.0015 * sampleRate);

    for (int i = 0; i < io.numSamples; ++i)
    {
        if (phase == 0 && dirty)
        {
            for (auto& v : voices)
                tune (v);
            dirty = false;
        }
        phase = (phase + 1) % interval;

        float in = 0.0f;
        for (int c = 0; c < chans; ++c)
            in += io.channel (c)[i] / static_cast<float> (chans);

        if (nextEvent != ctx.midi.numEvents() || voicesDirty || (heldReleased && numHeld > 0 && ! settings.hold))
            readMidi (ctx.midi, start + i);
        if (pitch.push (in))
            onPitch (pitch.frequency());

        // --- attacks
        const double level = std::abs (in);
        fast += (level > fast ? fastAttack : fastRelease) * (level - fast);
        slow += slowCoeff * (fast - slow);
        // Attacks are judged against the highest the envelope was 8 to 30 ms ago. Against an average,
        // repeated notes over their own tails were missed; against a single earlier value, the
        // beating of a held chord counted as attacks.
        const double before = recentMax;
        if (++recentCount >= recentLength)
        {
            recentCount = 0;
            recent[static_cast<size_t> (recentPos)] = fast;
            recentPos = (recentPos + 1) % history;
            recentMax = 0.0;
            for (int k = nearest; k <= history; ++k)
                recentMax = std::max (recentMax, recent[static_cast<size_t> ((recentPos - k + history) % history)]);
        }
        ++sinceStrike;
        if (armed && fast > threshold * before + 0.002 && sinceStrike > refractory)
        {
            armed = false;
            sinceStrike = 0;
            pendingStrike = settle;   // let the attack reach its level first
            peak = 0.0f;
        }
        else if (! armed && fast < 1.05 * before)
        {
            armed = true;
        }
        if (pendingStrike > 0)
        {
            peak = std::max (peak, static_cast<float> (level));
            if (--pendingStrike == 0)
            {
                strikeLevel = std::min (1.0f, peak * (0.6f + 1.2f * settings.sensitivity));
                // Before anything has been recognised, wait (once) for the pitch or the chord.
                if (! (unknown && settings.tuning != Tuning::midi))
                    strike (strikeLevel);
            }
        }

        // --- excitation: a raised-cosine mallet, and the soft-limited signal
        const float ring = sympathetic.next();
        float mallet = 0.0f;
        if (strikePos < strikeLength)
        {
            mallet = (1.0f - ring) * strikeLevel * static_cast<float> ((1.0 - std::cos (2.0 * pi * (strikePos + 0.5) / strikeLength)) / strikeLength);
            ++strikePos;
        }
        const float feed = ctx.feed != nullptr ? ctx.feed[i] : 1.0f;
        mallet *= feed;
        const float push = drive.next() * in * feed;
        const float bow = ring > 0.0f ? ring * std::tanh (push) : 0.0f;

        float left = 0.0f, right = 0.0f;
        for (auto& v : voices)
        {
            const float gate = v.gate.next();
            const float a = v.struck ? mallet : 0.0f, b = gate * bow;
            if (! exactlyEqual (a, 0.0f) || ! exactlyEqual (b, 0.0f))
                v.sounding = true;
            else if (! v.sounding)
                continue;
            float l[numModes], r[numModes];
            for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
            {
                const float re = v.cosine[k] * v.re[k] - v.sine[k] * v.im[k] + a * v.strikeGain[k] + b * v.ringGain[k];
                const float im = v.sine[k] * v.re[k] + v.cosine[k] * v.im[k];
                v.re[k] = re;
                v.im[k] = im;
                l[k] = im * v.left[k];
                r[k] = im * v.right[k];
            }
            for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
            {
                left += l[k];
                right += r[k];
            }
            if (phase == 0)
            {
                float energy = 0.0f;
                for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
                    energy += v.re[k] * v.re[k] + v.im[k] * v.im[k];
                if (energy < 1.0e-14f)
                {
                    v.re.fill (0.0f);
                    v.im.fill (0.0f);
                    v.sounding = false;
                }
            }
        }

        const float m = mix.next() * (ctx.level != nullptr ? ctx.level[i] : 1.0f);
        if (chans > 1)
        {
            io.channel (0)[i] += m * limit (left);
            io.channel (1)[i] += m * limit (right);
        }
        else if (chans == 1)
        {
            io.channel (0)[i] += m * limit (0.5f * (left + right));
        }
    }
    for (size_t v = 0; v < voices.size(); ++v)
        uiNote[v].store (voices[v].open ? static_cast<int> (std::lround (voices[v].note)) + 12 * settings.octave : -1, std::memory_order_relaxed);
}

} // namespace sunwave::island
