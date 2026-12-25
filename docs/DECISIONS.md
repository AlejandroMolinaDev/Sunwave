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
muestras**, que son 1.25 ms a 48 kHz e independientes del sample rate. Dentro de esas 60
están también las 2 muestras sobremuestreadas del propio motor (ADAA + compensación, D-024). Con eso la latencia
es constante (D-004) y entera, y la señal original queda alineada de forma exacta.

## D-022 — Mono Bass como interruptor, activado por defecto · F2 · aceptada por el dueño
El SPEC pide graves siempre mono por debajo de 120 Hz, pero entonces WIDTH al 100 % no podría
ser un null exacto (D-001). Se resuelve con un interruptor "Mono Bass", activado por
defecto, que filtra el side con LR4 a 120 Hz (HP4) y pasa el mid por el allpass LR4
equivalente (LP4 + HP4). Así mid y side conservan la misma fase por encima del cruce: una
señal solo en L sigue solo en L (< −60 dB en R desde 1 kHz); antes el side giraba ~20°. El null de D-001 se define con Mono Bass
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
  - Glass: Chebyshev T2–T6 con pesos de campana de magnitud (0.50, 0.30, 0.40, 0.15, 0.25),
    con signos (+, −, +, −, −) elegidos por búsqueda exhaustiva. Los signos solo cambian la
    fase de cada armónico, pero deciden dos cosas:
    - **DC al final de las notas:** los términos pares tienen parte constante (T2(0) = −1,
      T4(0) = 1, T6(0) = −1). Un seno a fondo de escala no tiene DC, pero mientras la señal
      está por debajo de la envolvente retenida (decaimientos, final de nota) queda un
      offset de hasta |w2 − w4 + w6| · amount · envolvente, que el bloqueador de DC convierte
      en un "golpe" grave. Con los signos anteriores (0.50, −0.30, −0.40, −0.15, 0.25) eran
      1.15: tras una nota de 0.5 a +18 dB quedaba una cola de 0.54. Ahora son 0.15 (0.07 en
      ese caso; peor caso durante un decaimiento 0.44).
    - **Pico:** +1.3 dB a amount 0.5 y +3.9 dB a amount 1 (antes +0.7 / +3.1 dB; todos
      positivos daría +5.1 / +8.3 dB).
  - Warm y las curvas asimétricas también generan DC proporcional al nivel (como cualquier
    saturador asimétrico; ≈ tanh(b)). El bloqueador de 5 Hz lo quita, y al final de una nota
    deja una cola infrasónica de esa magnitud (0.33 con +18 dB sin auto-gain). Es el
    comportamiento esperado y queda documentado.
- **Glass sin aliasing por construcción:** genera los armónicos desde una copia limitada a
  fs_os/12 y normalizada por una envolvente con hold, así que el timbre no depende del nivel.
  El hold se renueva con picos dentro del 0.5 %; antes, con igualdad exacta, la envolvente
  hacía un diente de sierra cada 20 ms que generaba ruido.
- **Glass:** el hold dura 50 ms (más que un periodo hasta 20 Hz) y la envolvente se limita a
  +24 dBFS, así que una muestra basura se recupera en menos de 0.5 s.
- **ADAA de primer orden** en Warm, Round y Fold. Mientras Symmetry está en rampa, el bias
  se sigue muestra a muestra con ADAA de función variable. La decisión se toma por muestra
  (si el valor difiere del del trozo), no por trozo: antes, una rampa que terminaba dentro de
  un trozo partido por el host dejaba un G1 inconsistente (click de 0.3 y dependencia de la
  partición, hallazgo del revisor).
