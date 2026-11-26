# SPEC — "Sunwave": tropical summer FX for synths

> Especificación para Claude Code. Guárdala en el repo como `docs/SPEC.md`.
> **Sunwave** = *sun* (sol) + *wave* (ola y onda). Archivos, targets y binarios usan `Sunwave`.
> **Proyecto original de uso personal y educativo.** No clona ningún plugin existente.
> Inspiración: la *estética* del verano caribeño en el pop urbano latino: playa, calor, brisa, dembow suave, sintes brillantes y "twinkling", ecos de cinta, bossa, cumbia psicodélica, tropical house y sonidos de mar.
> Es un **efecto de inserción** pensado sobre todo para **sintes** (plucks, keys, pads, leads, arpegios), y también funciona con guitarras y voces.
> Su lema: **simple por fuera, potente con las ondas por dentro**.

---

## 0. Instrucciones para el agente (Claude Code)

### 0.1 Entorno
Primero detecta en qué entorno estás:
- **Sesión virtual/en la nube (Linux) conectada a GitHub**, el caso principal:
  - Compila y corre aquí los tests de DSP en Linux.
  - Los binarios de **Windows y macOS se compilan con GitHub Actions**. El dueño los descarga de la pestaña *Actions* y los prueba en FL Studio.
  - No puedes abrir FL Studio. Cada fase termina con instrucciones de prueba manual para el dueño.
  - Si la red de la sesión bloquea alguna descarga, dilo y propón una alternativa.
- **Local en Windows 11** (`C:\Users\alemo\Desktop\sunwave`):
  - Compila con VS 2022 + CMake y corre los tests aquí.
  - Copia el VST3 y el CLAP a las carpetas de plugins (pide permiso si hace falta).
  - macOS se sigue compilando en CI.

### 0.2 Forma de trabajo
1. Este archivo es la fuente de verdad. Si encuentras una contradicción interna, detente y pregúntame.
2. **Una fase a la vez** (sección 14). No empieces la siguiente sin mi confirmación.
3. **Planea antes de programar**, en modo plan:
   - lee este SPEC, `CLAUDE.md` y `docs/DECISIONS.md`
   - piensa a fondo el DSP de la fase
   - presenta el plan: archivos, clases, decisiones, alternativas descartadas, riesgos y **la lista de tests que demostrarán que la fase está terminada**
   - espera mi aprobación
4. **Tests primero.** Implementa en pasos pequeños y no des nada por hecho sin evidencia (tests en verde, pluginval, renders). Si algo falla dos veces por la misma causa, detente, explica tu hipótesis y propón dos alternativas.
5. Al cerrar cada fase:
   - usa un **subagente revisor** que compare el diff con este SPEC
   - corrige lo que reporte
   - actualiza `CLAUDE.md` (menos de 150 líneas), `docs/DECISIONS.md` y `docs/ROADMAP.md`
   - commit `phase N: ...` y push
   - verifica el CI en verde
   - dame un resumen en español: qué hiciste, la evidencia, qué falta, **cómo descargar los artefactos** y **cómo probarlo en FL Studio paso a paso**
6. Código y comentarios en inglés. Textos para mí, tooltips y guía de usuario en español.
7. Si algo es inviable o hay una alternativa claramente mejor, dímelo **antes** de implementarlo.
8. **"Hecho"** = tests en verde + CI en verde (Windows y macOS) + pluginval en verde + renders generados + revisión del subagente sin pendientes.

---

## 1. Reglas de originalidad

- Sunwave **no imita** ningún producto comercial: ni su nombre, ni su interfaz, ni sus presets.
- **No** uses nombres de artistas, canciones, álbumes, productores ni marcas en el código, la UI, los presets o la documentación. Los presets se nombran por **sensación, lugar u hora del día** ("Salt Air Pluck", "Golden Hour Keys").
- Todo el DSP es propio y se basa en literatura pública:
  - waveshaping y wavefolding
  - polinomios de Chebyshev
  - resonadores modales
  - FDN
  - chorus y ensemble
  - delays con cinta
  - SVF/TPT
  - YIN
  - Krumhansl-Schmuckler
  - ruido filtrado
- Los sonidos de mar y viento se **generan algorítmicamente**, sin samples de terceros.
- Mantén `THIRD_PARTY_LICENSES.md` actualizado.

---

## 2. Concepto sonoro

