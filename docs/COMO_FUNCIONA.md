# Cómo funciona Sunwave

Esta guía explica la teoría de cada módulo, con lo justo de matemáticas. Los detalles y las
mediciones están en [`DECISIONS.md`](DECISIONS.md).

## 1. La cadena

```mermaid
flowchart LR
    IN[INPUT] --> HP["Pasa-altos<br/>(solo Guitar)"] --> W[WAVE] --> I[ISLAND] --> B[BREEZE] --> T[TIDE]
    T --> E[ECHO] --> S[SHORE] --> SE[SEA] --> TO[TONE] --> WI[WIDTH] --> M((MIX)) --> L[Limitador] --> OUT[OUTPUT]
    IN -. "señal seca, retrasada 60 muestras" .-> M
```

- El orden es fijo. La distorsión va primero para que los ecos y la reverb repitan un sonido ya
  coloreado, en vez de distorsionarse entre sí.
- **MIX** suma la señal seca. Como WAVE retrasa 60 muestras, la seca se retrasa lo mismo. Si no,
  al mezclar aparecería un filtro de peine.
- ISLAND, ECHO, SHORE y SEA **suman** su sonido al tuyo; no lo sustituyen.

## 2. Tiempo musical

El DAW da la posición en negras desde el inicio (PPQ). TIDE, ECHO y SEA calculan su fase a partir
de esa posición en cada muestra:

```
ppq(i) = ppq_bloque + i · BPM / (60 · fs)
fase   = fracción(ppq / duración_del_ciclo)
```

Nada se acumula. Por eso, tras un salto o un loop el movimiento cae en su sitio, y dos exports
seguidos suenan igual. Lo aleatorio tampoco usa un generador con memoria: el valor sale de una
función hash del número de ciclo.

```mermaid
sequenceDiagram
    participant DAW
    participant S as Sunwave
    DAW->>S: bloque de audio + BPM + PPQ
    S->>S: ¿el PPQ es el esperado?
    alt sí
        S->>S: sigue la misma línea de tiempo
    else salto o loop
        S->>S: cambia de línea en la muestra exacta
    end
    S->>DAW: audio procesado
```

## 3. WAVE: doblar la onda

Un *waveshaper* aplica una curva a cada muestra. Una curva recta no cambia nada; una curvada crea
armónicos.

| Curva | Función | Resultado |
|---|---|---|
| Warm | tanh(x) con asimetría | Armónicos impares y algunos pares: válvula |
| Round | x − x³/3 y un pasa-bajos que baja con el drive | Suave y oscura |
| Fold | sin(π·x/2) | La onda se pliega sobre sí misma: metálica |
| Glass | Polinomios de Chebyshev | Armónicos elegidos uno a uno: campana |

**Glass** aprovecha que Tₙ(cos θ) = cos(nθ). Si entra una senoide, el polinomio Tₙ devuelve
exactamente su armónico *n*.

**El problema del aliasing.** Los armónicos por encima de la mitad del sample rate rebotan hacia
abajo como notas falsas. Sunwave lo combate de dos formas:

```mermaid
flowchart LR
    A[48 kHz] --> U["×4<br/>FIR de fase lineal"] --> C["Curva con ADAA<br/>a 192 kHz"] --> D["÷4<br/>FIR de fase lineal"] --> F[48 kHz]
```

- **Sobremuestreo** 2× o 4×: deja sitio a los armónicos y luego los filtra.
- **ADAA** (antialiasing por antiderivada): en vez de f(x), usa la media de f entre dos muestras,
  (F(x₁) − F(x₀)) / (x₁ − x₀), donde F es la integral de f.

**AUTO-GAIN** compara el volumen que entra con el que sale y lo iguala. Así eliges la curva por su
color y no porque suene más fuerte.

## 4. ISLAND: resonadores modales

Una barra de marimba o un tambor de acero vibran en varios **modos** a la vez. Cada modo es una
senoide que se apaga: tiene frecuencia, volumen y duración. ISLAND simula hasta 4 notas con 8 modos
cada una.

Cada modo es un número complejo que gira y se encoge en cada muestra:

```
z ← z · r · e^(j·2π·f/fs) + golpe
```

`r` marca la duración y `f` la altura. Al cambiar la nota solo cambia el giro, y por eso no hay
clicks.

**Los parciales son la identidad del instrumento.** En una cuerda son 1, 2, 3, 4… En una barra no:

| Modelo | Parciales (veces la fundamental) | Por qué suena así |
|---|---|---|
| Steel | 1 · 2.002 · 3.007 · 4.016 · 5.03 … | Casi armónico, algo estirado: brillante y con batido |
| Marimba | 1 · 3.9 · 9.2 · 16.2 … | Muy separados: madera, casi una nota pura |
| Kalimba | 1 · 2.76 · 5.4 · 6.27 … | Lámina: dulce, con un toque metálico |
| Bamboo | 1 · 2.98 · 4.95 · 6.9 … | Tubo cerrado: solo impares, hueco |

```mermaid
flowchart TB
    X[Tu synth] --> DET[Detector de ataques]
    X --> YIN["Detector de altura (YIN)"]
    DET -->|Strike| EXC[Golpe]
    X -->|Sympathetic| EXC2[Excitación continua]
    YIN -->|Follow| TUN[Afinación]
    KEY[KEY + SCALE] --> TUN
    MIDI[Notas MIDI] --> TUN
    EXC --> RES["4 voces × 8 modos"]
    EXC2 --> RES
    TUN --> RES
    RES --> SUM((+))
    X --> SUM
```

