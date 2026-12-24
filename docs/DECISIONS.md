# Decisiones de diseño (ADR ligero)

Formato: **D-número — título** · fase · estado. Contexto → decisión → consecuencias.

---

## D-001 — Definición de "null exacto" · F1 · aceptada
**Contexto:** el SPEC exige null exacto con SUMMER 0 % y con MIX 0 %, pero TONE, WIDTH,
INPUT/OUTPUT, el pasa-altos del perfil Guitar, el de-esser del perfil Vocal y el limitador
(que va después del MIX) también cambian la señal.
**Decisión:** "null exacto" significa que la salida es **bit a bit igual** a la entrada
retrasada por la latencia reportada, con TONE neutro, WIDTH 100 %, INPUT/OUTPUT a 0 dB y el
limitador sin actuar (señal por debajo de −0.3 dBFS) o apagado.
**Consecuencias:** los caminos con ganancia exactamente 0 o 1 tienen atajos que no tocan la
señal (`GainStage`, `DryWetMixer`), y los suavizadores terminan exactamente en su valor
objetivo.

## D-002 — Tema global, escala de UI en el proyecto · F1 · aceptada
El tema es una **preferencia global** (archivo de preferencias, llega en la F7). La **escala
de la UI** y el **factor de sobremuestreo** se guardan en el estado del proyecto, no como
parámetros del host. En la F1 solo existe la escala (`uiScale` en el estado).

## D-003 — Escena: parámetro aplicado de forma asíncrona · F1 (efecto en F6) · aceptada
Aplicar una escena escribe decenas de parámetros, y eso no se puede hacer bien desde el hilo
de audio. La escena será un parámetro elegible y automatizable, pero el cambio se aplicará
en el hilo de mensajes. Se documentará que automatizar la escena **no es sample-accurate**.

## D-004 — Latencia constante · F1 (efecto en F2) · aceptada
Se reporta siempre la latencia del camino de sobremuestreo 4×. El camino 2× (o WAVE
apagado) se rellena con delay hasta igualarla. Así FL Studio nunca ve cambiar la latencia.
Cuesta unas pocas muestras fijas. En la F1 la latencia es 0 (todavía no hay WAVE).

## D-005 — Identidad del plugin · F1 · aceptada
Fabricante `SwAu`, código de plugin `Snwv`, bundle y CLAP id `com.sunwave.sunwave`,
compañía "Sunwave". AU de tipo `aumf` (efecto que acepta MIDI): `auval -v aumf Snwv SwAu`.

## D-006 — Dependencias con CPM, versiones fijadas · F1 · aceptada
JUCE 8.0.15 (tag), clap-juce-extensions (commit `3837f4a`), Catch2 3.8.1. Se usa CPM.cmake
0.40.2 (vendorizado en `cmake/CPM.cmake`) con `CPM_SOURCE_CACHE` cacheado en el CI.
Descartado: submódulos (más fricción para el dueño) y Projucer (lo prohíbe el SPEC).

## D-007 — Los tests enlazan la librería de código compartido del plugin · F1 · aceptada
Los módulos de JUCE se enlazan como `PRIVATE` al target `Sunwave`, que es el patrón
recomendado por JUCE para que los wrappers de formato no recompilen JUCE. Tests y harness
enlazan `Sunwave` y heredan sus include dirs y definiciones con
`$<TARGET_PROPERTY:Sunwave,...>`. Así se prueba exactamente el código que se distribuye y
JUCE no se compila dos veces.

## D-008 — Tiempo musical sin estado · F1 · aceptada
`TransportTracker` entrega `ppqAt(i)` por muestra, envuelve en el fin de loop si el host
reporta los puntos de loop, detecta saltos con una tolerancia de 2 muestras y, con el
transporte parado, avanza un reloj libre `origen + muestras × ppq/muestra` que no depende de
cómo se partan los bloques. Los módulos calculan su fase desde el PPQ y nunca la acumulan,
para que los loops y saltos de FL se realineen solos y el render sea determinista.

## D-009 — `ModuleSlot` · F1 · aceptada
El encendido y apagado de cada módulo lo maneja un contenedor común: crossfade lineal de
30 ms (las señales están correlacionadas, por eso es lineal y no de igual potencia), bypass
real (el módulo no se llama cuando está apagado) y, para módulos con cola, se desvanece la
entrada pero la salida sigue sonando durante `tailSeconds()`. Requisito: los módulos con cola
son aditivos (salida = entrada + wet).

## D-010 — El dry del MIX se toma después de INPUT · F1 · aceptada
INPUT funciona como trim de todo el plugin: con MIX 0 % e INPUT +6 dB, la salida sube 6 dB.
Esto concuerda con la cadena del SPEC (INPUT va antes que todo).