| Cualidad del verano | Traducción técnica | Módulo |
|---|---|---|
| **Brillo "twinkling"** | Armónicos superiores tipo campana o cristal añadidos a la onda | WAVE (curva Glass) |
| **Calor** | Saturación cálida y onda redondeada | WAVE (Warm, Round) |
| **Sabor de isla** | Resonadores modales que suenan a steel pan, marimba, kalimba o bambú, excitados por el synth | ISLAND |
| **Brisa** | Chorus/ensemble ancho y vibrato de cinta que "se mece" | BREEZE |
| **Vaivén de las olas** | Modulación sincronizada de filtro, volumen y paneo, con forma de ola y patrón dembow | TIDE |
| **Ecos de playa y dub** | Delay sincronizado, cinta gastada, modo dub con realimentación filtrada | ECHO |
| **Aire libre** | Reverb de "espacio abierto" con pocas reflexiones tempranas, cabaña de madera o cueva marina | SHORE |
| **El mar** | Cama de olas y viento generada, que se agacha cuando el synth suena | SEA |
| **Mediodía ↔ atardecer** | Un solo control que va de brillante y abierto a cálido, oscuro y nostálgico | macro SUNSET |

---

## 3. Lecciones del proyecto (técnicas que se reutilizan)

Repo nuevo e independiente: no copies código de otros repos sin que yo lo pida.

| Técnica | Origen | Uso en Sunwave |
|---|---|---|
| Sincronía por PPQ, render bit-idéntico y aleatoriedad determinista | Fractura, Vaivén, Celeste, Órbita | TIDE, ECHO, SEA |
| Saturación calibrada a unidad y sobremuestreo IIR | Guillotina | WAVE |
| Resonadores afinados + tonalidad (manual, detectada o por MIDI) | Huella, Órbita | ISLAND |
| Detección de pitch YIN | NovaPitch | ISLAND (modo Follow) |
| FDN con decay por bandas | Aposento, Lámina | SHORE |
| Ensamble multi-voz | Celeste | BREEZE |
| Ducking por envolvente | Marea, Órbita | ECHO, SHORE, SEA |
| Pulso "dembow" 3-3-2 | Celeste | TIDE |
| MIDI hacia un efecto en FL (MIDI Out + port) y AU "aumf" | Fractura, Metamorfo, Huella | ISLAND (modo MIDI) |
| Macros con compensación de sonoridad | Núcleo, Celeste, Órbita | SUMMER, SUNSET |
| UI plana y limpia con descripción contextual | Marea v2, Celeste, Huella, Órbita | Sección 11 |

**Lo nuevo de Sunwave:**
- waveshaper de 4 curvas con visor de la onda
- resonadores con **timbres de percusión tropical**
- generador de **mar y viento**
- **perfiles de fuente** que adaptan el efecto al tipo de synth

---

## 4. Stack técnico

| Elemento | Decisión |
|---|---|
| Lenguaje | C++20 |
| Framework | **JUCE 8** (última 8.0.x estable, versión fijada) |
| Build | **CMake** + CPM.cmake o submódulos, sin Projucer. Ninja en Linux y Windows; Xcode o Ninja en macOS |
| Formatos | **VST3** (Win/Mac), **AU** (Mac, `aumf`; verifica que cargue como efecto), **CLAP** (Win/Mac, vía `free-audio/clap-juce-extensions`), **Standalone**. VST3/CLAP de Linux solo para desarrollo y tests. |
| AAX / VST2 | Fuera de alcance (anotar en el ROADMAP) |
| Arquitecturas | Windows x64; macOS Universal Binary (arm64 + x86_64) |
| Canales | Mono→Estéreo, Estéreo→Estéreo y Mono→Mono |
| MIDI | `NEEDS_MIDI_INPUT TRUE` (opcional, para ISLAND en modo MIDI) |
| Tests | Catch2 v3, `pluginval` (strictness 10), `auval` (CI macOS), validador VST3, `clap-validator` |
| CI | GitHub Actions: `ubuntu-latest` (tests), `windows-latest` y `macos-latest` (build, tests y pluginval), con artefactos zip por formato y renders de prueba como artefacto |

---

## 5. Prioridad de DAWs