- **YIN** busca el retraso con el que la onda más se parece a sí misma. Ese retraso es el periodo.
- **El detector de ataques** compara el nivel actual con el más alto de hace 8 a 30 ms. Un acorde
  sostenido late, pero no supera ese máximo, así que no cuenta como golpe.
- **LISTEN** mide cuánto suena cada una de las 12 notas y busca cuál de los 24 perfiles mayores y
  menores se parece más.

## 5. BREEZE: copias que se mueven

Cada voz es tu sonido retrasado entre 5 y 25 ms, con un retraso que cambia despacio. Mientras el
retraso crece, la copia baja de tono; mientras se acorta, sube (el efecto Doppler). Varias copias
desafinadas de forma distinta suenan como un conjunto.

El retraso casi nunca cae justo en una muestra. Para leer entre muestras se usa un filtro *sinc* de
16 puntos. Con interpolaciones más simples, el movimiento añade un zumbido.

**Wow y Flutter** son lo mismo aplicado a toda la señal: el motor de una cinta que no gira perfecto.

## 6. TIDE: la marea

Un LFO con formas musicales mueve cuatro destinos. **Dembow** reparte 8 semicorcheas en 3 + 3 + 2:

```
semicorchea  1 2 3 4 5 6 7 8
golpe        X . . X . . X .
```

La cresta cae siempre en el golpe. El paneo usa potencia constante (cos² + sin² = 1), y por eso no
cambia el volumen al moverse.

## 7. ECHO: repetición con memoria

```mermaid
flowchart LR
    X[Entrada] --> P((+)) --> D[Retraso] --> C["Carácter<br/>Tone, cinta o dub"] --> O[Repeticiones]
    C --> LIM[Limitador] --> G["Feedback"] --> P
```

Lo que está dentro del lazo se aplica otra vez en cada vuelta. Por eso en Tape cada repetición es
más oscura que la anterior. El limitador del lazo impide que se descontrole con Feedback al 95 %.

**Ducking:** un seguidor mide tu nivel y baja el eco mientras tocas. SHORE y SEA usan el mismo.

## 8. SHORE: una red de ecos

Una reverb son miles de ecos tan juntos que se funden. SHORE usa una **FDN** (red de retrasos
realimentada):

```mermaid
flowchart LR
    X[Entrada] --> PD[Pre-delay] --> DIF[Difusores] --> SUMA((+))
    SUMA --> L["8 retrasos de<br/>duraciones distintas"] --> DEC["Decay por bandas"] --> H["Matriz de Hadamard"] --> SUMA
    L --> OUT[Salida estéreo]
```

- La **matriz de Hadamard** mezcla las 8 líneas sin ganar ni perder energía. Todo el apagado lo
  decide Decay.
- **Decay** es el tiempo en caer 60 dB. Cada línea aplica g = 10^(−3·retraso/Decay).
- **Damping** da menos Decay a los agudos, como el aire y las paredes.
- Los cuatro lugares cambian los retrasos, los ecos tempranos y las bandas. **Open Air** casi no
  tiene ecos tempranos, porque en la playa no hay paredes.

## 9. SEA: olas sin grabaciones

Todo parte de ruido blanco. Cada ola es una envolvente que sube, rompe y se disuelve:

```mermaid
flowchart LR
    N[Ruido] --> LP["Pasa-bajos que se abre al romper"] --> SUM((+))
    N --> HP["Pasa-altos: espuma"] --> SUM
    N --> BP["Banda que se mece: viento"] --> SUM
    SUM --> DIS["Distance y Width"] --> OUT[Salida]
```

Cada ola varía según el hash de su número: son distintas entre sí, pero la ola del compás 9 suena
siempre igual.

## 10. TONE, WIDTH y el limitador

- **SUNLIGHT** inclina el espectro alrededor de 1 kHz: si suben los agudos, bajan los graves.
- **WIDTH** separa el centro (L+R) de los lados (L−R) y cambia el nivel de los lados. **MONO BASS**
  quita los lados por debajo de unos 120 Hz.
- **Correlación:** +1 es mono perfecto y 0 es muy ancho. En negativo, parte del sonido se cancela
  en un altavoz mono.
- **El limitador** no toca nada por debajo de −1 dBFS y nunca deja pasar de −0.3 dBFS.

## 11. Las macros

```mermaid
flowchart LR
    SU[SUMMER] --> MX["Mix de ISLAND, BREEZE, ECHO, SHORE y SEA<br/>Depth de TIDE"]
    SU --> CO[Compensación de volumen]
    SS[SUNSET] --> A["Tono más cálido"]
    SS --> B["Eco de Clean a Tape"]
    SS --> C["Reverb más larga y oscura"]
    SS --> D["BREEZE más lento"]
    SS --> E["Glass pasa a Warm"]
```

No mueven tus perillas: actúan por detrás, sobre los valores que ya elegiste.

## 12. Audio en tiempo real

A 48 kHz con un buffer de 128, el plugin tiene 2.7 ms para entregar cada bloque. Si llega tarde, se
oye un corte. Por eso el hilo de audio no reserva memoria, no espera a otros hilos y no lee el
disco. La ventana solo lee copias de los datos, así que cerrarla no afecta el sonido.