## D-011 — Bloques mayores que los anunciados · F1 · aceptada
FL Studio y otros hosts a veces envían bloques más grandes que los de `prepareToPlay`.
El procesador los parte en trozos del tamaño preparado. Un test verifica que la salida es
bit-idéntica con bloques de 1 a 4096 muestras preparando con 512.

## D-012 — Validadores en el CI · F1 · aceptada
- pluginval v1.0.4 (strictness 10, in-process)
- clap-validator **0.3.2**: es la última versión con binarios publicados para los 3
  sistemas; la 0.4.1 no tiene binarios
- validador oficial de VST3 compilado desde el vst3sdk `v3.8.0_build_66` (misma versión que
  trae JUCE 8.0.15) y cacheado
- auval en macOS
- En Linux también se corren pluginval y clap-validator, aunque el SPEC solo pide tests ahí.

## D-013 — Artefactos de macOS comprimidos con `ditto` · F1 · aceptada
Los artefactos de GitHub pierden los permisos de archivo, y eso rompe el `.app` del
Standalone. Cada formato de macOS se empaqueta como un `.zip` con `ditto` dentro del
artefacto, así que el dueño descomprime dos veces. Windows usa carpetas directas.

## D-014 — Tipografía provisional · F1 · aceptada
La F1 usa la sans por defecto de JUCE. La fuente OFL redondeada embebida (con números
tabulares) llega en la F7 junto con el diseño final.

## D-015 — Limitador de salida · F1 → F2
El limitador suave (techo −0.3 dBFS, apagable) no está asignado a ninguna fase en el SPEC.
Se implementa en la **F2**, cuando WAVE ya puede subir el nivel. En la F1 está marcado con
un TODO en `processChunk`.

## D-016 — Paleta: "4 colores" que en realidad son 5 · F1 · aceptada
El SPEC §11.1 dice "paleta de 4 colores", pero lista 5: fondo, superficie, acento, texto y
secundario. `Theme.h` sigue la lista (5 colores más el rojo, que solo se usa para clip).
Se interpreta que fondo y superficie son dos tonos del mismo color de base.

## D-017 — Transporte por trozo, MIDI por trozo y PPQ del host en la UI · F1 · aceptada
Hallazgos de la revisión de la F1:
- **Por trozo:** cuando un bloque del host se parte, cada trozo recibe
  `TransportState::atOffset()`, con `sampleOffset` y el inicio de compás recalculado, y la
  PPQ queda bit-idéntica a la del bloque sin partir. Los eventos MIDI se consumen en el
  trozo al que pertenecen. La precisión por muestra para ISLAND en modo MIDI se define en
  la F5.
- **Transporte detenido:** el DSP sigue con el reloj libre, pero la UI muestra la PPQ que
  reporta el host (la posición del cursor), para que coincida con FL.
- **Rampas de tempo:** la tolerancia de saltos suma *(muestras del bloque anterior ×
  diferencia de tempo)* para no marcar saltos falsos. Los módulos de la F3 deben
  **realinearse** en un salto, no reiniciarse.
- **Número de compás:** se calcula con el compás actual, así que puede ser inexacto después
  de un cambio de compás en la canción. Es solo de UI; se revisará en la F7.
- `reset()` del procesador limpia la cadena, el mixer y el transporte (el wrapper VST3 lo
  llama al detener el procesamiento).

## D-018 — La latencia de cada módulo se conserva en el bypass · F1 · aceptada
`ModuleSlot` retrasa su copia dry tantas muestras como la latencia del módulo. Con eso, el
módulo apagado mantiene la misma latencia (D-004) y el crossfade de 30 ms no produce
filtrado de peine. Los módulos con cola deben tener latencia 0, lo que se verifica con un
assert.

## D-019 — Valores neutros robustos (FMA en arm64) · F1 · aceptada
En macOS arm64, clang fusiona `inicio + intervalo × k` en una operación FMA al ajustar un
valor al paso del rango de JUCE. Así, el valor por defecto de 0 dB queda almacenado como
≈3.6e-7 dB y rompe el pass-through bit-exacto. Este fallo apareció en el CI de macOS.
**Decisión:** |dB| < 0.001 se trata como ganancia 1 exacta, y un mix a menos de 0.001 % de
0 o de 100 se trata como 0 o 1 exactos. Las dos tolerancias son inaudibles y menores que el
paso del control. Hay un test que simula ese residuo.

## D-020 — Pasada de optimización de CPU sin cambio de audio · F1 · aceptada
**Regla:** ninguna optimización puede cambiar un solo bit de la salida. Se verifica con
`tools/bench/SunwaveBench --dump`, que genera 14 escenarios deterministas:
- rampas y automatización con bloques aleatorios
- bloques más grandes que los anunciados, mono→estéreo y mono→mono
- NaN/Inf/denormales, incluida una cama densa de denormales con MIX 100 % y rampas que
  terminan en 0 dB a mitad de bloque
