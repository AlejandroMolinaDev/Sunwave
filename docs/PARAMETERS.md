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

## Fase 2: WAVE, TONE, WIDTH y limitador (versión 2)

Los módulos nuevos arrancan apagados (D-023). Todos los valores continuos se suavizan.

| ID | Nombre | Rango | Unidad | Por defecto | Notas |
|---|---|---|---|---|---|
| `wave_on` | Wave On | on/off | — | off | Encendido de WAVE (fade de 30 ms) |
| `wave_curve` | Wave Curve | Warm, Round, Fold, Glass | — | Warm | Elección; al cambiar hay un crossfade de 30 ms. **No reordenar nunca** |
| `wave_drive` | Wave Drive | 0 … 24 (paso 0.01) | dB | 6 | Ganancia previa a la curva; en Glass controla la cantidad de armónicos |
| `wave_symmetry` | Wave Symmetry | −1 … +1 | — | 0 | Bias; en Glass, el balance entre armónicos pares e impares |
| `wave_tone` | Wave Tone | 1000 … 20000 (centro 4.47 kHz) | Hz | 20000 | Pasa-bajos posterior; 20 kHz = filtro desactivado |
| `wave_morph` | Wave Morph | 0 … 100 | % | 0 | Mezcla la curva elegida con Round |
| `wave_mix` | Wave Mix | 0 … 100 | % | 100 | Mezcla interna, al ritmo sobremuestreado; 0 % = null exacto |
| `wave_autogain` | Wave Auto-gain | on/off | — | on | Tabla estática + ajuste adaptativo (D-024) |
| `tone_on` | Tone On | on/off | — | off | |
| `tone_sunlight` | Sunlight | −6 … +6 | dB | 0 | Inclinación alrededor de 1 kHz: graves −S, agudos +S |
| `tone_air` | Air | 0 … 6 | dB | 0 | Shelf de 10 kHz |
| `width_on` | Width On | on/off | — | off | |
| `width_amount` | Width | 0 … 200 | % | 100 | M/S; 0 % = mono |
| `width_monobass` | Mono Bass | on/off | — | on | Side filtrado con LR4 a 120 Hz (D-022) |
| `limiter_on` | Limiter On | on/off | — | on | Techo de −0.3 dBFS, transparente por debajo de −1 dBFS. Va antes de OUTPUT: con OUTPUT > 0 dB la salida puede superar el techo |

**En el estado, no son parámetros:** `oversampling` (2 o 4, por defecto 4). La latencia es
la misma con los dos factores (D-004).

## Por fase (esqueleto, los IDs se fijan al implementar cada fase)

| Grupo | Parámetros previstos | Fase |
|---|---|---|
| TONE | de-esser (con el perfil Vocal) | 6 |
| BREEZE | encendido, rate, depth, voices, detune spread, mix, wow depth, wow rate, flutter | 3 |
| TIDE | encendido, sync, rate, shape, swing, filter type/slope/cutoff/reso, profundidades filter/volume/pan/wave, depth global | 3 |
| ECHO | encendido, sync, time, mode, feedback, ping-pong, tone, duck, send to SHORE, mix | 4 |
| SHORE | encendido, space, decay, size, pre-delay (ms/sync), damping, duck, mix | 4 |
| ISLAND | encendido, model, tuning, key, scale, hold, excite, sensitivity, decay, brightness, octave, spread, mix | 5 |
| SEA | encendido, level, wave/wind, wave time (libre/sync), distance, width, duck | 6 |
| Globales | source, scene, summer, sunset | 6 |