- **Compensación de la caída de agudos del ADAA:** para contenido lineal ADAA1 es un promedio
  de 2 muestras (|H| = cos(ω/2): −4 dB a 20 kHz a 2×). Un FIR simétrico de 4 coeficientes
  [a, b, b, a] (b = 0.5 − a, a calculado en `prepare` para la respuesta más plana hasta
  min(20 kHz, 0.45 fs)) lo compensa con fase lineal. Así el retardo total del motor es
  exactamente 2 muestras sobremuestreadas, y el camino seco interno de WAVE es un retardo
  puro de 2. Respuesta a −60 dBFS hasta 18 kHz (antes −0.6 / −1.6 dB):
  - ±0.1 dB a 4×.
  - A 2×: ±0.30 dB a 48 kHz (medido) y ±0.41 dB a 44.1 kHz (calculado; el test de
    coherencia corre a 48 kHz).
  - La latencia natural de cada motor (filtros + 2 muestras internas) es 50 a 2× y 60 a 4×.
    Un test comprueba que cabe en las 60 constantes a los 6 sample rates.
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
  - La medición mide lo que se oye: las dos señales pasan por un pasa-altos de 20 Hz (solo en
    la medición), así que las colas infrasónicas de DC no cuentan.
  - Cada muestra cuenta como máximo +24 dBFS (el nivel legítimo más alto).
  - Un pico aislado (una muestra por encima de +12 dBFS y 20 dB por encima de la potencia de
    entrada de los últimos ~50 ms) pausa la medición 10 ms, con el ringing del sobremuestreo.
    Sin esto, una sola muestra basura llevaba el ajuste a su tope (+2.6 dB durante 0.5 s);
    ahora son +0.4 dB y bajando.
  - Una señal fuerte sostenida no es un pico y se sigue midiendo. Una primera versión
    pausaba con cualquier muestra por encima de +12 dBFS, y con INPUT alto el ajuste quedaba
    congelado para siempre (hallazgo de la segunda revisión).
- **Mezcla interna de WAVE** al ritmo sobremuestreado. Con Mix 0 % el motor se detiene y el
  bypass del `ModuleSlot` interno da un null exacto alineado con la latencia.
- **Cambio de factor 2× / 4×:** el motor nuevo copia el estado del ajuste adaptativo, se
  calienta 200 ms (más la latencia, contadas por muestra) para que su bloqueador de DC se
  asiente, y luego hace un crossfade de 30 ms. La latencia no cambia. Antes, con 64 muestras
  de calentamiento, quedaba un golpe de DC (−25 dBFS) y una caída de 1.6 dB (hallazgo del
  revisor). Ahora, con Warm a +24 dB y Symmetry +1, el DC es < 2·10⁻³ y el nivel ±0.25 dB.
  Si se vuelve al factor anterior durante el calentamiento, el cambio se cancela, porque
  todavía no se oyó nada.
- **Cambios de curva:** se encolan y empiezan en el siguiente límite absoluto de trozo, uno
  a la vez: un segundo cambio durante los 30 ms del fade espera a que termine, en vez de
  cortar la curva más antigua. La curva nueva arranca con su propio auto-gain.
- **Morph se aplica a cada curva antes del crossfade de curva,** incluida Round, donde suma
  morph · (agRound − agCur) · round, que es exactamente 0 con las ganancias asentadas. Antes,
  al cambiar a Round con Morph alto, la curva vieja perdía su Morph de golpe: un click de
  m · (vieja − Round), anterior a la revisión (hallazgo de la segunda revisión).
- **ADAA tras una rampa:** la primera muestra que vuelve a la curva del trozo recalcula G1
  (paso de función variable), también entre trozos. Si Symmetry vuelve exactamente al valor
  del trozo, ya no queda un G1 de la curva anterior.
- **Mix 0 %:** el slot interno se apaga en cuanto llega el valor 0 (decidido por el objetivo,
  no al asentarse el suavizado). Su fade de 30 ms cubre la rampa de 20 ms del mix, así que
  el resultado no depende de la partición.

## D-025 — Limitador de salida · F2 · aceptada
- Techo de −0.3 dBFS en pico de muestra, sin lookahead (no añade latencia).
- Envolvente de pico enlazada en estéreo, con ataque instantáneo y release de 80 ms.
- Rodilla suave de −1 dBFS al techo: |salida| ≤ techo siempre.
- Por debajo de la rodilla es bit-exacto. Activado por defecto y apagable, con un fade de
  30 ms.
