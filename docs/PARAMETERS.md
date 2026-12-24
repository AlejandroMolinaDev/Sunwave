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

## Fase 3: BREEZE y TIDE (versión 3)

| ID | Nombre | Rango | Unidad | Por defecto | Notas |
|---|---|---|---|---|---|
| `breeze_on` | Breeze On | on/off | — | off | |
| `breeze_voices` | Breeze Voices | 2, 3, 4 | — | 3 | **No reordenar nunca** |
| `breeze_rate` | Breeze Rate | 0.05 … 3 (centro 0.5) | Hz | 0.5 | |
| `breeze_depth` | Breeze Depth | 0 … 100 | % | 35 | Desviación de afinación de las voces |
| `breeze_spread` | Breeze Spread | 0 … 100 | % | 50 | Anchura estéreo, detune (8 a 30 cents) y diferencia de velocidad |
| `breeze_mix` | Breeze Mix | 0 … 100 | % | 50 | Potencia constante; 0 % sin Sway = null exacto |
| `breeze_wow` | Breeze Wow | 0 … 25 | cents | 0 | Sway: mueve toda la señal, no depende de Mix |
| `breeze_wow_rate` | Breeze Wow Rate | 0.2 … 3 (centro 0.8) | Hz | 0.6 | |
| `breeze_flutter` | Breeze Flutter | 0 … 100 | % | 0 | 6.3 Hz, hasta 4 cents |
| `tide_on` | Tide On | on/off | — | off | |
| `tide_depth` | Tide Depth | 0 … 100 | % | 100 | Profundidad global: multiplica los 4 destinos |
| `tide_shape` | Tide Shape | Sine, Triangle, Swell, Dembow, Random | — | Sine | **No reordenar nunca** |
| `tide_sync` | Tide Sync | on/off | — | on | off = `tide_rate_hz` |
| `tide_rate` | Tide Rate | 1/16, 1/8T, 1/8, 1/4T, 1/8D, 1/4, 1/4D, 1/2, 1, 2 y 4 compases | — | 1/2 | Duración del ciclo; con 1/2, Dembow va en semicorcheas. **No reordenar nunca** |
| `tide_rate_hz` | Tide Rate Hz | 0.05 … 20 (centro 1) | Hz | 1 | |
| `tide_swing` | Tide Swing | 0 … 50 | % | 0 | Retraso de los pasos débiles (33 % = tresillo) |
| `tide_volume_depth` | Tide Volume | −100 … +100 | % | +40 | Solo atenúa; negativo = baja en el golpe |
| `tide_pan_depth` | Tide Pan | −100 … +100 | % | 0 | Potencia constante |
| `tide_wave_depth` | Tide Wave | −100 … +100 | % | 0 | ±12 dB sobre Wave Drive (necesita WAVE encendido) |
| `tide_filter_depth` | Tide Filter | −100 … +100 | % | 0 | ±4 octavas; tras 100 ms en 0 % el filtro sale del camino |
| `tide_filter_type` | Tide Filter Type | Low Pass, Band Pass, High Pass | — | Low Pass | **No reordenar nunca** |
| `tide_filter_slope` | Tide Filter Slope | 12 dB, 24 dB | — | 12 dB | **No reordenar nunca** |
| `tide_cutoff` | Tide Cutoff | 40 … 18000 (centro 850) | Hz | 2000 | |
| `tide_resonance` | Tide Resonance | 0 … 100 | % | 20 | |

## Fase 4: ECHO y SHORE (versión 4)

| ID | Nombre | Rango | Unidad | Por defecto | Notas |
|---|---|---|---|---|---|
| `echo_on` | Echo On | on/off | — | off | Al apagarlo, las repeticiones siguen sonando |
| `echo_mode` | Echo Mode | Clean, Tape, Dub | — | Clean | **No reordenar nunca** |
| `echo_sync` | Echo Sync | on/off | — | on | off = `echo_time_ms` |
| `echo_time` | Echo Time | 1/16T, 1/16, 1/16D, 1/8T, 1/8, 1/8D, 1/4T, 1/4, 1/4D, 1/2T, 1/2, 1/2D, 1 compás | — | 1/8D | Máximo 6 s; a tempos muy lentos se divide entre 2. **No reordenar nunca** |
| `echo_time_ms` | Echo Time ms | 10 … 2000 (centro 350) | ms | 350 | |
| `echo_feedback` | Echo Feedback | 0 … 95 | % | 35 | Con limitador en el lazo |
| `echo_pingpong` | Echo Ping-Pong | on/off | — | off | |
| `echo_tone` | Echo Tone | 500 … 20000 (centro 4000) | Hz | 8000 | Pasa-bajos en cada repetición; Tape y Dub ponen un techo propio |
| `echo_duck` | Echo Duck | 0 … 18 | dB | 0 | |
| `echo_send` | Echo Send to Shore | 0 … 100 | % | 100 | Cuánto de las repeticiones entra en SHORE |
| `echo_mix` | Echo Mix | 0 … 100 | % | 30 | Nivel de las repeticiones; la señal directa no se toca |
| `shore_on` | Shore On | on/off | — | off | Al apagarlo, la cola sigue sonando |
| `shore_space` | Shore Space | Open Air, Cabana, Cove, Plate | — | Open Air | **No reordenar nunca** |
| `shore_decay` | Shore Decay | 0.2 … 10 (centro 2) | s | 2 | RT60 por debajo de la zona de Damping |
| `shore_size` | Shore Size | 0 … 100 | % | 50 | |
| `shore_predelay_sync` | Shore Pre-delay Sync | Free, 1/64, 1/32, 1/16T, 1/16, 1/8 | — | Free | Máximo 0.5 s. **No reordenar nunca** |
| `shore_predelay` | Shore Pre-delay | 0 … 200 | ms | 20 | Con Sync en Free |
| `shore_damping` | Shore Damping | 0 … 100 | % | 50 | 0 = los agudos duran lo mismo que el resto |
| `shore_duck` | Shore Duck | 0 … 12 | dB | 0 | |
| `shore_mix` | Shore Mix | 0 … 100 | % | 25 | Nivel de la reverb; la señal directa no se toca |

