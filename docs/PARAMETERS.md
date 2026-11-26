# Parámetros del host

Reglas:
- Los IDs son **estables**: nunca se renombran ni se reutilizan. FL Studio y los demás DAW
  guardan la automatización por ID.
- Cada parámetro lleva la versión en que apareció (`juce::ParameterID { id, versión }`).
- Fuente de verdad en el código: `source/params/ParamIDs.h` y `source/params/ParameterLayout.cpp`.
- No son parámetros (van en el estado o en las preferencias): tema, escala de la UI y factor
  de sobremuestreo.

## Globales

| ID | Nombre | Rango | Unidad | Por defecto | Versión | Fase |
|---|---|---|---|---|---|---|
| `input_gain` | Input | −24 … +24 (paso 0.01) | dB | 0 | 1 | 1 |
| `output_gain` | Output | −24 … +24 (paso 0.01) | dB | 0 | 1 | 1 |
| `mix` | Mix | 0 … 100 (paso 0.1) | % | 100 | 1 | 1 |

Todos se suavizan con una rampa lineal de 20 ms.

## Por fase (esqueleto, los IDs se fijan al implementar cada fase)

| Grupo | Parámetros previstos | Fase |
|---|---|---|
| WAVE | encendido, curva, drive, symmetry, tone, morph, mix, auto-gain | 2 |
| TONE | sunlight, air, de-esser | 2 |
| WIDTH | width | 2 |
| Limitador | encendido | 2 |
| BREEZE | encendido, rate, depth, voices, detune spread, mix, wow depth, wow rate, flutter | 3 |
| TIDE | encendido, sync, rate, shape, swing, filter type/slope/cutoff/reso, profundidades filter/volume/pan/wave, depth global | 3 |
| ECHO | encendido, sync, time, mode, feedback, ping-pong, tone, duck, send to SHORE, mix | 4 |
| SHORE | encendido, space, decay, size, pre-delay (ms/sync), damping, duck, mix | 4 |
| ISLAND | encendido, model, tuning, key, scale, hold, excite, sensitivity, decay, brightness, octave, spread, mix | 5 |
| SEA | encendido, level, wave/wind, wave time (libre/sync), distance, width, duck | 6 |
| Globales | source, scene, summer, sunset | 6 |