- El pico actual siempre cuenta entero (el techo se cumple con cualquier entrada); solo la
  parte retenida de la envolvente se limita a +24 dBFS, así que tras una muestra basura el
  limitador se recupera como tras un pico de +24 dBFS (≈ 0.25 s).
- Va antes de OUTPUT: con OUTPUT por encima de 0 dB la salida puede pasar de −0.3 dBFS. Es
  intencional (OUTPUT es el control final del usuario) y queda en la guía.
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
  - Con desplazamiento negativo se conserva `jumped`: el audio retrasado también ve el
    salto o el loop.
  - La línea de compás se busca en la cuadrícula actual, hacia atrás o hacia adelante, lo
    que también funciona tras un cambio de compás.
  - La posición alrededor de un salto o loop se resolvió en la F3 (D-028). El MIDI se resolvió
    en la F5 (D-033).
- Decisiones por muestra o en límites absolutos también en: rampas de Symmetry, cambios de
  curva, TONE al volver al bypass (solo en el límite del intervalo; si una ganancia empieza a
  moverse a mitad de intervalo, arranca ahí con coeficientes planos), WIDTH identidad y
  limitador apagado. El test "Parameter changes at odd positions" lo cubre con cambios en
  posiciones impares y particiones aleatorias, de 1 y de 61 muestras.
- **Comparación con la Fase 1** (`SunwaveBench --dump-dir --shift-automation`, contra
  222286d, módulos y limitador apagados, salida compensada por latencia):
  - 9 de 14 escenarios son idénticos byte a byte.
  - 3 difieren solo a nivel de ulp (≤ −133.6 dB), por el nuevo fade de `ModuleSlot`.
  - 2 de los que inyectan valores especiales difieren solo en las muestras FLT_MAX (y sus
    ecos), que ahora se recortan a ±1000 (+60 dBFS). En las demás muestras son idénticos, o
    difieren solo en denormales (1e-40).
  - `--shift-automation` mueve cada evento posterior a INPUT por la latencia que añade la
    Fase 2 (la total menos la de los módulos de test, que ya existían en la Fase 1). Una
    versión anterior la leía antes de `prepare` (valía 0) y sumaba también la de los módulos
    de test: eso producía diferencias de −30 dB que no eran del plugin.
  - Sin el desplazamiento, los escenarios con automatización después de la etapa latente
    difieren por el corrimiento esperado de 60 muestras.

## D-027 — Puntos de identidad robustos a residuos de float (arm64) · F2 · aceptada
**Problema:** el null de TONE a 0 dB / 0 dB falló dos veces en macOS (Apple Silicon) y nunca
en Linux ni en Windows. En arm64 el compilador fusiona en una FMA el ajuste al paso de JUCE
(`start + interval · n`). Con Sunlight (−6…+6 dB, paso 0.01) el valor por defecto llega como
−1.34·10⁻⁷ en lugar de 0, así que TONE nunca entraba en su bypass bit-exacto. No se oye,
pero rompe la promesa de null (D-001) y gasta CPU. Se reprodujo en x86 compilando con
`-mfma -ffp-contract=fast`.

**Alternativas:**
- **A (elegida):** en el procesador, los valores a menos de 10⁻⁴ (dB o %) de un punto de
  identidad pasan a ser exactamente ese punto: Sunlight y Air en 0, Width en 100 % y Morph
  en 0. Es lo mismo que ya hacían MIX y las ganancias en la Fase 1 (`mixFromPercent`,
  `GainStage`). Funciona con cualquier CPU y cualquier host, y no toca ningún otro valor (la
  comparación con la Fase 1 sigue idéntica).
