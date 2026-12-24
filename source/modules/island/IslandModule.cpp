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
        v.open = v.sounding = false;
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
    fast = slow = 0.0;
    sinceStrike = static_cast<int> (sampleRate);
    pendingStrike = 0;
    armed = true;
    strikePos = strikeLength = 0;
    numHeld = 0;
    heldReleased = false;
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
    set (sympathetic, s.sympathetic ? 1.0f : 0.0f);
    set (drive, 0.5f + 2.5f * s.sensitivity * s.sensitivity);
    tail.store (s.decaySeconds * 1.2 + 0.05, std::memory_order_relaxed);

    if (retune)
    {
        chord = false;
        if (settings.tuning == Tuning::midi)
            openOnly (-1);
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
    const double tilt = std::exp2 (3.0 * (settings.brightness - 0.5));        // per octave of partial
    const double damping = shape.upperDamping * std::exp2 (-2.0 * (settings.brightness - 0.5));
    for (size_t k = 0; k < static_cast<size_t> (numModes); ++k)
    {
        const double hz = base * shape.ratio[k];
        const bool audible = hz < 0.45 * sampleRate && hz < 19000.0;
        const double seconds = std::max (0.02, settings.decaySeconds / (1.0 + damping * (shape.ratio[k] - 1.0)));
        const double r = std::exp (-6.907755 / (seconds * sampleRate));
        const double w = 2.0 * pi * std::min (hz, 0.45 * sampleRate) / sampleRate;
        v.cosine[k] = static_cast<float> (r * std::cos (w));
        v.sine[k] = static_cast<float> (r * std::sin (w));
        const double weight = audible ? shape.weight[k] * std::pow (tilt, std::log2 (shape.ratio[k])) : 0.0;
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
        if (++unclear > 6 && fast > 1.0e-3 && ! chord && settings.tuning != Tuning::midi)
        {
            detected = 0.0;
            openChord();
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
    if (chord || before <= 0.0)
    {
        play (note);
        if (! settings.sympathetic && sinceStrike < static_cast<int> (0.1 * sampleRate))
            strike (strikeLevel);   // the attack that started this note, now that its pitch is known
    }
    else if (std::abs (wanted - v.note) > 0.5)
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

void IslandModule::onMidi (const MidiState& midi, std::int64_t now) noexcept
{
    if (midi.numEvents() - nextEvent > MidiState::historySize)
        nextEvent = midi.numEvents() - MidiState::historySize;
    bool changed = false;
    while (nextEvent != midi.numEvents() && midi.event (nextEvent).time <= now)
    {
        const auto& e = midi.event (nextEvent++);
        auto* end = held.begin() + numHeld;
        auto* found = std::find (held.begin(), end, static_cast<int> (e.note));
        if (e.type == MidiState::Event::Type::noteOn)
        {
            if (heldReleased)
                numHeld = 0;   // Hold: the first new note replaces the held chord
            heldReleased = false;
            end = held.begin() + numHeld;
            found = std::find (held.begin(), end, static_cast<int> (e.note));
            if (found != end)
                std::rotate (found, found + 1, end);
            else if (numHeld < numVoices)
                held[static_cast<size_t> (numHeld++)] = e.note;
            else
            {
                std::rotate (held.begin(), held.begin() + 1, held.end());
                held.back() = e.note;
            }
            changed = true;
        }
        else if (settings.hold)
        {
            heldReleased = midi.numHeld() == 0;
        }
        else
        {
            if (e.type == MidiState::Event::Type::allOff)
                numHeld = 0;
            else if (found != end)
            {
                std::rotate (found, found + 1, end);
                --numHeld;
            }
            changed = true;
        }
    }
    if (settings.tuning != Tuning::midi || (! changed && ! chord))
        return;

    // Keep voices already on a held note, release the others, give new notes the quietest ones.
    chord = false;
    std::array<bool, numVoices> covered {};
    for (auto& v : voices)
    {
        v.open = false;
        for (int h = 0; h < numHeld; ++h)
            if (! covered[static_cast<size_t> (h)] && v.age > 0 && exactlyEqual (v.note, static_cast<double> (held[static_cast<size_t> (h)])))
            {
                covered[static_cast<size_t> (h)] = v.open = true;
                break;
            }
    }
    for (int h = 0; h < numHeld; ++h)
        if (! covered[static_cast<size_t> (h)])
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
    strikeLength = std::max (4, static_cast<int> (shape.strikeMs * 0.001 * sampleRate * std::exp2 (1.0 - 2.0 * settings.brightness)));
}

void IslandModule::process (const AudioView& io, const ProcessContext& ctx) noexcept
{
    const int chans = std::min (io.numChannels, 2);
    const std::int64_t start = ctx.midi.chunkStart() - ctx.inputDelay;
    const double threshold = 4.0 - 2.7 * settings.sensitivity;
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

        if (nextEvent != ctx.midi.numEvents() || (chord && settings.tuning == Tuning::midi))
            onMidi (ctx.midi, start + i);
        if (pitch.push (in))
            onPitch (pitch.frequency());

        // --- attacks
        const double level = std::abs (in);
        fast += (level > fast ? fastAttack : fastRelease) * (level - fast);
        slow += slowCoeff * (fast - slow);
        ++sinceStrike;
        if (armed && fast > threshold * slow + 0.002 && sinceStrike > refractory)
        {
            armed = false;
            sinceStrike = 0;
            pendingStrike = settle;   // let the attack reach its level first
            peak = 0.0f;
        }
        else if (! armed && fast < 1.15 * slow)
        {
            armed = true;
        }
        if (pendingStrike > 0)
        {
            peak = std::max (peak, static_cast<float> (level));
            if (--pendingStrike == 0)
                strike (std::min (1.0f, peak * (0.6f + 1.2f * settings.sensitivity)));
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
            const float a = gate * mallet, b = gate * bow;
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
