# Roadmap

| Fase | Entregable | Estado |
|---|---|---|
| 1 | Fundaciones: CMake + JUCE + CLAP, MIDI, layouts, CI, docs, Theme.h, UI mínima (Input/Output/Mix, BPM/PPQ, última nota) | **Implementada.** Pendiente: verificación del dueño en FL Studio |
| 2 | WAVE (4 curvas, Morph, sobremuestreo, auto-gain, visor) + TONE (SUNLIGHT/Air) + WIDTH (M/S) + limitador de salida | Pendiente |
| 3 | BREEZE (ensemble + Sway) + TIDE (LFO por PPQ, Swell/Dembow/Swing, 4 destinos) | Pendiente |
| 4 | ECHO (Clean/Tape/Dub) + SHORE (Open Air/Cabana/Cove/Plate), ducking, envío, colas | Pendiente |
| 5 | ISLAND (4 modelos, Follow/Key/MIDI, Strike/Sympathetic) | Pendiente |
| 6 | SEA + SOURCE + macros SUMMER/SUNSET + 8 escenas | Pendiente |
| 7 | UI final (sección 11), 3 temas, fuente OFL embebida, tooltips completos | Pendiente |
| 8 | 48 presets + navegador + guías (`GUIA_USUARIO_es.md`, `COMO_FUNCIONA.md`) | Pendiente |
| 9 | Rendimiento, `DAW_MATRIX.md`, empaquetado/instaladores | Pendiente |

## Fase 1: qué hay
- Plugin VST3, AU (`aumf`), CLAP y Standalone. Acepta MIDI. Layouts mono→mono, mono→estéreo
  y estéreo→estéreo.
- Núcleo: `Module`, `ModuleSlot` (fade de 30 ms, bypass real, colas), `SignalChain`,
  `TransportTracker` (PPQ por muestra, loops, saltos, reloj libre), `MidiState`, `DryDelay`,
  suavizadores y sanitización.
- Parámetros `input_gain`, `output_gain` y `mix`. Estado versionado con la escala de la UI.
- UI mínima: tema Sand, sliders con unidades, medidores, panel del host (BPM, compás,
  PPQ, loop y saltos, última nota MIDI, audio y latencia) y pie con descripción contextual.
  Redimensionable de 75 a 200 %.
- Tests: 54 casos (layouts, null y latencia con un módulo de prueba latente e inversor,
  alineación dry/wet, latencia constante en bypass, automatización bit-idéntica con
  cualquier partición de bloques, sincronía por PPQ, transporte (loops, saltos, rampas de
  tempo, reloj libre), MIDI por trozo, estado, `reset()`, NaN, 10 minutos de silencio, cero
  alocaciones (también al partir bloques y en mono→estéreo), instancias en paralelo,
  ModuleSlot y editor). Una prueba de mutación confirmó que los tests de null y de
  alineación fallan si se rompe la alineación.
- Harness de render con entradas sintéticas (pluck, keys, pad, lead, acordes) más los WAV
  propios.
- CI: Linux, Windows y macOS universal, con pluginval 10, clap-validator, el validador
  VST3, auval y artefactos.

## Pasada de rendimiento (D-020)
- Camino de audio vectorizable y con salida bit-idéntica (verificada contra el commit
  anterior en 14 escenarios). Entre 1.6× y 2.7× menos CPU en los escenarios con parámetros
  estáticos; ≈1.16× con automatización continua.
- UI: sin alocaciones por tick, repintado solo de las filas y barras que cambian,
  componentes opacos y fuentes en caché.
- `tools/bench/SunwaveBench`: benchmark y volcado de regresión; el CI corre el
  benchmark como información.

## Fuera de alcance (no se hará)
- AAX y VST2.
- Binarios de Linux para distribución (solo se compilan para desarrollo y tests).

## Notas para fases siguientes
- F2: implementar la latencia constante (D-004) y el limitador (D-015).
- F6: escenas aplicadas de forma asíncrona (D-003).
- F7: tema global en el archivo de preferencias (D-002) y la fuente OFL (D-014).