- **B:** quitar el paso de los rangos, o compilar con `-ffp-contract=off`. Lo primero cambia
  la resolución de los controles. Lo segundo solo arregla nuestra build, no los valores que
  envían los hosts, y cuesta velocidad.

**Test:** "Identity values stay bit-exact with float residues" inyecta los residuos de arm64.
Sin el arreglo falla igual que en macOS.

## D-028 — Tiempo exacto alrededor de loops y saltos · F3 · aceptada
- El audio que llega a TIDE salió del input 60 muestras antes. `TransportState` recuerda la
  línea musical anterior al último salto o vuelta de loop, y `ppqAt()` la usa para las
  muestras que se tocaron en ella. Medido con vueltas de loop en mitad de un bloque y con
  bloques de 32 y 480: error < 10⁻⁹ de negra.
- **TIDE en sync** es función pura del PPQ, sin acumular. Todas las formas tienen la cresta
  en el golpe. El ataque de Dembow (3 ms) **termina** en el golpe, para no comerse el ataque
  del synth. Los ciclos de compases cuentan compases, así que siguen en el tiempo fuerte en
  cualquier métrica.
- **TIDE libre (Hz) y los LFO de BREEZE** sí acumulan fase, porque con fase = tiempo × Hz
  mover Rate daría saltos enormes. Se anclan a la posición de la canción:
  - TIDE, al empezar, saltar o dar la vuelta al loop.
  - BREEZE, solo al empezar la reproducción: un chorus que saltara en cada loop haría ruido.
    Se ancla a la línea nueva (`currentLinePpq`), sin importar cuánto estuvo parado el host.
  - En los dos casos, dos renders desde el mismo punto son idénticos.
- Un salto de fase, o un cambio de forma, de Rate o de compás, se cubre con un puente de 5 ms.
- En ciclos de compases, el Swing empieza a contar en cada barra. En compases impares (5/8,
  7/8) la última corchea queda recta, así que el tiempo fuerte nunca se retrasa.
- Límite conocido: con dos saltos en menos de 60 muestras solo se recuerda el último.
- Con otra partición de bloques TIDE coincide a < 10⁻⁶, no bit a bit: el host da su posición
  una vez por bloque y el último bit de ese número depende de dónde cae. BREEZE sí es
  bit-idéntico.

## D-029 — Destinos de TIDE · F3 · aceptada
- **Wave:** WAVE va antes que TIDE en la cadena, así que el procesador mueve su Drive con un
  LFO gemelo, evaluado a la hora musical del audio que está dentro de WAVE. El motor lo lee
  una vez cada 64 muestras sobremuestreadas, en posiciones absolutas. El auto-gain sigue al
  drive modulado.
- **El LFO gemelo corre siempre que TIDE está encendido,** así que en modo libre no pierde la
  fase. Con el drive modulado, el auto-gain y Symmetry se deslizan en 20 ms.
- **Depth** es la profundidad global que pide el SPEC (11.2): multiplica los 4 destinos.
- **Filter a 0 %** durante 100 ms saca el filtro del camino; una automatización que cruza el
  0 no lo abre. Con todas las profundidades en 0, TIDE es un
  null bit-exacto. Los coeficientes se calculan por muestra, sin escalones.
- **Volume** solo atenúa y **Pan** es de potencia constante.
- **Dembow** reparte 3-3-2 en 8 pasos por ciclo: con Rate en 1/2 (el valor por defecto) son
  semicorcheas, y otros Rate dan el patrón más lento o más rápido.

## D-030 — BREEZE: interpolación sinc y Sway sobre toda la señal · F3 · aceptada
- **Interpolación:** el SPEC propone Hermite o all-pass. Se usa un sinc de 16 puntos con
  ventana Kaiser (512 fases interpoladas), porque es plano hasta 12 kHz con error < 5·10⁻⁴ y
  no zumba al mover el retardo: < −80 dB fuera de la zona del tono a 440 Hz, 3 kHz y 9 kHz.
