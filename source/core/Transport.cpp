#include "core/Transport.h"

#include "core/MathUtils.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cmath>

namespace sunwave
{

HostTimeInfo HostTimeInfo::fromPlayHead (juce::AudioPlayHead* playHead) noexcept
{
    HostTimeInfo info;
    if (playHead == nullptr)
        return info;

    const auto pos = playHead->getPosition();
    if (! pos.hasValue())
        return info;

    if (const auto bpm = pos->getBpm())
        info.bpm = *bpm;
    if (const auto ppq = pos->getPpqPosition())
        info.ppq = *ppq;
    if (const auto bar = pos->getPpqPositionOfLastBarStart())
        info.barStartPpq = *bar;
    if (const auto sig = pos->getTimeSignature())
    {
        info.timeSigNumerator = sig->numerator;
        info.timeSigDenominator = sig->denominator;
    }
    info.isPlaying = pos->getIsPlaying();
    info.isLooping = pos->getIsLooping();
    if (const auto loop = pos->getLoopPoints())
    {
        info.loopStartPpq = loop->ppqStart;
        info.loopEndPpq = loop->ppqEnd;
    }
    return info;
}

double TransportState::ppqAt (int index) const noexcept
{
    const int i = sampleOffset + index;
    if (i < -newLineAgo)
        return oldLinePpq + static_cast<double> (i) * oldLinePpqPerSample;

    double p = ppqStart + static_cast<double> (i) * ppqPerSample;
    if (looping && ppqStart < loopEndPpq && p >= loopEndPpq)
    {
        const double len = loopEndPpq - loopStartPpq;
        p = loopStartPpq + std::fmod (p - loopEndPpq, len);
    }
    return p;
}

TransportState TransportState::atOffset (int offset) const noexcept
{
    TransportState s = *this;
    s.sampleOffset += offset;
    // A later sub-block of the same host block never starts with a discontinuity. Delayed audio
    // (negative offset, D-026) keeps the flag, but the jump reaches it `-offset` samples later:
    // ppqAt() gives the exact position on both sides of it (D-028).
    s.jumped = offset < 0 ? jumped : false;

    const double p = s.ppqAt (0);
    const double bpb = beatsPerBar();
    if (p < barStartPpq || p >= barStartPpq + bpb)
    {
        // Crossed one or more bar lines: step on the current bar grid (works backwards too, and
        // across time-signature changes, unlike an absolute grid). A forward wrap at the loop end
        // restarts the grid from 0.
        const bool loopWrap = offset > 0 && p < barStartPpq;
        s.barStartPpq = loopWrap ? std::floor (p / bpb + 1.0e-9) * bpb
                                 : barStartPpq + std::floor ((p - barStartPpq) / bpb + 1.0e-9) * bpb;
    }
    return s;
}

void TransportTracker::prepare (double sampleRate) noexcept
{
    st.sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    reset();
}

void TransportTracker::reset() noexcept
{
    st.ppqPerSample = st.bpm / 60.0 / st.sampleRate;
    st.jumped = true;
    st.sampleOffset = 0;
    lastPpqPerSample = st.ppqPerSample;
    lastBlockSamples = 0;
    st.newLineAgo = TransportState::noOldLine;
    hasExpected = false;
    wasHostSync = false;
    reanchorFreeClock (st.ppqStart);
}

void TransportTracker::reanchorFreeClock (double ppq) noexcept
{
    freeOriginPpq = ppq;
    freeSamples = 0;
    freePpqPerSample = st.ppqPerSample;
}

void TransportTracker::updateOldLine (const TransportState& previous, bool hadPrevious) noexcept
{
    const int n = lastBlockSamples;   // length of the previous block
    if (! hadPrevious)
    {
        st.newLineAgo = TransportState::noOldLine;
        return;
    }
    if (st.jumped)
    {
        st.oldLinePpq = expectedNextPpq;
        st.oldLinePpqPerSample = lastPpqPerSample;
        st.newLineAgo = 0;
        return;
    }

    const double unwrapped = previous.ppqStart + static_cast<double> (n) * previous.ppqPerSample;
    if (previous.looping && previous.ppqStart < previous.loopEndPpq && unwrapped >= previous.loopEndPpq)
    {
        // The previous block wrapped at the loop end: first sample of the new pass.
        const double samples = (previous.loopEndPpq - previous.ppqStart) / previous.ppqPerSample;
        const int wrapIndex = std::clamp (static_cast<int> (std::ceil (samples - 1.0e-6)), 0, n);
        st.oldLinePpq = unwrapped;
        st.oldLinePpqPerSample = previous.ppqPerSample;
        st.newLineAgo = n - wrapIndex;
    }
    else if (st.newLineAgo < TransportState::noOldLine)
    {
        st.oldLinePpq += static_cast<double> (n) * st.oldLinePpqPerSample;
        st.newLineAgo += n;
        if (st.newLineAgo > static_cast<int> (st.sampleRate))   // far beyond any chain latency
            st.newLineAgo = TransportState::noOldLine;
    }
}

const TransportState& TransportTracker::update (const HostTimeInfo& info, int numSamples) noexcept
{
    const TransportState previous = st;
    const bool hadPrevious = hasExpected;

    // Tempo: keep the last valid value if the host reports nothing or garbage.
    if (info.bpm.has_value() && std::isfinite (*info.bpm) && *info.bpm > 0.0)
        st.bpm = std::clamp (*info.bpm, 20.0, 999.0);
    st.ppqPerSample = st.bpm / 60.0 / st.sampleRate;

    if (info.timeSigNumerator > 0 && info.timeSigDenominator > 0)
    {
        st.timeSigNumerator = info.timeSigNumerator;
        st.timeSigDenominator = info.timeSigDenominator;
    }

    const bool hostPpqValid = info.ppq.has_value() && std::isfinite (*info.ppq);
    const bool useHost = info.isPlaying && hostPpqValid;
    st.sampleOffset = 0;
    st.hostPpqValid = hostPpqValid;
    if (hostPpqValid)
        st.hostPpq = *info.ppq;

    if (useHost)
    {
        const double ppq = *info.ppq;
        // The prediction used the previous tempo: allow for a tempo ramp between blocks.
        const double tempoSlack = static_cast<double> (lastBlockSamples) * std::abs (st.ppqPerSample - lastPpqPerSample);
        const double tolerance = jumpToleranceSamples * st.ppqPerSample + tempoSlack + 1.0e-9;
        st.jumped = ! hasExpected || ! wasHostSync || std::abs (ppq - expectedNextPpq) > tolerance;
        st.ppqStart = ppq;
        st.hostSync = true;
        st.isPlaying = true;

        st.looping = info.isLooping && info.loopStartPpq.has_value() && info.loopEndPpq.has_value()
                     && *info.loopEndPpq > *info.loopStartPpq;
        st.loopStartPpq = st.looping ? *info.loopStartPpq : 0.0;
        st.loopEndPpq = st.looping ? *info.loopEndPpq : 0.0;
    }
    else
    {
        // Stopped (or no ppq): free-running clock continuing from the last position.
        if (wasHostSync || ! hasExpected)
            reanchorFreeClock (hasExpected ? expectedNextPpq : (hostPpqValid ? *info.ppq : 0.0));
        else if (! exactlyEqual (freePpqPerSample, st.ppqPerSample))
            reanchorFreeClock (freeOriginPpq + static_cast<double> (freeSamples) * freePpqPerSample);

        st.jumped = ! hasExpected || wasHostSync;
        st.ppqStart = freeOriginPpq + static_cast<double> (freeSamples) * freePpqPerSample;
        st.hostSync = false;
        st.isPlaying = false;
        st.looping = false;
        freeSamples += numSamples;
    }

    updateOldLine (previous, hadPrevious);

    // Bar start: trust the host when it reports it for this block, otherwise derive it.
    const double bpb = st.beatsPerBar();
    if (useHost && info.barStartPpq.has_value() && std::isfinite (*info.barStartPpq)
        && *info.barStartPpq <= st.ppqStart + 1.0e-6 && st.ppqStart - *info.barStartPpq < bpb + 1.0e-6)
        st.barStartPpq = *info.barStartPpq;
    else
        st.barStartPpq = std::floor (st.ppqStart / bpb + 1.0e-9) * bpb;

    expectedNextPpq = st.ppqAt (numSamples);
    lastPpqPerSample = st.ppqPerSample;
    lastBlockSamples = numSamples;
    hasExpected = true;
    wasHostSync = useHost;
    return st;
}

} // namespace sunwave
