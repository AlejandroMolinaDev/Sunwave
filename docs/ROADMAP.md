# Roadmap

| Fase | Entregable | Estado |
|---|---|---|
| 1 | Fundaciones: CMake + JUCE + CLAP, MIDI, layouts, CI, docs, Theme.h, UI mínima (Input/Output/Mix, BPM/PPQ, última nota) | **Implementada.** Pendiente: verificación del dueño en FL Studio |
| 2 | WAVE (4 curvas, Morph, sobremuestreo, auto-gain, visor) + TONE (SUNLIGHT/Air) + WIDTH (M/S) + limitador de salida | **Implementada.** CI verde en los 3 sistemas (863162c). Pendiente: verificación del dueño en FL Studio |
| 3 | BREEZE (ensemble + Sway) + TIDE (LFO por PPQ, Swell/Dembow/Swing, 4 destinos) | **Implementada.** Pendiente: verificación del dueño en FL Studio |
| 4 | ECHO (Clean/Tape/Dub) + SHORE (Open Air/Cabana/Cove/Plate), ducking, envío, colas | **Implementada.** CI verde en los 3 sistemas (61d4626). Pendiente: verificación del dueño |
| 5 | ISLAND (4 modelos, Follow/Key/MIDI, Strike/Sympathetic) | **Implementada.** CI verde (61d4626). Pendiente: aprobación de oído del dueño |
| 6 | SEA + SOURCE + macros SUMMER/SUNSET + 8 escenas | **Implementada.** CI verde (61d4626). Pendiente: verificación del dueño |
| 7 | UI final (sección 11), 3 temas, fuente OFL embebida, tooltips completos | **Implementada.** CI verde en los 3 sistemas (9d629d8). Pendiente: revisión visual del dueño en FL al 100 y 150 % |
| 8 | 48 presets + navegador + guías (`GUIA_USUARIO_es.md`, `COMO_FUNCIONA.md`) | **Implementada.** CI verde (9d629d8). Pendiente: comprobar que todo persiste al reabrir el `.flp` |
| 9 | Rendimiento, `DAW_MATRIX.md`, empaquetado | **Implementada.** CI verde (9d629d8). Objetivos de CPU cumplidos. Pendiente: confirmación en FL Studio (Windows y Mac) |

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

## Fase 2: qué hay
- **WAVE:** 4 curvas, Morph, Tone, Symmetry, Drive, auto-gain (tabla + ajuste adaptativo),
  sobremuestreo FIR de fase lineal 2×/4× con latencia constante de 60 muestras y visor de
  la curva y de la onda.
- **TONE:** SUNLIGHT ±6 dB y Air.
- **WIDTH:** 0–200 %, Mono Bass y medidor de correlación.
- **Limitador** a −0.3 dBFS.
- **Tests:** armónicos por curva, auto-gain ±1.5 dB, aliasing medido, latencia, nulls,
  Morph, clicks, DC, coherencia de fase, respuestas de TONE y WIDTH, limitador, cero
  alocaciones e invariancia de bloques con todo encendido (también con cambios en
  posiciones impares). Además: cambio 2×/4× sin golpe, final de nota en Glass, muestras
  basura, Mono Bass sin rotación de fase, carga de proyectos de la Fase 1 y round-trip de
  texto de todos los parámetros.
- **Renders A/B** de las 4 curvas con pluck, keys, pad y lead, más ejemplos de TONE y WIDTH.
- **CPU:** WAVE a 4× entre 2.0 % y 2.6 % de un núcleo; todo encendido, 3.4 %.
- **Revisión de cierre**, en dos pasadas del subagente revisor:
  - Primera: 1 bloqueante, 4 importantes y 8 menores.
  - Segunda, sobre las correcciones: 0 bloqueantes, 3 importantes y 7 menores.
  - Todos quedaron corregidos o documentados (D-021…D-027).
  - Durante la corrección aparecieron además el DC de Glass al final de las notas (D-024) y
    el null de TONE en Apple Silicon (D-027), también corregidos.

## Fase 3: qué hay
- **TIDE:** LFO por PPQ (Sine, Triangle, Swell, Dembow 3-3-2, Random), de 1/16 a 4 compases o
  libre en Hz, Swing y 4 destinos bipolares (Filter, Volume, Pan y el drive de WAVE).