- **Sway** mueve toda la señal, también la parte directa, y no depende de Mix: con Mix en 0 %
  es un vibrato de cinta puro. Mientras está activo retrasa el sonido hasta la amplitud del
  vaivén (0 a 23 ms en el extremo de 25 cents a 0.2 Hz).
- **Spread** reúne anchura, detune y velocidades distintas por voz. El detune es modulado, no
  un cambio de afinación fijo.
- La excursión de cada voz se limita a 3 ms, así que las voces quedan entre 5 y 25 ms. La
  deriva lenta es un hash de su número de ciclo.
- Mix y Pan usan seno y coseno: la raíz cuadrada tiene pendiente infinita en los extremos y
  daba un click al llegar a 100 %.
- **Encendido:** el módulo corre 65 ms en silencio para llenar sus líneas de retardo, y luego
  entra con el fade de 30 ms (`Module::warmUpSamples`). Sin eso, encenderlo sobre una nota daba
  un click de 0.3 y un hueco. Al entrar, los valores que cambiaron apagado se aplican de golpe.

## D-031 — ECHO y SHORE son aditivos · F4 · aceptada
- Mix es el nivel del efecto y la señal directa nunca se toca (salida = entrada + efecto). Así
  Mix 0 % es un null bit-exacto y, al apagar el módulo, la cola termina sola.
- **Modos de ECHO:** Clean, Tape y Dub son juegos de valores (filtros, saturación, wow,
  spring), no motores distintos. Cambiar de modo desliza de uno a otro sin cortes, y SUNSET
  podrá recorrer el camino de Clean a Tape.
- **Tiempo:** Clean cruza a la posición nueva con un fade de 30 ms. Tape y Dub deslizan, como el
  motor de una cinta. Se compensa el retardo del filtro del lazo, así que la tercera
  repetición sigue a ±1 muestra.
- **Send to SHORE:** ECHO publica la parte de las repeticiones que no se envía, y SHORE la
  resta de su entrada.
- **SHORE:** FDN de 8 líneas (Hadamard), 4 difusores por lado, reflexiones tempranas y decay
  en dos bandas. RT60 medido dentro de ±15 % en los 4 espacios. El nivel se normaliza según el
  decay, para que alargarlo no suba el volumen.
- **Cambio de espacio:** la reverb baja a 0 en 40 ms, se vacía y vuelve con el espacio nuevo.
- **Ducking:** detector de pico de la entrada; actúa entre −40 y −12 dBFS, con 5 ms de ataque
  y 120 ms de release.
- Vaciar segundos de audio pararía el hilo de audio, así que las líneas de retardo se
  "olvidan" en tiempo constante: lo anterior al reset se lee como silencio.
- La cola que se informa al host es 0 con los módulos apagados.

## D-032 — Encendido y apagado de los módulos con cola · F4 · aceptada
La primera versión bajaba la entrada del módulo al apagarlo. Eso soltaba el ducking (el efecto
subía hasta 18 dB al apagarlo), descuadraba el envío a SHORE y cortaba la cola en seco
(hallazgos del revisor). Ahora:
- El módulo recibe siempre la señal completa, más dos ganancias por muestra: `feed` (lo que
  entra al efecto) y `level` (lo que sale).
- La cola se apaga con un fade en su último cuarto (5 s como máximo) y termina en una muestra
  exacta. Si se alarga Decay mientras suena, la cola se alarga.
- El nivel de SHORE se toma antes de las ganancias de decay: cambia menos de 3 dB entre 0.4 y
  3 s.
- Tape oscila alrededor de su tiempo, no por detrás. Clean sigue las rampas de tempo
  deslizando, porque los crossfades encadenados hacían un peine.