- un módulo latente encendiéndose y apagándose
- una cadena de 3 slots (módulo con cola, latente y simple) con fades cruzados, en mono y
  en estéreo
- un módulo guiado por PPQ con loop, y 44.1 y 96 kHz

La salida se compara byte a byte (`cmp`) contra la misma herramienta compilada sobre el
commit anterior (42b35c6). Resultado: idéntica.

Cambios:
- **Sanitize sin ramas** (`sanitizeSample`, una selección): el compilador lo vectoriza; la
  versión anterior no podía por el flujo de control. `sanitizeAndPeak` hace sanitize y la
  medición de pico en **una sola pasada vectorizada**: el máximo se calcula sobre los
  patrones de bits como enteros con signo, porque así vectoriza en SSE2 base. Se aplica una
  vez por bloque del host a la entrada y una a la salida, así que hay 2 pasadas por bloque
  en lugar de 4 por trozo. El medidor conserva su semántica anterior (pico de la entrada
  tal como llega; Inf marca clip y NaN cuenta como 0).
- **Rampas de suavizado** (`GainStage`, `DryWetMixer`, fades de `ModuleSlot`): la secuencia
  se genera una vez por muestra en trozos de 64 sobre la pila y se aplica a todos los
  canales con bucles vectorizables. Antes se recalculaba por canal, en serie.
- **`DryDelay`**: historial lineal doble en lugar de un buffer circular muestra a muestra.
  Cada bloque se resuelve con 3 copias de memoria. `write()` actualiza el estado sin copiar
  la salida. Coste O(n), u O(delay) si el bloque es más corto que el retardo.
- **Scratch compartido** en `SignalChain`: un único buffer de crossfade para todos los
  slots en lugar de uno por módulo, y mejor localidad de caché.
- **Dirty flag** en `GainStage::setTargetDb`: `std::pow` solo se llama cuando el valor
  cambia.
- Se mantienen sin cambios a propósito: el suavizador en serie (una rampa en forma cerrada
  cambiaría los bits), la precisión double del transporte y el comportamiento de los
  denormales bajo DAZ (ver `Sanitize.h`).

**Hallazgo de la revisión, corregido:** la primera versión saltaba `x *= 1.0f` en el resto
de un bloque donde una rampa terminaba exactamente en 0 dB. Bajo DAZ/FTZ esa
multiplicación anula los denormales, así que esos bits cambiaban (era inaudible, por
debajo de −750 dB, pero rompía la regla). Ahora el atajo de ganancia unitaria solo se
toma para bloques completos. Lo cubren:
- un test que compara con el algoritmo original bajo DAZ (con la mutación falla);
- el escenario de denormales densos del volcado dorado (con la mutación difiere en
  860 bytes).

## D-021 — Sobremuestreo FIR de fase lineal en lugar de IIR · F2 · aceptada por el dueño
**Medido:** con el IIR polifásico de JUCE (4×, 4.4 muestras de latencia), mezclar la señal
original con la procesada al 50 % cancela −6 dB a 15 kHz y −15 dB a 18 kHz, por la fase no
lineal. Con FIR equiripple de fase lineal el error es de 0.00 dB en toda la banda, con un
rizado de ±0.01 dB.

**Decisión:** FIR de máxima calidad para 2× y 4×. JUCE da 49 y 59.5 muestras de latencia;
se rellenan con un retardo entero al ritmo sobremuestreado (sin Thiran) hasta **60
muestras**, que son 1.25 ms a 48 kHz e independientes del sample rate. Con eso la latencia
es constante (D-004) y entera, y la señal original queda alineada de forma exacta.

## D-022 — Mono Bass como interruptor, activado por defecto · F2 · aceptada por el dueño
El SPEC pide graves siempre mono por debajo de 120 Hz, pero entonces WIDTH al 100 % no podría
ser un null exacto (D-001). Se resuelve con un interruptor "Mono Bass", activado por
defecto, que filtra el side con LR4 a 120 Hz. El null de D-001 se define con Mono Bass
apagado (o con WIDTH apagado).

## D-023 — Módulos nuevos apagados al cargar · F2 · aceptada por el dueño
WAVE, TONE y WIDTH arrancan apagados: el plugin recién cargado es transparente (salvo el
limitador, que solo actúa por encima de −1 dBFS). Los valores de partida se definen con las
escenas (F6).