1. **FL Studio (Windows y macOS): todo al 100 %**, probado por el dueño en cada fase:
   - en el Mixer, sobre un canal de synth (FLEX, Sytrus, Serum, Vital, etc.)
   - sincronía en loops de patrón, saltos y export
   - colas con Smart disable y "Leave remainder"
   - MIDI por canal MIDI Out + port
   - buffers variables
   - escalado DPI
2. **Ableton, Logic, Reaper, Bitwig, Studio One, Cubase:** carga, audio, sincronía, colas, presets y automatización. El modo MIDI es *best effort*. Se documenta en `docs/DAW_MATRIX.md`.
3. **Si algo choca con otro DAW**, se implementa completo para FL y se degrada con elegancia en el otro (`juce::PluginHostType`). Por ejemplo, sin MIDI, ISLAND usa Follow o Key. Nunca se rompe la carga ni el audio.

---

## 6. Cadena de señal

```
Entrada ─► INPUT ─► SOURCE (perfil) ─► WAVE (waveshaper, mezcla propia)
       ─► ISLAND (resonadores tropicales, en paralelo, mezcla propia)
       ─► BREEZE (ensemble + vibrato)
       ─► TIDE (filtro / volumen / paneo sincronizados)
       ─► ECHO (delay sync: Clean / Tape / Dub) ──┐
       ─► SHORE (reverb: Open Air / Cabana / Cove / Plate) ◄── envío de ECHO
       ─► + SEA (mar y viento generados, con ducking)
       ─► TONE (tilt SUNLIGHT + aire) ─► WIDTH (M/S, graves mono)
       ─► MIX (dry/wet alineado) ─► Limitador suave ─► OUTPUT
```

**Reglas de tiempo real (inquebrantables):**
- En `processBlock` no se permite: alocar memoria, locks, I/O, logs ni excepciones. Todo se reserva en `prepareToPlay`.
- `juce::ScopedNoDenormals` siempre. Salida sanitizada (sin NaN ni Inf).
- Sin estado estático mutable: FL procesa en paralelo y con varias instancias.
- Todo parámetro se suaviza; moverlo mientras suena no produce clicks ni zipper.
- Los módulos apagados no consumen CPU (bypass real). Al apagarlos hay un fade de 30 ms y las colas de ECHO y SHORE continúan.
- **Latencia:** la mínima posible. Solo el sobremuestreo IIR de WAVE añade unas pocas muestras. Se reporta siempre con `setLatencySamples()`, y la señal dry del MIX se alinea con esa latencia.

---

## 7. Módulos

### 7.1 SOURCE (perfil de fuente)
Este selector adapta el efecto al tipo de sonido. No es un preset: cambia **rangos internos y curvas**, no los valores que ve el usuario.

| Perfil | Qué ajusta |
|---|---|
| **Pluck** | ISLAND más sensible a los ataques; reverb con pre-delay mayor para respetar el ataque; ECHO más presente |
| **Keys** | WAVE más suave; BREEZE moderado; SHORE tipo Cabana por defecto |
| **Pad** | ISLAND en modo simpático continuo; BREEZE más ancho; TIDE más lento; reverbs más largas |
| **Lead** | Ducking más fuerte en ECHO y SHORE; BREEZE ligero para no desafinar la melodía |
| **Guitar** | Pasa-altos suave; WAVE Warm; ECHO Tape |
| **Vocal** | WAVE limitado a Warm/Round; de-esser en TONE; ISLAND en modo Key |

### 7.2 WAVE (manejo de la onda)
- **Curvas** (4):
  - **Warm**: tanh asimétrica, armónicos pares
  - **Round**: clip suave y pasa-bajos que empuja la onda hacia un seno; vuelve redondo y "bubbly" un synth áspero
  - **Fold**: wavefolder senoidal; armónicos brillantes que cambian con la dinámica
  - **Glass**: síntesis de armónicos por polinomios de Chebyshev (2.º a 6.º) con pesos tipo campana; da el brillo "twinkling"
- **Parámetros:**

| Parámetro | Rango |
|---|---|
| Drive | 0 a +24 dB |
| Symmetry (bias) | −1 a +1 |
| Tone (pasa-bajos post) | 1–20 kHz |
| Morph | 0–100 %, mezcla la curva elegida con Round |
| Mix | 0–100 % |
| Auto-gain | on por defecto |

- **Sobremuestreo** 2× o 4× con IIR polifásico. La latencia se reporta.
- **Visor:** muestra la **curva de transferencia** y **un ciclo de la onda de entrada frente a la de salida**. Son líneas planas en el color de acento. El visor informa; no es decoración.