## D-033 — ISLAND · F5 · aceptada
- **Resonadores:** 4 voces × 8 modos por rotación compleja. Cambiar la afinación conserva el
  estado, así que no hay clicks. Parciales (los tests los comprueban a ±6 cents):

  | Modelo | Parciales |
  |---|---|
  | Steel | 1 : 2.002 : 3.007 : 4.016 : 5.03 … (casi armónico, algo estirado) |
  | Marimba | 1 : 3.9 : 9.2 : 16.2 … |
  | Kalimba | 1 : 2.76 : 5.4 : 6.27 … |
  | Bamboo | 1 : 2.98 : 4.95 : 6.9 … (tubo cerrado, impares) |

- **Follow** usa YIN sobre una copia a ~16 kHz, con el análisis repartido entre muestras
  (costo constante). El golpe suena al instante con la última afinación, y se corrige en unos
  50 ms, cuando dos lecturas coinciden. Esperar la nota se oiría como un eco.
- **Key** lleva la nota detectada a la nota más cercana de la escala. Si la fuente es
  polifónica (unos 60 ms sin altura clara), abre 4 notas que resumen la escala. Follow cae al
  mismo acorde, como pide el SPEC.
- **MIDI:** los eventos llevan marca de tiempo y se leen con el retraso del audio (60
  muestras). El resultado es bit-idéntico con cualquier bloque. Con más de 4 notas ganan las
  últimas.
- **Listen:** el hilo de audio solo copia hasta 8 s de entrada. El análisis (perfil de alturas
  contra los 24 perfiles mayores y menores) corre en el hilo de mensajes. Solo distingue mayor y
  menor; los modos y pentatónicas se eligen a mano.
- **Correcciones de la revisión:**
  - Los ataques se comparan con el **máximo** de la envolvente de hace 8 a 30 ms. Contra un
    promedio se perdían las semicorcheas repetidas; contra un solo valor de 12 ms antes, el
    batido de un acorde sostenido contaba como golpe (hasta 98 en 10 s). Entran 22 o más de 24
    semicorcheas entre 95 y 130 BPM. Límite: notas largas que se pisan casi enteras no golpean
    todas; se compensa con Sensitivity.
  - El golpe va a las voces abiertas en ese instante, a fuerza completa. Antes de reconocer la
    primera nota espera (una sola vez) para no tocar un acorde ajeno.
  - Las teclas se siguen en todos los modos: al pasar a MIDI suenan las que ya estaban abajo.
    Con más de 4, al soltar una vuelve la anterior.
  - Brightness cambia el color y ya no el volumen (de 17 a menos de 7 dB).
- **Límites conocidos:** Follow reconoce de 55 Hz a 1.5 kHz. Listen puede dar la tonalidad
  relativa en progresiones ambiguas (por ejemplo Am–F–C–G): se corrige a mano.

## D-034 — Macros, SOURCE, escenas y SEA · F6 · aceptada
- **SUMMER** multiplica las mezclas de ISLAND, BREEZE (y Sway), ECHO, SHORE y SEA y la
  profundidad de TIDE por s^1.4. Al 100 % suena lo que marcan las perillas.
- **Compensación:** entre 30 y 100 % se mantiene la sonoridad del 100 % (medido en las 8
  escenas: menos de 2 dB). Por debajo de 30 % se desvanece, para que 0 % sea un null exacto
  (con WAVE apagado y TONE y WIDTH neutros, D-001).
- **SUNSET** oscurece desde tu sonido: tilt hasta −9 dB, agudos −9 dB, Clean hacia Tape, más
  wow, SHORE hasta 1.6 veces más larga y más amortiguada, BREEZE a mitad de velocidad y más
  profundo. Glass pasa a Warm en el 50 %. Actúa aunque TONE esté apagado. El centroide baja en
  cada paso de 20 % en 3 escenas con pluck y acordes.
  Como el tilt sube los graves tanto como baja los agudos, lleva una compensación de −6.5 dB: el
  volumen cambia menos de 2 dB.
- **Una sola curva de macros** para todas las escenas. El SPEC habla de curvas por escena: cada
  escena fija la posición de SUMMER y SUNSET, y así las macros se comportan siempre igual.
