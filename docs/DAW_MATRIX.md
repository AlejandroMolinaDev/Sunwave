# Matriz de DAW

FL Studio es la prioridad (SPEC §5). El resto debe cargar, sonar y sincronizar; el MIDI hacia el
efecto es *best effort*.

**Leyenda:** ✅ comprobado · 🔬 comprobado solo con validadores o tests, no dentro del DAW ·
⏳ falta probarlo.

> Hoy ningún DAW tiene ✅: el desarrollo corre en Linux sin DAW, y todavía no hay una prueba
> confirmada del dueño. Cuando pruebes uno, cambia la marca y anota la versión.

## Qué comprueban los validadores (en cada push)

| Formato | Linux | Windows | macOS |
|---|---|---|---|
| VST3 | pluginval 10 y validador oficial | pluginval 10 y validador oficial | pluginval 10 y validador oficial |
| CLAP | clap-validator | clap-validator | clap-validator |
| AU (`aumf`) | — | — | auval estricto y pluginval 10 |

## Estado por DAW

| DAW | Formato | Carga y audio | Sincronía, loops y saltos | Colas | Presets y estado | MIDI al efecto |
|---|---|---|---|---|---|---|
| FL Studio (Windows) | VST3, CLAP | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| FL Studio (macOS) | VST3, CLAP, AU | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| Ableton Live | VST3, AU | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| Logic Pro | AU | ⏳ (ver abajo) | 🔬 | 🔬 | 🔬 | ⏳ |
| Reaper | VST3, CLAP, AU | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| Bitwig Studio | CLAP, VST3 | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| Studio One | VST3, CLAP, AU | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |
| Cubase | VST3 | ⏳ | 🔬 | 🔬 | 🔬 | ⏳ |

## Cómo enviarle MIDI

Solo hace falta para ISLAND en modo MIDI y para MIDI Learn. Los nombres de los menús pueden variar
con la versión.

| DAW | Ruta |
|---|---|
| FL Studio | Canal **MIDI Out** con Port 1; en el wrapper de Sunwave, Settings → MIDI → Input port 1 |
| Ableton Live | Pista MIDI con **MIDI To** → la pista de Sunwave → Sunwave |
| Logic Pro | Sunwave como *MIDI-controlled Effect* en una pista de instrumento |
| Reaper | Envío MIDI a la pista de Sunwave, o notas en la misma pista |
| Bitwig Studio | **Note Receiver** delante de Sunwave |
| Studio One | Pista de instrumento con salida hacia Sunwave |
| Cubase | Pista MIDI con salida hacia Sunwave (insert) |

## Avisos

- **Logic Pro.** El AU es de tipo `aumf` (efecto con MIDI), como pide el SPEC. Logic no muestra ese
  tipo entre los efectos normales: va en el slot de instrumento, dentro de *AU MIDI-controlled
  Effects*, y el audio le llega por el **Side Chain**. Si quieres usarlo como insert normal en Logic,
  hay que publicar además una variante `aufx` sin MIDI. No está hecha.
- **Sin MIDI** ISLAND sigue funcionando con Follow o Key.
- **Cambios de escena automatizados:** se aplican fuera del hilo de audio, unos milisegundos después.
  En un export más rápido que el tiempo real pueden caer tarde. Automatiza SUMMER, SUNSET o controles
  sueltos.
- **Hosts sin tempo:** se usan 120 BPM y un reloj propio.
