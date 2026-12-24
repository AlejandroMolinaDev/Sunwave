#include "presets/FactoryPresets.h"

#include "params/ParamIDs.h"

namespace sunwave::presets
{

using namespace params;

const std::vector<Preset>& factoryScenes()
{
    static const std::vector<Preset> scenes {
        { "Beach Day", "Brillante y abierto: cristal, steel suave, aire libre y eco con puntillo.",
          { { id::waveOn, 1 }, { id::waveCurve, 3 }, { id::waveDrive, 7 }, { id::islandOn, 1 }, { id::islandModel, 0 }, { id::islandMix, 22 },
            { id::breezeOn, 1 }, { id::breezeMix, 30 }, { id::echoOn, 1 }, { id::echoTime, 5 }, { id::echoFeedback, 38 }, { id::echoPingPong, 1 },
            { id::echoMix, 26 }, { id::shoreOn, 1 }, { id::shoreSpace, 0 }, { id::shoreDecay, 2.2f }, { id::shoreMix, 26 },
            { id::toneOn, 1 }, { id::toneSunlight, 2 }, { id::toneAir, 2.5f }, { id::widthOn, 1 }, { id::widthAmount, 125 } } },
        { "Golden Hour", "C\xc3\xa1lido y nost\xc3\xa1lgico: onda redonda, eco de cinta y brisa lenta.",
          { { id::waveOn, 1 }, { id::waveCurve, 1 }, { id::waveDrive, 9 }, { id::breezeOn, 1 }, { id::breezeRate, 0.25f }, { id::breezeDepth, 50 },
            { id::breezeMix, 45 }, { id::breezeWow, 6 }, { id::breezeFlutter, 25 }, { id::echoOn, 1 }, { id::echoMode, 1 }, { id::echoTime, 7 },
            { id::echoFeedback, 45 }, { id::echoTone, 5000 }, { id::echoMix, 28 }, { id::shoreOn, 1 }, { id::shoreSpace, 3 }, { id::shoreDecay, 2.6f },
            { id::shoreMix, 25 }, { id::toneOn, 1 }, { id::sunset, 70 } } },
        { "Cabana Night", "\xc3\x8dntimo: marimba ligera, cuarto de madera y un vaiv\xc3\xa9n suave.",
          { { id::source, 1 }, { id::waveOn, 1 }, { id::waveCurve, 0 }, { id::waveDrive, 5 }, { id::islandOn, 1 }, { id::islandModel, 1 },
            { id::islandMix, 25 }, { id::islandDecay, 0.6f }, { id::tideOn, 1 }, { id::tideRate, 5 }, { id::tideVolume, 22 }, { id::shoreOn, 1 },
            { id::shoreSpace, 1 }, { id::shoreDecay, 0.9f }, { id::shoreSize, 40 }, { id::shoreMix, 35 }, { id::toneOn, 1 }, { id::toneSunlight, -1.5f } } },
        { "Dub Shore", "Dub: ecos filtrados que se realimentan en una cueva, con el filtro al ritmo.",
          { { id::waveOn, 1 }, { id::waveCurve, 0 }, { id::waveDrive, 8 }, { id::tideOn, 1 }, { id::tideShape, 2 }, { id::tideRate, 8 },
            { id::tideVolume, 0 }, { id::tideFilter, 35 }, { id::tideCutoff, 1500 }, { id::tideResonance, 30 }, { id::echoOn, 1 }, { id::echoMode, 2 },
            { id::echoTime, 5 }, { id::echoFeedback, 72 }, { id::echoPingPong, 1 }, { id::echoDuck, 7 }, { id::echoMix, 48 }, { id::echoSend, 80 },
            { id::shoreOn, 1 }, { id::shoreSpace, 2 }, { id::shoreDecay, 3.5f }, { id::shoreDuck, 4 }, { id::shoreMix, 26 } } },
        { "Cumbia Haze", "Psicod\xc3\xa9lico: cinta que se mece, pliegues suaves y eco con resorte.",
          { { id::waveOn, 1 }, { id::waveCurve, 2 }, { id::waveDrive, 6 }, { id::waveMix, 55 }, { id::breezeOn, 1 }, { id::breezeVoices, 2 },
            { id::breezeRate, 0.8f }, { id::breezeDepth, 70 }, { id::breezeSpread, 80 }, { id::breezeMix, 55 }, { id::breezeWow, 14 },
            { id::breezeWowRate, 0.7f }, { id::breezeFlutter, 40 }, { id::echoOn, 1 }, { id::echoMode, 2 }, { id::echoTime, 4 }, { id::echoFeedback, 55 },
            { id::echoMix, 34 }, { id::shoreOn, 1 }, { id::shoreSpace, 3 }, { id::shoreDecay, 1.8f }, { id::shoreMix, 22 } } },
        { "Bossa Breeze", "Delicado: calidez m\xc3\xadnima, cabana corta y una brisa fina.",
          { { id::source, 4 }, { id::waveOn, 1 }, { id::waveCurve, 0 }, { id::waveDrive, 3 }, { id::breezeOn, 1 }, { id::breezeVoices, 0 },
            { id::breezeRate, 0.35f }, { id::breezeDepth, 25 }, { id::breezeSpread, 40 }, { id::breezeMix, 28 }, { id::shoreOn, 1 }, { id::shoreSpace, 1 },
            { id::shoreDecay, 0.6f }, { id::shoreSize, 35 }, { id::shoreMix, 24 }, { id::toneOn, 1 }, { id::toneAir, 1.5f } } },
        { "Steel Sunrise", "Los tambores de acero al frente, en tu tonalidad, con olas de volumen.",
          { { id::islandOn, 1 }, { id::islandModel, 0 }, { id::islandMix, 75 }, { id::islandDecay, 1.6f }, { id::islandBrightness, 60 },
            { id::islandSensitivity, 65 }, { id::tideOn, 1 }, { id::tideShape, 2 }, { id::tideRate, 8 }, { id::tideVolume, 35 }, { id::echoOn, 1 },
            { id::echoTime, 4 }, { id::echoFeedback, 30 }, { id::echoMix, 18 }, { id::shoreOn, 1 }, { id::shoreSpace, 0 }, { id::shoreDecay, 3 },
            { id::shoreMix, 32 }, { id::toneOn, 1 }, { id::toneSunlight, 1.5f }, { id::toneAir, 2 } } },
        { "Night Swim", "Oscuro y h\xc3\xbamedo: onda redonda, una cueva larga y el mar de fondo.",
          { { id::waveOn, 1 }, { id::waveCurve, 1 }, { id::waveDrive, 10 }, { id::breezeOn, 1 }, { id::breezeRate, 0.3f }, { id::breezeMix, 35 },
            { id::shoreOn, 1 }, { id::shoreSpace, 2 }, { id::shoreDecay, 5.5f }, { id::shoreSize, 75 }, { id::shoreDuck, 3 }, { id::shoreMix, 42 },
            { id::seaOn, 1 }, { id::seaLevel, -30 }, { id::seaBalance, 25 }, { id::seaDistance, 55 }, { id::toneOn, 1 }, { id::sunset, 90 } } },
    };
    return scenes;
}

} // namespace sunwave::presets