- **SOURCE** (los valores visibles no cambian):

  | Perfil | Qué cambia |
  |---|---|
  | Pluck | ISLAND +15 % sensible, ECHO +15 %, pre-delay +12 ms |
  | Keys | Drive ×0.7, BREEZE ×0.85, reverb ×0.8 |
  | Pad | ISLAND también simpático, Spread ×1.3, TIDE el doble de lento, reverb ×1.4 |
  | Lead | Ducking +5 dB (ECHO) y +4 dB (SHORE), BREEZE ×0.6 |
  | Guitar | Pasa-altos a 75 Hz, Fold y Glass suenan como Warm, Clean suena como Tape |
  | Vocal | Fold y Glass suenan como Warm, Follow suena como Key, de-esser (−10 dB máx.), aunque TONE esté apagado |

- **Escenas y presets** no tocan lo que es de la canción: INPUT, OUTPUT, KEY, SCALE y LIMITER,
  ni los parámetros bloqueados. Abrir un proyecto no vuelve a aplicar su escena.
- **SEA:** ruido por hash de la posición y variaciones por hash del número de ola: el mismo
  punto de la canción suena siempre igual.
- **BREEZE** calcula sus LFO cada 16 muestras e interpola: de 1.4 % a 1.0 % de CPU, con los
  mismos tests de zumbido y afinación.
- **Proyectos anteriores a la F6** se abren con SOURCE en Pluck (no hay perfil neutro): ECHO e
  ISLAND suben un 15 % y el pre-delay 12 ms.
- **Play y saltos** con SEA sonando: el mar se desliza al nuevo punto en unos 50 ms.

## D-035 — Ventana final, presets y MIDI Learn · F7 y F8 · aceptada
- **Base de 1008×560** (1.8:1), de 75 a 200 %. Todo se dibuja con vectores y una sola
  transformación, así que es nítido a cualquier escala.
- **Fuente:** Nunito (SIL OFL), Regular y Bold, embebida. No tiene estrellas ni flechas: se
  dibujan como formas.
- **Tema y favoritos** son preferencias globales, en un archivo aparte del proyecto. La escala de
  la ventana sigue en el proyecto (D-002).
- **El menú de presets es un navegador** en la columna derecha, no una ventana emergente: varios
  DAW tratan mal las ventanas extra de un plugin.
- **Escena o preset, nunca los dos:** cargar un preset pone SCENE en None, y aplicar una escena
  cambia el nombre del preset.
- **Qué guarda un preset de usuario:** todo menos INPUT, OUTPUT, KEY, SCALE, LIMITER y SCENE. Los
  archivos `.sunwave` son XML con versión. Borrar un preset lo manda a la papelera.
- **A/B** compara sonidos completos, escena incluida. El proyecto guarda solo el que suena.
- **Identidad del preset:** origen (fábrica, usuario o escena) y nombre, porque un archivo del
  usuario puede llamarse igual que uno de fábrica. Guardar y cargar proyectos puede ocurrir en
  otro hilo: el nombre pasa por un buzón con mutex, y la lista solo la toca el hilo de mensajes.
- **La carpeta de presets** se lee al abrir la ventana, no al escanear el plugin.
- **Revisión de cierre:** 1 bloqueante (abrir un proyecto con la ventana abierta reaplicaba la
  escena sobre los ajustes), 4 importantes y 12 menores, todos corregidos o documentados.
- **Bloqueos y MIDI Learn** se guardan en el proyecto. El hilo de audio solo anota el valor de cada
  controlador en atómicos; el hilo de mensajes mueve el parámetro a 30 Hz. Sirve para tocar, no para
  automatización exacta a la muestra.
- **Comprobación automática de la ventana** en los 3 temas: ningún control se solapa, se sale o
  carece de tooltip, y todos los parámetros cambian algo visible.
- **Nombres:** se evitó el ejemplo del SPEC §9 que lleva una marca de piano; el preset es "Cabana
  Electric".