### 7.3 ISLAND (resonadores tropicales)
- Banco de **resonadores modales** estéreo, de hasta 4 voces con 8 modos por voz, preasignados.
- **Modelos:** relaciones de parciales y amortiguación propias para cada uno.

| Modelo | Carácter |
|---|---|
| **Steel** | Metálico y brillante, con parciales casi armónicos y ligera inarmonicidad; tipo tambor de acero |
| **Marimba** | Madera, parciales aproximados de 1 : 3.9 : 9.2, decay corto en agudos |
| **Kalimba** | Lámina pulsada, parciales inarmónicos suaves y decay medio |
| **Bamboo** | Hueco y percusivo, con resonancia de tubo |

- **Afinación:**
  - **Follow**: sigue el pitch del synth con YIN, para fuentes monofónicas. Si la confianza es baja, cae a Key.
  - **Key**: los resonadores se afinan a la tonalidad y la escala (mayor, menor, dórica, mixolidia, pentatónica mayor o menor). Botón **Listen** para detectar la tonalidad.
  - **MIDI**: las notas MIDI definen las alturas. Opción **Hold** para mantenerlas.
- **Excitación:**
  - **Strike**: los ataques del synth golpean los resonadores; tiene sensibilidad.
  - **Sympathetic**: la señal continua los excita, como resonancia simpática.
- **Controles:** Model, Tuning, Excite, Decay (0.05–4 s), Brightness, Octave (−1/0/+1), Spread, Mix.
- **Seguridad:** limitador suave en la excitación; cambios de afinación sin clicks.

### 7.4 BREEZE (brisa)
- Ensemble de 2, 3 o 4 voces (5–25 ms) con LFOs desfasados y una deriva aleatoria lenta determinista.
- **Rate** (0.05–3 Hz), **Depth**, **Voices**, **Detune Spread** (ancho tipo supersaw) y **Mix**.
- **Sway** (vibrato de cinta): Wow de 0–25 cents y 0.2–3 Hz, y Flutter muy sutil.
- Interpolación Hermite o all-pass, sin zumbido.

### 7.5 TIDE (marea: movimiento al tempo)
- LFO sincronizado por PPQ, de 1/16 a 4 compases, o libre en Hz.
- **Shape:**
  - Sine
  - Triangle
  - **Swell**: subida lenta y caída rápida, como una ola
  - **Dembow** (patrón 3-3-2 en semicorcheas)
  - Smooth Random (determinista)
- **Swing** de 0 a 50 %.
- **Destinos**, cada uno con profundidad bipolar propia:
  - **Filter**: SVF LP, BP o HP de 12/24 dB/oct, con corte y resonancia
  - **Volume**: tremolo
  - **Pan**
  - **Wave**: drive de WAVE
- El indicador LED del Tide pulsa al ritmo.

### 7.6 ECHO
- **Time:** sincronizado de 1/16 a 1 compás (con puntillos y tresillos) o libre de 10 a 2000 ms.
- **Modo:**
  - **Clean**
  - **Tape**: wow, saturación y pérdida de agudos por repetición
  - **Dub**: realimentación alta con HP y LP en el lazo, saturación suave y un toque de "spring" mediante all-pass dispersivo corto
- **Feedback** (0–95 %, con limitador en el lazo), **Ping-pong**, **Tone**, **Duck** (0–18 dB, por la entrada), **Send to SHORE** y **Mix**.

### 7.7 SHORE (espacio)
- FDN de 8 líneas con difusión, modulación suave y decay en 2 bandas.
- **Space:**
  - **Open Air**: playa al aire libre; casi sin reflexiones tempranas, difuso y aireado, con graves que no se acumulan
  - **Cabana**: cuarto pequeño de madera; cálido y corto
  - **Cove**: cueva junto al mar; larga, oscura y resonante
  - **Plate**: brillante y suave
- **Decay** (0.2–10 s), **Size**, **Pre-delay** (0–200 ms o sincronizado), **Damping**, **Duck** (0–12 dB) y **Mix**.

### 7.8 SEA (mar y viento generados)
- **Olas:** ruido filtrado con envolventes de "swell". Cada ola sube, rompe con un barrido de pasa-bajos y se disuelve en "espuma" (pasa-altos).
  - Tiempo de ola libre (4–20 s) o sincronizado (1–4 compases).
  - Aleatoriedad determinista con semilla del PPQ.