## D-024 — Curvas, antialiasing y auto-gain de WAVE · F2 · aceptada
- **Curvas:** g(u) = (f(u+b) − f(b)) / f′(b), así que el silencio sigue siendo silencio y la
  ganancia de pequeña señal es 1.
  - Warm: tanh con asimetría interna (b₀ = 0.35), lo que da armónicos pares.
  - Round: clip cúbico seguido de un pasa-bajos que baja con el drive
    (5 kHz × 2^(−drive/12)).
  - Fold: plegado senoidal.
  - Glass: Chebyshev T2–T6 con pesos de campana (0.50, −0.30, −0.40, −0.15, 0.25). Los
    signos se buscaron para controlar el pico: +0.6 dB frente a +4.9 dB si fueran todos
    positivos.
- **Glass sin aliasing por construcción:** genera los armónicos desde una copia limitada a
  fs_os/12 y normalizada por una envolvente con hold, así que el timbre no depende del nivel.
  El hold se renueva con picos dentro del 0.5 %; antes, con igualdad exacta, la envolvente
  hacía un diente de sierra cada 20 ms que generaba ruido.
- **ADAA de primer orden** en Warm, Round y Fold. Mientras Symmetry está en rampa, el bias
  se actualiza por muestra con ADAA de función variable; antes saltaba cada 64 muestras y
  producía clicks.
- **Aliasing medido a 4×** (peor caso con fundamentales primas de 1, 3, 7 y 10 kHz a
  −6 dBFS):

  | Drive | Warm | Round | Fold | Glass |
  |---|---|---|---|---|
  | +12 dB | −55 dB | −68 dB | −83 dB | −87 dB |
  | +24 dB | −37 dB | −59 dB | −48 dB | −87 dB |

  El test usa estos valores con 3 dB de margen. Warm a +24 dB sobre 3 kHz es casi una onda
  cuadrada: queda pendiente evaluar ADAA2 o un modo 8× (ROADMAP F9). A 2× con drive alto el
  aliasing de Fold es fuerte (−13 dB a 7 kHz), por eso 4× es el valor por defecto.
- **Auto-gain:** una tabla estática generada (`SunwaveBench --gen-autogain`, ruido rosa a
  −22 dBFS RMS, curva × symmetry × drive) más un ajuste adaptativo feed-forward: RMS de
  entrada frente a RMS procesado (después del bloqueador de DC y antes de Tone), ventanas de
  400 ms, enlazado en estéreo, ±6 dB, con 50 ms de suavizado. La tabla sola fallaba en
  material real (Round +2.2 dB, Warm −3.7 dB); con el ajuste queda dentro de ±1.5 dB en
  4 curvas × 5 drives × 4 fuentes.
- **Mezcla interna de WAVE** al ritmo sobremuestreado. Con Mix 0 % el motor se detiene y el
  bypass del `ModuleSlot` interno da un null exacto alineado con la latencia.
- **Cambio de factor 2× / 4×:** el motor nuevo se calienta (latencia + 64 muestras,
  contadas por muestra) y luego hace un crossfade de 30 ms. La latencia no cambia.

## D-025 — Limitador de salida · F2 · aceptada
- Techo de −0.3 dBFS en pico de muestra, sin lookahead (no añade latencia).
- Envolvente de pico enlazada en estéreo, con ataque instantáneo y release de 80 ms.
- Rodilla suave de −1 dBFS al techo: |salida| ≤ techo siempre.
- Por debajo de la rodilla es bit-exacto. Activado por defecto y apagable, con un fade de
  30 ms.
- No limita el pico entre muestras (true peak): queda anotado para la F9.

## D-026 — Invariancia ante la partición de bloques y tiempo musical por slot · F2 · aceptada
- Las actualizaciones de coeficientes por trozo (WAVE cada 64 muestras sobremuestreadas,
  TONE cada 16) ocurren en posiciones **absolutas** de muestra.
- El fade de `ModuleSlot` usa una posición entera: g = pos / longitud. Antes, la fórmula
  inicio + paso·(i+1) dependía de la partición a nivel de ulp; el cambio es de −134 dB como
  máximo.
- Cada slot de la cadena recibe el transporte desplazado hacia atrás por la latencia de los
  slots anteriores (`atOffset(−upstream)`). Así un efecto sincronizado al tempo después de
  WAVE cae en el beat exacto cuando el host compensa la latencia.
- **Comparación con la Fase 1** (`SunwaveBench --dump-dir --shift-automation`, contra
  222286d):
  - 10 de 14 escenarios son idénticos byte a byte.
  - 3 difieren solo a nivel de ulp (≤ −134 dB), por el nuevo fade de `ModuleSlot`.
  - 1 difiere solo en denormales (1e-40).
  - Sin el desplazamiento, los escenarios con automatización después de la etapa latente
    difieren por el corrimiento esperado de 60 muestras.