## D-036 — Rendimiento y cuestiones de audio abiertas · F9 · aceptada
- **Sobremuestreo propio** (`core/dsp/FirOversampler.h`): los mismos filtros que JUCE, aplicados
  coeficiente a coeficiente sobre 32 muestras. La salida es idéntica bit a bit (test y volcado de 14
  escenarios) y WAVE a 4× cuesta entre un 36 y un 52 % menos.
- **CPU** (48 kHz, buffer 128, un núcleo Xeon a 2.3 GHz):

  | Caso | Antes | Ahora | Objetivo |
  |---|---|---|---|
  | Escena más pesada (Beach Day) | 4.6 % | 3.9 % | < 4 % |
  | Resto de escenas | 2.5–4.0 % | 2.4–3.3 % | < 4 % |
  | Todo encendido, WAVE 4× | 6.9 % | 5.7 % | < 8 % |

- **8× y ADAA2 para Warm y Fold: descartados.** La latencia natural a 4× ya ocupa las 60 muestras
  constantes (D-026), así que 8× obligaría a cambiar la latencia de todos los proyectos y casi
  duplicaría el costo de WAVE. El aliasing alto aparece solo con drive cerca de +24 dB sobre notas
  muy agudas (D-024). No se implementó un prototipo: es una decisión por costo, no por medición.
- **Limitador de pico real: descartado.** Medido con una simulación de la curva: hasta +0.9 dBTP con
  sierras y acordes; con ruido blanco o tonos de 12 kHz, de +2.4 a +4.9 dBTP. Evitarlo exige
  lookahead (más latencia), y dentro de un mixer en coma flotante no recorta. El limitador del
  máster se encarga.
- **Paquetes:** un zip por sistema con todos los formatos, el LEEME y la guía. Sin instaladores: eran
  opcionales, y sin certificado de firma Windows y macOS mostrarían avisos igualmente.
- **Versión 0.9.0.** Pasa a 1.0 cuando el dueño confirme que funciona en FL Studio.

## D-037 — Rediseño visual · después de la F9 · aceptada
El dueño pidió una interfaz más cuidada, sin cambiar el audio ni los controles y sin gastar más.
- **Dirección:** moderna y expresiva, con carácter de playa: fondo arena, dos tarjetas claras,
  pantallas y perillas en azul petróleo y un solo acento coral. Sin texturas, sombras ni biseles.
- **Jerarquía:** a la izquierda lo principal (macros, escena, tonalidad, niveles) y a la derecha el
  módulo elegido. Los presets pasan a la cabecera.
- **Cambia respecto al SPEC §11:** más tonos por tema que los cuatro originales, esquinas
  redondeadas, las ocho pestañas en una fila en el orden de la señal y las cinco perillas de WAVE
  en una línea.
- **Vectores en vez de imágenes guardadas:** guardar la ventana como imagen costaría de 2 a 9 MB y se
  vería borrosa en escalas intermedias.
- **Costo medido** (CPU por fotograma en µs, mejor de tres pasadas alternadas, Linux):

  | Caso | 1×: antes | 1×: ahora | 2×: antes | 2×: ahora |
  |---|---|---|---|---|
  | En reposo | 15 | 15 | 15 | 15 |
  | Medidores | 51 | 29 | 85 | 31 |
  | Medidores y visor de WAVE | 396 | 263 | 864 | 593 |
  | TIDE sonando | 198 | 75 | 423 | 86 |
  | Mover una perilla | 96 | 76 | 132 | 133 |
  | Mover SUMMER | 78 | 74 | 157 | 155 |
  | Cambiar de pestaña | 793 | 634 | 1496 | 1456 |
  | Ventana completa | 2215 | 1872 | 4688 | 4297 |

  Con la ventana quieta no se repinta nada. Memoria por ventana: 2847 KB (antes 2866).
- **Límite de la medida:** es el dibujado por software de Linux. En Windows y macOS JUCE dibuja con
  el sistema, así que allí las cifras serán otras.