- **Viento:** ruido de banda modulado lentamente.
- **Controles:**
  - Level (−60 a −12 dB, apagado por defecto)
  - Wave/Wind balance
  - Distance (pasa-bajos)
  - Width
  - **Duck**: la cama se agacha cuando el synth suena y llena los huecos
- El SEA se suma solo a la señal wet: MIX 0 % no lo deja pasar.

### 7.9 TONE y WIDTH
- **SUNLIGHT** (tilt alrededor de 1 kHz, ±6 dB):
  - cálido ↔ brillante
  - **Air**: shelf de 10 kHz, 0 a +6 dB
  - de-esser opcional, activo en el perfil Vocal
- **Width**: M/S de 0 a 200 %. Por debajo de ~120 Hz siempre mono. Indicador de correlación.

### 7.10 Macros y controles globales

| Control | Rango | Qué hace |
|---|---|---|
| **SUMMER** | 0–100 % | Cantidad total de verano: mezclas de ISLAND, BREEZE, ECHO, SHORE y SEA, y profundidad de TIDE, con curva documentada y **compensación de sonoridad**. **0 % = null exacto** (con WAVE en Mix 0 o apagado). |
| **SUNSET** | 0–100 % | **Mediodía ↔ atardecer**: SUNLIGHT de brillante a cálido, ECHO de Clean a Tape con más wow, SHORE más larga y oscura, BREEZE más lento y profundo, WAVE de Glass hacia Warm. |
| **MIX** | 0–100 % | Dry/wet global, con el dry alineado por la latencia. |
| **INPUT / OUTPUT** | −24…+24 dB | Con medidores. |
| **KEY** | — | Tonalidad y fuente (Follow / Key / MIDI), siempre visible, con botón **Listen**. |
| **SYNC** | — | Lectura del BPM del host. |

Limitador suave de salida, con techo en −0.3 dBFS y opción de apagarlo.

---

## 8. Escenas (8)

Cada escena es un punto de partida completo: define qué módulos están activos, sus valores y las curvas de las macros.

| Escena | Carácter |
|---|---|
| **Beach Day** | Brillante y abierto: Glass, Steel suave, Open Air, eco 1/8 con puntillo |
| **Golden Hour** | Cálido y nostálgico: Round, Tape echo, BREEZE lento, SUNSET al 70 % |
| **Cabana Night** | Íntimo: Keys, Cabana, Marimba ligera, Tide de volumen suave |
| **Dub Shore** | Dub: Echo con realimentación filtrada, Cove, Tide en filtro |
| **Cumbia Haze** | Psicodélico: BREEZE con Sway marcado, Fold suave, echo con spring |
| **Bossa Breeze** | Delicado: Warm suave, Cabana corta, BREEZE fino |
| **Steel Sunrise** | ISLAND Steel protagonista en Key, Open Air, Tide Swell |
| **Night Swim** | Oscuro y húmedo: Round, Cove larga, SEA con olas, SUNSET al 90 % |

---

## 9. Presets (48)

- **6 categorías × 8 presets:** Plucks, Keys, Pads, Leads, Guitars & Vocals, Textures & Transitions.
- **Nombres** en inglés, por sensación o lugar. Ejemplos:
  - "Salt Air Pluck", "Golden Hour Keys", "Lagoon Pad", "Palm Shade Lead"
  - "Tide Pool Arp", "Sea Glass Bells", "Sunburnt Tape", "Humid Night"
  - "Cabana Rhodes", "Dub Cove Echo", "Breezy Nylon", "Heat Haze Riser"
- Cada preset tiene una **descripción en español de una línea**, que se muestra en el pie de la UI.
- **Navegador:**
  - categorías y búsqueda por texto
  - favoritos (★), anterior y siguiente, A/B
  - **bloqueo de parámetros** (clic derecho → "Bloquear"; por ejemplo, MIX)
  - importar y exportar
- **Almacenamiento:** los presets de usuario van en `Documents/Sunwave/Presets/` (XML versionado). El estado completo se guarda en el proyecto y es compatible con los presets nativos de FL.

---

## 10. Parámetros del host

