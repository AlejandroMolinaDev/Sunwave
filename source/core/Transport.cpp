#include "core/Transport.h"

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
    double p = ppqStart + static_cast<double> (index) * ppqPerSample;
    if (looping && ppqStart < loopEndPpq && p >= loopEndPpq)
    {
        const double len = loopEndPpq - loopStartPpq;
        p = loopStartPpq + std::fmod (p - loopEndPpq, len);
    }
    return p;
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

const TransportState& TransportTracker::update (const HostTimeInfo& info, int numSamples) noexcept
{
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

    if (useHost)
    {
        const double ppq = *info.ppq;
        const double tolerance = jumpToleranceSamples * st.ppqPerSample + 1.0e-9;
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
        else if (freePpqPerSample != st.ppqPerSample)
            reanchorFreeClock (freeOriginPpq + static_cast<double> (freeSamples) * freePpqPerSample);

        st.jumped = ! hasExpected || wasHostSync;
        st.ppqStart = freeOriginPpq + static_cast<double> (freeSamples) * freePpqPerSample;
        st.hostSync = false;
        st.isPlaying = false;
        st.looping = false;
        freeSamples += numSamples;
    }

    // Bar start: trust the host when it reports it for this block, otherwise derive it.
    const double bpb = st.beatsPerBar();
    if (useHost && info.barStartPpq.has_value() && std::isfinite (*info.barStartPpq)
        && *info.barStartPpq <= st.ppqStart + 1.0e-6 && st.ppqStart - *info.barStartPpq < bpb + 1.0e-6)
        st.barStartPpq = *info.barStartPpq;
    else
        st.barStartPpq = std::floor (st.ppqStart / bpb + 1.0e-9) * bpb;

    expectedNextPpq = st.ppqAt (numSamples);
    hasExpected = true;
    wasHostSync = useHost;
    return st;
}

} // namespace sunwave
