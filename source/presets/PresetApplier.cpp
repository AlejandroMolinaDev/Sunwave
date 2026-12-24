#include "presets/PresetApplier.h"

#include "params/ParamIDs.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace sunwave::presets
{

bool belongsToSong (const juce::String& pid)
{
    using namespace params;
    for (const char* own : { id::inputGain, id::outputGain, id::islandKey, id::islandScale, id::limiterOn, id::scene })
        if (pid == own)
            return true;
    return false;
}

void apply (juce::AudioProcessorValueTreeState& state, const Preset& preset, const std::set<juce::String>& locked)
{
    for (auto* p : state.processor.getParameters())
    {
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (param == nullptr || belongsToSong (param->paramID) || locked.count (param->paramID) > 0)
            continue;
        float value = param->getDefaultValue();
        for (const auto& [pid, real] : preset.values)
            if (param->paramID == pid)
                value = param->convertTo0to1 (real);
        if (! juce::approximatelyEqual (param->getValue(), value))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (value);
            param->endChangeGesture();
        }
    }
}

} // namespace sunwave::presets