- **Automatizables**, con IDs estables y versionados: todos los de la sección 7, incluidos los macros, SOURCE, la escena y el encendido de cada módulo.
- **Documentados** en `docs/PARAMETERS.md`: ID, rango, unidad y valor por defecto.
- **No son parámetros** (se guardan en el estado): tema, escala de la UI y factor de sobremuestreo.

---

## 11. Interfaz: simple, intuitiva y muy limpia

**Filosofía:** sigue la escuela de los plugins de estudio **minimalistas y planos**:
- una sola ventana, sin texturas ni adornos
- cada valor como **número con unidades**
- todo se entiende en segundos

Inspírate en esa *filosofía*, pero **no copies** la apariencia concreta de ningún producto (paleta, tipografía, título o distribución pixel a pixel).

### 11.1 Reglas de diseño
- **Plano total:** solo rectángulos, círculos y líneas.
- **Paleta de 4 colores** (más rojo solo para clip), definida en `Theme.h`. Tema por defecto **"Sand"**, claro:
  - fondo arena (aprox. `#F2E8D5`)
  - superficie (aprox. `#E6D8BF`)
  - acento único **coral atardecer** (aprox. `#F0643C`)
  - texto **verde azulado profundo** (aprox. `#123A40`)
  - secundario (aprox. `#6C7E7A`)
- **Tipografía:** una sans **redondeada y limpia**, con números tabulares, embebida (licencia OFL). Dos pesos y tres tamaños.
- **Cada control:** etiqueta arriba en mayúsculas pequeñas y **valor con unidades abajo** ("1/8.", "2.4 s", "+6 dB", "65 %").
- **Tipos de control:**
  - **sliders verticales rellenos** para los principales
  - **perillas planas** (disco sólido, muesca y arco fino) para el detalle
  - menús de texto para modos y sincronía
- **Espaciado:** rejilla de 8 px, alineación estricta.
- **Solo se mueve lo que informa:** medidores a 30 fps, el LED de TIDE, el visor de onda de WAVE y la forma del LFO en TIDE, todo en líneas planas.
- **Pie de la ventana:** una línea de **descripción contextual** con el control bajo el mouse; si no hay ninguno, muestra el preset o la escena.

### 11.2 Distribución (una sola ventana, aprox. 1.8:1, redimensionable)

```
┌───────────────────────────────────────────────────────────────────────────────────┐
│ SUNWAVE                                            v1.0  VST3   Theme: Sand ▾     │
├──────────────────────────────────────────┬────────────────────────────────────────┤
│ SUMMER SUNSET  WAVE  ISLAND  TIDE   MIX  │ [WAVE][ISLAND][BREEZE][TIDE]           │
│   ▮      ▮      ▮      ▮      ▮     ▮    │ [ECHO][SHORE][SEA][TONE]               │
│   ▮      ▮      ▮      ▮      ▮     ▮    │  ┌──────────────┐  Curve: Glass ▾      │
│   ▮      ▮      ▮      ▮      ▮     ▮    │  │  ╱‾‾  ∿→∿∿   │  (visor: curva y     │
│  60 %   35 %  +8 dB  30 %   40 %  100 %  │  └──────────────┘   onda in/out)       │
│                                          │   ( )     ( )     ( )     ( )          │
│ SOURCE: Pluck ▾     SCENE: Beach Day ▾   │  Drive  Symmetry   Tone    Morph       │
│ KEY: F# minor · Key ▾  [Listen]          │  +8 dB    0.10    9.2 kHz  20 %        │
│ SYNC 94 BPM   TIDE ●   IN ▮▮▯  OUT ▮▮▯   │  PRESET: Salt Air Pluck ★   ◄  ►       │
├──────────────────────────────────────────┴────────────────────────────────────────┤
│ Glass: agrega armónicos tipo campana para el brillo "twinkling" de los plucks.    │
└───────────────────────────────────────────────────────────────────────────────────┘
```

- **Columna izquierda:**
  - 6 sliders: **SUMMER**, **SUNSET**, **WAVE** (Drive), **ISLAND** (Mix), **TIDE** (Depth global) y **MIX**
  - debajo: SOURCE, SCENE, KEY con el botón Listen, la lectura de SYNC, el LED de TIDE y los medidores
