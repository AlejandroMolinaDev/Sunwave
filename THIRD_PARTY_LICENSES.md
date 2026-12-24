# Licencias de terceros

## Incluido en los binarios de Sunwave

| Componente | Versión | Licencia | Uso |
|---|---|---|---|
| [JUCE](https://github.com/juce-framework/JUCE) | 8.0.15 | AGPLv3 / licencia comercial JUCE 8 (incluye el plan gratuito "Starter" para uso personal bajo el límite de ingresos) | Framework del plugin |
| VST3 SDK (incluido en JUCE) | 3.8.0 | MIT | Formato VST3 |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | commit `3837f4a` | MIT | Formato CLAP |
| [CLAP](https://github.com/free-audio/clap) / clap-helpers (submódulos de clap-juce-extensions) | — | MIT | Formato CLAP |
| [Nunito](https://github.com/googlefonts/nunito) | Regular y Bold | SIL OFL 1.1 (`resources/fonts/OFL.txt`) | Tipografía de la interfaz |

> Sunwave es un proyecto personal y educativo. Si se distribuye públicamente hay que cumplir
> la licencia de JUCE elegida (AGPLv3: publicar el código fuente; o una licencia JUCE).

## Solo para compilar y probar (no se distribuye)

| Componente | Versión | Licencia | Uso |
|---|---|---|---|
| [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) | 0.40.2 | MIT | Gestor de dependencias (`cmake/CPM.cmake`) |
| [Catch2](https://github.com/catchorg/Catch2) | 3.8.1 | BSL-1.0 | Tests unitarios |
| [pluginval](https://github.com/Tracktion/pluginval) | 1.0.4 | GPLv3 | Validación en el CI |
| [clap-validator](https://github.com/free-audio/clap-validator) | 0.3.2 | MIT | Validación en el CI |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (validator) | v3.8.0_build_66 | MIT | Validación en el CI |

## Contenido propio
Todo el DSP, la UI, los sonidos generados (mar y viento) y los presets son originales.
No se usan samples de terceros.