- **BREEZE:** ensemble de 2 a 4 voces y Sway (Wow y Flutter).
- **Transporte:** posición exacta para el audio retrasado alrededor de loops y saltos (D-028).
- **Tests:** sincronía a la muestra, 3-3-2 con y sin swing, loops y saltos, doble render
  idéntico, zumbido < −80 dB, cents de Wow, nulls, clicks, cero alocaciones, mono y 192 kHz.
- **Revisión de cierre:** 0 bloqueantes, 4 importantes y 7 menores, todos corregidos, cada uno
  con un test que falla sin el arreglo (salvo la cola de BREEZE y el primer bloque de WAVE).
- **CPU:** BREEZE 1.6 %, TIDE 0.4 %, todo encendido 5.4 % de un núcleo.

## Fase 4: qué hay
- **ECHO:** Clean, Tape y Dub, sincronizado o libre, ping-pong, ducking y envío a SHORE.
- **SHORE:** Open Air, Cabana, Cove y Plate, con pre-delay sincronizable y ducking.
- **Tests:** repeticiones a ±1 muestra, Dub al 95 % durante 60 s, RT60 ±15 %, energía temprana
  por espacio, colas al apagar, nulls, particiones, clicks y cero alocaciones.
- **CPU:** ECHO 0.7 %, SHORE 0.7 %, todo encendido 5.6 % de un núcleo.

## Fase 5: qué hay
- **ISLAND:** Steel, Marimba, Kalimba y Bamboo; Follow, Key y MIDI con Hold; Strike y
  Sympathetic; botón Listen (el motor; el botón llega en la F7).
- **CPU:** ver la tabla de la F9.
- **Tests:** notas de la escala ±5 cents, Follow ±10 cents de 82 a 1318 Hz, MIDI, parciales de
  cada modelo, golpes solo en los ataques, estabilidad, particiones y detección de tonalidad.

## Fase 6: qué hay
- **SEA**, 6 perfiles de SOURCE (con de-esser y pasa-altos), SUMMER, SUNSET y 8 escenas.
- **Tests:** null en SUMMER 0 %, sonoridad ±2 dB, SUNSET monótono, escenas distintas, bloqueos,
  proyectos que conservan sus ediciones, SEA (nivel, sincronía, ducking, determinismo).
- **CPU:** escenas entre 2.5 y 4.6 %, todo encendido 6.6 % de un núcleo.

- **Revisión de cierre:** 0 bloqueantes, 3 importantes y 5 menores, corregidos o documentados
  (D-033, D-034).

## Fase 7: qué hay
- Ventana final con 8 pestañas, visores de WAVE y TIDE, 3 temas, fuente embebida, pie contextual y
  menú de clic derecho (escribir valor, bloquear, MIDI Learn).
- **Tests:** solapes, tooltips y conexión de cada parámetro en todas las páginas y temas.

## Fase 8: qué hay
- 48 presets con descripción, navegador, favoritos, A/B, bloqueos, importar y exportar.
- Guía de usuario con recetas y guía teórica con diagramas.
- **Tests:** los 48 renderizan sin clip, y todo lo nuevo sobrevive a guardar y abrir el proyecto.

## Fase 9: qué hay
- Sobremuestreo vectorizado, idéntico bit a bit. Tabla de CPU en D-036.
- `DAW_MATRIX.md` y un paquete por sistema con todos los formatos.

## Rediseño visual (después de la F9)
- Interfaz nueva: dos tarjetas, presets en la cabecera, módulos en el orden de la señal, perillas
  con arco y estados al pasar el mouse. Mismos controles y mismo audio (volcado idéntico).
- Gasta menos que la anterior: tabla en D-037. Vista previa en `ui_preview.png`.
- **Tests:** los medidores y las perillas repintan solo lo que se mueve, y nada en reposo.
- **Revisión de cierre:** 0 bloqueantes, 2 importantes y 5 menores, corregidos o documentados. Comparó
  el repintado parcial con el completo, píxel a píxel, en 28 combinaciones de tamaño y escala.

## Lo que falta
- Probar en FL Studio (Windows y Mac): ver `TESTING_FL.md`.
- Decidir si se publica una variante `aufx` para Logic (ver `DAW_MATRIX.md`).