- **Columna derecha:**
  - **8 pestañas planas** en 2 filas; la activa va rellena en coral y cada una tiene un punto de encendido
  - debajo, el **visor** (solo en WAVE y TIDE) y una rejilla de **perillas planas**, con un máximo de 4 por fila
  - al pie: PRESET con ★, ◄ ► y un menú (buscar, guardar, A/B, bloquear, importar, exportar)
- **Pie:** la descripción contextual.

### 11.3 Temas (todos planos)
- **Sand** (por defecto, claro)
- **Night Swim** (oscuro): fondo `#0E1E24` aprox., acento turquesa `#4FD1C5` aprox., texto blanco frío
- **High Contrast**: negro, blanco y amarillo

El tema es una preferencia global.

### 11.4 Interacción y técnica
- **Controles:**
  - doble clic: valor por defecto
  - Shift (Win) o Cmd (Mac) + arrastrar: ajuste fino
  - rueda del mouse: ajuste
  - clic derecho: "Escribir valor", "Bloquear" o "Asignar a MIDI (Learn)"
- **Ventana:** redimensionable de 75 a 200 % con proporción fija, todo vectorial y nítido en HiDPI. Probar el escalado DPI en FL Studio en Windows.
- **Rendimiento:**
  - repintar solo las regiones que cambian
  - la UI lee los datos por FIFO o atómicos
  - cerrar la ventana no afecta el audio
- **Tooltips** en español en todos los controles: qué hace y **cuándo usarlo en una producción tropical o urbana**.

---

## 12. Rendimiento

- **CPU** (48 kHz, buffer 128, núcleo de gama media):
  - escena típica: < 4 %
  - todo encendido con WAVE a 4×: < 8 %
  - módulos apagados: ~0 %
- **Instancias:** objetivo de 10 o más en FL Studio.
- **Cola:** `getTailLengthSeconds()` devuelve la cola real (ECHO, SHORE e ISLAND) con ×1.5 de margen.
- **Compatibilidad:** de 44.1 a 192 kHz, buffers de 16 a 4096 de tamaño variable y cambios de sample rate en caliente.
- **Benchmarks** por módulo en `tools/bench`.

---

## 13. Tests

**Unit tests (Catch2):**
- **Null y latencia:**
  - SUMMER 0 % con WAVE apagado = null exacto
  - MIX 0 % = null exacto (dry alineado)
  - latencia reportada = latencia medida
- **WAVE:**
  - Warm: H2 > H3
  - Glass: aparecen los armónicos del 2.º al 6.º con los pesos esperados
  - Round reduce los armónicos altos
  - Fold: la cantidad de armónicos crece con el Drive
  - Auto-gain mantiene el nivel ±1.5 dB
  - sin aliasing por encima del umbral medido a 4×
- **ISLAND:**
  - en Key, los picos de resonancia caen en notas de la escala (±5 cents)
  - en Follow, sobre un seno de 220 Hz, el resonador principal queda a ±10 cents
  - en MIDI, las alturas siguen las notas
  - las relaciones de parciales de cada modelo están dentro de la tolerancia documentada
  - estable con la excitación al máximo
- **Sincronía** (PPQ simulado a 94 BPM):
  - TIDE y ECHO en la muestra exacta (±1)
  - el patrón Dembow sigue la secuencia 3-3-2
  - después de un salto o un loop, todo se realinea
  - **render doble bit-idéntico** con SEA y los aleatorios activos
- **ECHO:** el modo Dub es estable durante 60 s con realimentación al 95 %.
- **SHORE:** RT60 dentro de ±15 %; Open Air tiene menos energía temprana que Cabana (medida).
- **SEA:** el nivel respeta el ducking; no hay NaN ni contenido DC.
- **BREEZE:** sin zumbido de interpolación.
- **WIDTH:** la señal es mono por debajo de 120 Hz.
- **Macros:**
  - compensación de SUMMER ±2 dB entre 30 y 100 %
  - el centroide espectral de SUNSET baja de forma monótona de 0 a 100
- **Robustez:**
  - sin NaN, Inf ni denormales después de 10 minutos de silencio
  - serialización, presets, favoritos y bloqueos

**Harness de render** (`tests/render`):
- genera un WAV por escena y por preset
- las entradas incluyen un pluck, keys, un pad y un lead sintéticos, además de una progresión de acordes
- los WAV se suben como **artefacto del CI** para que el dueño los escuche
- si el dueño deja archivos en `tests/render/input/`, también se procesan