## Fase 5: ISLAND (versión 5)

| ID | Nombre | Rango | Unidad | Por defecto | Notas |
|---|---|---|---|---|---|
| `island_on` | Island On | on/off | — | off | Al apagarlo, las resonancias se extinguen solas |
| `island_model` | Island Model | Steel, Marimba, Kalimba, Bamboo | — | Steel | **No reordenar nunca** |
| `island_tuning` | Island Tuning | Follow, Key, MIDI | — | Key | **No reordenar nunca** |
| `island_key` | Key | C … B | — | A | Lo escribe el botón Listen |
| `island_scale` | Scale | Major, Minor, Dorian, Mixolydian, Major Pentatonic, Minor Pentatonic | — | Minor | **No reordenar nunca** |
| `island_hold` | Island Hold | on/off | — | off | MIDI: las notas se mantienen hasta tocar otras |
| `island_excite` | Island Excite | Strike, Sympathetic | — | Strike | **No reordenar nunca** |
| `island_sensitivity` | Island Sensitivity | 0 … 100 | % | 50 | Facilidad para golpear y fuerza |
| `island_decay` | Island Decay | 0.05 … 4 (centro 0.8) | s | 1 | RT60 del parcial más grave |
| `island_brightness` | Island Brightness | 0 … 100 | % | 50 | |
| `island_octave` | Island Octave | −1, 0, +1 | — | 0 | |
| `island_spread` | Island Spread | 0 … 100 | % | 50 | |
| `island_mix` | Island Mix | 0 … 100 | % | 35 | Nivel de los resonadores; la señal directa no se toca |

## Fase 6: SOURCE, escenas, macros y SEA (versión 6)

| ID | Nombre | Rango | Unidad | Por defecto | Notas |
|---|---|---|---|---|---|
| `source` | Source | Pluck, Keys, Pad, Lead, Guitar, Vocal | — | Pluck | Cambia rangos internos, no los valores visibles (D-034). **No reordenar nunca** |
| `scene` | Scene | None, Beach Day, Golden Hour, Cabana Night, Dub Shore, Cumbia Haze, Bossa Breeze, Steel Sunrise, Night Swim | — | None | Se aplica en el hilo de mensajes: no es exacta a la muestra (D-003). **No reordenar nunca** |
| `summer` | Summer | 0 … 100 | % | 100 | Cantidad total de efecto; 0 % = null |
| `sunset` | Sunset | 0 … 100 | % | 0 | Mediodía a atardecer |
| `sea_on` | Sea On | on/off | — | off | |
| `sea_level` | Sea Level | −60 … −12 | dB | −30 | Nivel RMS aproximado de la cresta de la ola |
| `sea_balance` | Sea Waves/Wind | 0 … 100 | % | 30 | 0 = solo olas, 100 = solo viento |
| `sea_sync` | Sea Sync | on/off | — | off | La ola rompe en la barra de compás |
| `sea_time` | Sea Wave Time | 4 … 20 | s | 8 | |
| `sea_bars` | Sea Wave Bars | 1, 2, 4 compases | — | 2 | **No reordenar nunca** |
| `sea_distance` | Sea Distance | 0 … 100 | % | 40 | |
| `sea_width` | Sea Width | 0 … 100 | % | 70 | |
| `sea_duck` | Sea Duck | 0 … 18 | dB | 6 | |

## En el estado del proyecto, no son parámetros

| Propiedad | Contenido |
|---|---|
| `lockedParameters` | IDs bloqueados con clic derecho |
| `midiMap` | Controlador MIDI asignado a cada parámetro |
| `preset` | Nombre del preset o la escena que muestra la barra |
| `appliedScene` | Última escena aplicada: al abrir el proyecto no se vuelve a aplicar |
| `oversampling` | 2 o 4 |

El tema y los favoritos son preferencias globales, fuera del proyecto. Un preset de usuario guarda
todos los parámetros menos `input_gain`, `output_gain`, `island_key`, `island_scale`, `limiter_on` y
`scene`.
