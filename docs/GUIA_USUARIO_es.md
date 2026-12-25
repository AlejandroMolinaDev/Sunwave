# Guía de usuario de Sunwave

Sunwave es un efecto de inserción: lo pones sobre un synth, una guitarra o una voz y le da
carácter de verano tropical. Esta guía va de lo rápido a lo detallado.

- [1. Instalar](#1-instalar)
- [2. Primeros cinco minutos](#2-primeros-cinco-minutos)
- [3. La ventana](#3-la-ventana)
- [4. Los módulos](#4-los-módulos)
- [5. Recetas](#5-recetas)
- [6. Uso en FL Studio](#6-uso-en-fl-studio)
- [7. Si algo no suena como esperas](#7-si-algo-no-suena-como-esperas)

Si quieres entender qué pasa por dentro, lee [`COMO_FUNCIONA.md`](COMO_FUNCIONA.md).

## 1. Instalar

Descarga `Sunwave-Windows` o `Sunwave-macOS` (repo → **Actions** → último run verde de **CI** →
**Artifacts**). Dentro hay un `LEEME.txt` con los mismos pasos.

**Windows**
1. Copia la carpeta `Sunwave.vst3` completa en `C:\Program Files\Common Files\VST3\`.
2. Si prefieres CLAP, copia `Sunwave.clap` en `C:\Program Files\Common Files\CLAP\`.

**macOS**
1. Abre el `.zip` interior y copia cada plugin en su carpeta de `~/Library/Audio/Plug-Ins/`
   (`VST3`, `Components` para AU, o `CLAP`).
2. Quita la cuarentena en Terminal. Hace falta porque el build no lleva certificado de Apple:
   `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Sunwave.vst3`

**En FL Studio:** Options → Manage plugins → Find installed plugins. Sunwave aparece como efecto.

## 2. Primeros cinco minutos

1. Abre un canal del Mixer con un synth y carga Sunwave en un slot.
2. En **SOURCE** elige qué le estás enviando: Pluck, Keys, Pad, Lead, Guitar o Vocal.
3. En **SCENE** elige **Beach Day**.
4. Mueve **SUMMER** para decidir cuánto efecto hay y **SUNSET** para ir de mediodía a atardecer.
5. Pon tu tonalidad en **KEY** y **SCALE**. Si no la sabes, reproduce el tema y pulsa **LISTEN**.

Con eso ya tienes un sonido terminado. Lo demás es ajuste fino.

## 3. La ventana

**Izquierda: lo que más se usa**

| Control | Qué hace |
|---|---|
| SUMMER | Cantidad total de efecto. Al 0 % desaparecen ISLAND, BREEZE, TIDE, ECHO, SHORE y SEA |
| SUNSET | De brillante y rápido a cálido, oscuro y lento, sin cambiar mucho el volumen |
| WAVE, ISLAND, TIDE | Atajos: Drive de WAVE, Mix de ISLAND y Depth de TIDE. El módulo debe estar encendido |
| MIX | Efecto frente a sonido original. Al 0 % suena tu señal exacta |
| SOURCE, SCENE | Tipo de sonido de entrada y punto de partida |
| KEY, SCALE, NOTES FROM, LISTEN | Afinación de ISLAND |
| SYNC | Tempo que llega del DAW. Púlsalo para ver posición, MIDI, audio y latencia |
| INPUT, OUTPUT | Ganancias. El cuadro rojo del medidor avisa de clip |

**Derecha: el detalle.** Hay ocho pestañas, una por módulo, en el orden en que pasa el sonido. El
punto de cada una está relleno si el módulo está encendido.

**Arriba, en el centro: los presets.** Estrella de favorito, flechas, nombre y A/B.

**Gestos**

| Gesto | Resultado |
|---|---|
| Arrastrar | Cambiar el valor |
| Shift (o Cmd en Mac) + arrastrar | Ajuste fino |
| Rueda del mouse | Ajuste rápido |
| Doble clic en la perilla | Valor por defecto |
| Doble clic en el número | Escribir el valor |
| Clic derecho | Escribir valor, valor por defecto, bloquear, asignar a MIDI |

- **Bloquear** protege un control: las escenas y los presets no lo tocan. Aparece un candado.
- **Asignar a MIDI (Learn):** elígelo y mueve una perilla de tu controlador. El MIDI tiene que
  llegar a Sunwave ([sección 6](#6-uso-en-fl-studio)). La asignación se guarda en el proyecto.

**Presets**
- Pulsa el nombre para abrir el navegador: categorías, búsqueda y favoritos (la estrella).
- Las flechas pasan al anterior o al siguiente.
- **A/B** compara dos versiones. La primera vez, B empieza como copia de A.
- **SAVE** guarda en `Documentos/Sunwave/Presets`. No guarda tonalidad ni ganancias, porque son
  de cada canción.
- **IMPORT** y **EXPORT** sirven para compartir archivos `.sunwave`.

**Tema.** Arriba a la derecha: Sand, Night Swim o High Contrast. Vale para todos tus proyectos.
La ventana se redimensiona desde la esquina, de 75 a 200 %.

## 4. Los módulos

El sonido los recorre en este orden.

| Módulo | Para qué | Empieza por |
|---|---|---|
| **WAVE** | Cuerpo y brillo por saturación | Warm para calidez, Round para suavizar, Fold para agresividad, Glass para brillo de campana |
| **ISLAND** | Que tu synth despierte un instrumento tropical | Steel, Marimba, Kalimba o Bamboo, con Mix entre 20 y 40 % |
| **BREEZE** | Anchura y movimiento | Mix 30 %. Wow de 5 a 10 ct para cinta |
| **TIDE** | Ritmo: filtro, volumen, paneo y drive | Shape en Dembow y Volume al 50 % |
| **ECHO** | Repeticiones | 1/8D, Feedback 35 %, Mix 25 % |
| **SHORE** | Espacio | Open Air o Cabana, Mix 25 % |
| **SEA** | Olas y viento | Level −30 dB en un intro |
| **TONE** | Color, anchura y limitador | Sunlight y Air entre 1 y 2 dB |

**De dónde toma las notas ISLAND** (NOTES FROM):
- **Follow** sigue tu melodía. Sirve para una nota a la vez; con acordes pasa a Key.
- **Key** usa la tonalidad y la escala. Es la opción segura para acordes.
- **MIDI** usa las notas que envíes al plugin. Con **HOLD**, se quedan hasta que toques otras.

## 5. Recetas

### Pluck de playa en 3 pasos
1. Carga un pluck corto y elige SOURCE **Pluck** y el preset **Salt Air Pluck**.
2. En **ECHO**, sube Duck a unos 8 dB: la melodía queda clara y el eco llena los silencios.
3. En **SHORE**, pon Pre-delay en 1/64 para no perder el golpe. Ajusta el total con **SUMMER**.

### Pad de atardecer
1. Elige SOURCE **Pad** y el preset **Lagoon Pad**.
2. Sube **SUNSET** a 60 %. Automatízalo: más alto en el verso, más bajo en el coro.
3. En **TIDE**, enciéndelo con Shape **Dembow** y Volume al 40 %: el pad deja sitio al bombo.
4. Opcional: **SEA** a −34 dB en el intro.

### Steel pan desde cualquier synth
1. Usa un sonido corto y simple, como una onda triangular con decay de medio segundo.
2. Carga el preset **Steel Pier**. NOTES FROM queda en **Follow** y sigue tu melodía.
3. Sube **ISLAND** a 70 %. Con Decay largo canta; con Decay corto percute.
4. Si tocas acordes, cambia NOTES FROM a **Key** o a **MIDI**.

### Eco dub
1. Carga **Dub Cove Echo** en un canal con golpes sueltos.
2. En **ECHO**, automatiza Feedback: 40 % en el verso y 85 % en la última nota antes del corte.
   Tiene un limitador interno, así que no se descontrola.
3. Baja **Tone** mientras se repite para que se hunda en la cueva.
4. Al apagar ECHO, las repeticiones terminan solas.

### Riser con calor
1. Carga **Heat Haze Riser** en un pad o un ruido.
2. Automatiza **SUMMER** de 0 a 100 % durante 4 u 8 compases.
3. En el golpe del drop, baja **MIX** a 0 % para que todo se seque de repente.

## 6. Uso en FL Studio

- **Automatizar:** mueve un control de Sunwave y usa Tools → Last tweaked → Create automation
  clip.
- **Enviarle MIDI** (para ISLAND en MIDI y para MIDI Learn):
  1. Agrega un canal **MIDI Out** y ponle Port 1.
  2. En el menú del wrapper de Sunwave: Settings → MIDI → Input port 1.
- **Latencia:** son 60 muestras siempre, y FL las compensa.
- **Exportar:** elige **Leave remainder** para que no se corten las colas de ECHO y SHORE.
- **Escenas y export:** elige las escenas a mano. Un cambio de escena automatizado ocurre unos
  milisegundos tarde y no cae exacto en el compás. Para transiciones automatiza SUMMER, SUNSET o
  controles sueltos.

## 7. Si algo no suena como esperas

| Problema | Solución |
|---|---|
| No se oye ningún efecto | Mira los puntos de las pestañas, y que SUMMER y MIX no estén en 0 % |
| ISLAND suena desafinado | Revisa KEY y SCALE. Con acordes usa Key, no Follow |
| ISLAND no golpea en algunas notas | Sube Sensitivity. Si las notas se pisan mucho, acorta el synth |
| ISLAND golpea de más | Baja Sensitivity |
| Todo suena lejano | Baja Mix en SHORE o sube su Duck |
| El bajo pierde fuerza en mono | Activa MONO BASS en TONE y baja WIDTH |
| TIDE o ECHO van fuera de tiempo | Pulsa SYNC y comprueba que el BPM coincide con el del DAW |
| Clip rojo en OUT | OUTPUT va después del limitador: bájalo a 0 dB o menos |
| Usa mucha CPU | WAVE en 2x gasta casi la mitad que en 4x. Los módulos apagados no gastan |
| LISTEN no acierta | Grábale acordes, no solo batería o bajo. Puede dar la relativa (Am en vez de C): corrígela a mano |