**`docs/TESTING_FL.md`** (checklist manual del dueño):
- Sunwave en el Mixer sobre un synth
- las 8 escenas y los 6 perfiles de SOURCE
- sincronía en loops, saltos y export
- ISLAND en Follow, Key y MIDI (MIDI Out + port)
- automatización de SUMMER y SUNSET
- colas con Smart disable
- 10 instancias
- temas y escalado
- Windows y macOS (Apple Silicon e Intel)

**macOS:** firma ad-hoc en el build y documentación de `xattr -dr com.apple.quarantine` para los artefactos descargados.

---

## 14. Fases y criterios de aceptación

| Fase | Entregable | Criterio de aceptación (con evidencia) |
|---|---|---|
| **1. Fundaciones** | CMake + JUCE + CLAP con entrada MIDI, layouts, CI (Linux tests + Win + Mac universal con pluginval y artefactos), `CLAUDE.md`, `DECISIONS.md`, `PARAMETERS.md` (esqueleto), `Theme.h`, UI mínima con Input/Output/Mix y lectura de BPM/PPQ y última nota MIDI. | CI en verde en los 3 sistemas. El dueño carga el VST3 y el CLAP en FL (Win) y ve BPM, posición y MIDI correctos. |
| **2. WAVE + TONE + WIDTH** | Las 4 curvas, Morph, sobremuestreo, auto-gain, visor de onda, SUNLIGHT/Air y M/S. | Tests de armónicos, aliasing y latencia en verde; renders A/B de las 4 curvas. |
| **3. BREEZE + TIDE** | Ensemble con Sway; LFO por PPQ con Swell/Dembow/Swing y 4 destinos. | Tests de sincronía y zumbido en verde; en FL, Tide cae a tiempo en loops y export. |
| **4. ECHO + SHORE** | Los 3 modos de eco y los 4 espacios, con ducking, envío y colas. | Tests de estabilidad y RT60 en verde; colas correctas en FL. |
| **5. ISLAND** | 4 modelos, Follow, Key con Listen, MIDI con Hold, Strike y Sympathetic. | Tests de afinación y parciales en verde; aprobación de oído con un pluck real. |
| **6. SEA + SOURCE + macros + escenas** | Mar y viento generados, 6 perfiles de fuente, SUMMER y SUNSET con sus curvas, 8 escenas. | Null en 0 %; SUNSET monótono; las 8 escenas son claramente distintas en los renders. |
| **7. UI final** | Diseño de la sección 11, 8 pestañas, visores, 3 temas, descripción contextual y escalado. | Revisión visual aprobada por mí en FL al 100 % y 150 %; ningún control sin tooltip. |
| **8. Presets + documentación** | 48 presets con descripción, navegador, `GUIA_USUARIO_es.md` (instalación, uso en FL, recetas: "Pluck de playa en 3 pasos", "Pad de atardecer", "Steel pan desde cualquier synth", "Eco dub") y `COMO_FUNCIONA.md` (teoría con diagramas Mermaid). | Los 48 renderizan sin errores; todo persiste al reabrir el `.flp`. |
| **9. Rendimiento + multi-DAW + empaquetado** | Benchmarks, optimización, `DAW_MATRIX.md` y zips por sistema con instrucciones (instaladores opcionales: Inno Setup y .pkg con firma ad-hoc). | Objetivos de CPU cumplidos; el dueño confirma que funciona en FL Studio en Windows y Mac. |

---

## 15. Primera tarea

En **modo plan**, empieza por la **Fase 1**:
1. Detecta el entorno (sección 0.1) y dime cuál es.
2. Resume en 8 líneas cómo entendiste la arquitectura, para confirmar la interpretación.
3. Plan de CMake (JUCE, clap-juce-extensions, MIDI en un efecto, layouts, pluginval) y del workflow de GitHub Actions (Linux tests + Windows + macOS universal, con artefactos).
4. Propón la estructura de carpetas y clases: un módulo por carpeta, una interfaz común `Module` y la cadena.
5. Adelanta los riesgos de todo el proyecto, ordenados por gravedad y con su mitigación. Incluye:
   - aliasing de WAVE
   - afinación y estabilidad de ISLAND
   - Follow con sintes polifónicos
   - sincronía en FL Studio
   - MIDI hacia un efecto (VST3 vs CLAP)
   - el sonido realista de SEA sin samples
6. Espera mi aprobación antes de escribir código.
