# Pruebas manuales en FL Studio

**¿Poco tiempo?** Haz solo la [prueba rápida](#prueba-rápida-15-minutos) del final: cubre lo que
ningún test automático puede comprobar.

> La ventana final cambió algunos lugares: el panel del host se abre pulsando **SYNC**, y TONE y
> WIDTH están juntos en la pestaña **TONE**.

Checklist del dueño. Cada fase añade su sección. Marca `[x]` lo que funcione y anota
cualquier problema (con la versión de FL y el sistema).

---

## Fase 1: fundaciones

### 0. Descargar e instalar
1. En GitHub abre el repo → pestaña **Actions** → el último run verde de **CI** en la rama
   `claude/new-session-drnxte`.
2. Abajo, en **Artifacts**, descarga:
   - Windows: `Sunwave-Windows` (todos los formatos y la guía)
   - Mac: `Sunwave-macOS`
3. Descomprime y copia los plugins a sus carpetas:
   - Windows: `Sunwave.vst3` va en `C:\Program Files\Common Files\VST3\` y
     `Sunwave.clap` en `C:\Program Files\Common Files\CLAP\`.
   - Mac: sigue el `LEEME.txt`. Hay que descomprimir el `.zip` interior y quitar la
     cuarentena con `xattr -dr com.apple.quarantine <plugin>`.
4. En FL: **Options → Manage plugins → Find installed plugins**. Sunwave debe aparecer
   como efecto, en VST3 y en CLAP.

### 1. Carga y audio
- [ ] En el **Mixer**, en el canal de un synth (cualquiera: uno nativo de FL o uno de terceros), carga
      **Sunwave (VST3)** en un slot. La ventana se abre con el tema arena y la cabecera
      dice `VST3`.
- [ ] Repite con **Sunwave (CLAP)** en otro proyecto. La cabecera dice `CLAP`.
- [ ] Con los valores por defecto (Input 0 dB, Mix 100 %, Output 0 dB) el sonido es
      idéntico al del plugin apagado.
- [ ] Mueve **INPUT** y **OUTPUT**: el volumen cambia sin clicks. Doble clic devuelve el
      valor a 0 dB.
- [ ] Los medidores IN y OUT se mueven. La marca roja aparece solo si la señal pasa de 0 dBFS.
- [ ] Pasa el mouse sobre cada control: el pie de la ventana muestra la descripción en español.

### 2. Sincronía (panel derecho)
- [ ] Con el proyecto a **94 BPM**, SYNC muestra `94.00 BPM 4/4`.
- [ ] Al reproducir: `Transporte = Reproduciendo (PPQ del host)` con el punto coral, el
      **compás** y el **tiempo** avanzan igual que en FL, y el PPQ crece.
- [ ] Cambia el tempo (por ejemplo a 120): la lectura cambia al instante.
- [ ] **Loop de patrón:** en modo Pattern, cuando el patrón vuelve al inicio, el compás
      vuelve a 1 y el contador de **saltos** sube 1 por vuelta. (También sube 1 cada vez
      que das Play: el inicio de la reproducción cuenta como salto.)
- [ ] **Salto:** haz clic en otra posición de la playlist mientras suena. La posición
      salta y el contador de saltos sube.
- [ ] Con el transporte detenido dice `Detenido (posición del cursor)` y la posición
      muestra dónde está el cursor de FL (no avanza sola).
- [ ] Cambia el compás a 3/4: la lectura muestra `3/4` y el compás avanza cada 3 tiempos.

### 3. MIDI hacia el efecto (MIDI Out + port)
1. Agrega un canal **MIDI Out** al Channel Rack y ponle **Port = 1**.
2. En la ventana de Sunwave, abre el menú del wrapper de FL (icono de engranaje / "Plugin
   options") → **Settings** → **MIDI → Input port = 1**.
3. Toca notas en el piano roll del canal MIDI Out.
- [ ] VST3: **Última nota** muestra el nombre (por ejemplo `C5 (60)`), la velocidad y el
      canal. "sostenidas" sube y baja al tocar y soltar.
- [ ] CLAP: lo mismo. Si no llega MIDI por CLAP, anótalo: es un dato importante para la F5.

### 4. Buffers, sample rate y DPI
- [ ] En **Options → Audio settings**, cambia el tamaño de buffer (por ejemplo de 256 a
      1024) y el sample rate (44.1 → 48 → 96 kHz). El audio sigue bien y "Audio" muestra
      los valores nuevos.
- [ ] Redimensiona la ventana arrastrando la esquina: escala de 75 a 200 %, siempre nítida.
      Cierra y reabre: conserva el tamaño.
- [ ] Windows con escalado de pantalla al 150 %: la ventana se ve nítida y del tamaño correcto.

### 5. Estado y export
- [ ] Ajusta Input −3 dB y Mix 50 %, guarda el `.flp`, ciérralo y reábrelo. Los valores
      se conservan.
- [ ] Automatiza **Mix** en la playlist: el slider se mueve solo y no hay clicks.
- [ ] Exporta a WAV: no hay errores y el resultado suena igual que en vivo.
- [ ] Carga 10 instancias en canales distintos: todo funciona.

Anota cualquier fallo con capturas. Lo más importante de esta fase es que **BPM, posición,
loops y la última nota MIDI** coincidan con lo que hace FL.

---

## Fase 2: WAVE, TONE, WIDTH y limitador

Descarga los artefactos del último run verde (igual que en la Fase 1) y también
`Sunwave-renders`. Las carpetas `phase2/` traen el A/B de las 4 curvas; compáralas con
`inputs/`, que están alineadas muestra a muestra.

### 1. WAVE (pestaña WAVE)
- [ ] Al cargar el plugin todo está apagado y suena idéntico al bypass.
- [ ] Enciende **WAVE** sobre un pluck. Recorre **Warm → Round → Fold → Glass**: no hay
      clicks al cambiar, y el volumen se mantiene más o menos igual (AUTO-GAIN activo).
- [ ] **DRIVE** de 0 a 24 dB: la saturación crece de forma suave. Con AUTO-GAIN apagado, el
      volumen sube con el drive.
- [ ] **Glass** con DRIVE alto añade brillo "de campana" sin subir mucho los picos, y al
      soltar una nota no deja un "golpe" grave después.
- [ ] **SYMMETRY**, **TONE** (de 20 kHz hacia 1 kHz), **MORPH** y **MIX**: todos sin clicks
      al moverlos con el audio sonando. MIX al 0 % = sonido original.
- [ ] El **visor** muestra la curva (izquierda) y un ciclo de tu señal IN/OUT (derecha),
      y cambia al mover DRIVE, la curva y MORPH.
- [ ] Cambia **2x ↔ 4x** con el audio sonando: no hay click y la latencia no cambia.

### 2. TONE · WIDTH (pestaña TONE · WIDTH)
- [ ] **TONE** encendido: SUNLIGHT positivo hace el sonido más brillante y negativo más
      cálido; AIR abre los agudos.
- [ ] **WIDTH** encendido: a 0 % el sonido es mono, a 200 % es muy ancho. Con MONO BASS los
      graves siguen en el centro. El indicador de correlación se mueve (cerca de +1 es
      seguro en mono).
- [ ] **LIMITER**: con mucho drive o width y un synth fuerte (OUTPUT en 0 dB), el medidor
      OUT nunca marca clip. Al apagarlo puede marcar clip. (OUTPUT va después del limitador:
      si lo subes por encima de 0 dB, puede volver a marcar clip.)

### 3. Latencia y sincronía
- [ ] FL compensa la latencia: en **Mixer → (rueda del slot) → latencia** o en el panel HOST
      se ven **60 muestras**. Con Sunwave en un canal y el mismo sonido sin Sunwave en otro,
      los dos quedan alineados (prueba invirtiendo la fase de uno con WAVE apagado: debe
      cancelar).
- [ ] La latencia es la misma con WAVE encendido o apagado, con 2x o 4x y a 44.1/48/96 kHz.
- [ ] Exporta a WAV con WAVE en Glass y DRIVE alto: suena igual que en vivo.

### 4. Persistencia
- [ ] Ajusta curva, DRIVE, TONE, WIDTH y 2x/4x; guarda el `.flp`, ciérralo y reábrelo: todo
      se conserva, incluido el factor 2x/4x.
- [ ] Un `.flp` guardado con la Fase 1 abre bien (los módulos nuevos aparecen apagados).

---

## Fase 3: BREEZE y TIDE

Los ejemplos ya renderizados están en `Sunwave-renders`, carpeta `phase3/`.

### 1. TIDE (pestaña TIDE)
- [ ] Pon un pad largo, enciende **TIDE**, elige **Dembow** y sube **VOLUME** a +90 %. Con un
      bombo y una caja de dembow al lado, los golpes caen justo encima (3-3-2).
- [ ] La luz pulsa al ritmo.
- [ ] Haz un **loop** de 1 compás y de 3 tiempos, y salta a otro punto de la canción mientras
      suena: siempre vuelve a caer a tiempo, sin clicks.
- [ ] **Exporta** a WAV: cae igual que en vivo. Dos exports seguidos con **Random** son
      idénticos.
- [ ] **SWING** al 25 %: el segundo golpe del patrón se retrasa.
- [ ] **FILTER** a +60 % con Swell y Rate en 1 compás: el filtro abre como una ola. Prueba los
      tres tipos y 12/24 dB.
- [ ] **PAN** a 50 %: se mueve de lado a lado sin cambiar de volumen.
- [ ] Enciende también WAVE y sube **WAVE** en TIDE: la saturación muerde en el golpe.
- [ ] **DEPTH** sube o baja todos los movimientos a la vez; al 0 % no se mueve nada.
- [ ] Apaga **SYNC**: aparece la perilla en Hz y deja de seguir el tempo.

### 2. BREEZE (pestaña BREEZE)
- [ ] En un pad, **SPREAD** al 100 % con 4 voces suena muy ancho y sin zumbido.
- [ ] Mueve todas las perillas, y enciende y apaga BREEZE, mientras suena: sin clicks ni cortes.
- [ ] **MIX** al 0 % y **WOW** a 12 ct: vibrato de cinta en todo el sonido.
- [ ] Con BREEZE y TIDE apagados, el sonido es idéntico al bypass.

### 3. Persistencia
- [ ] Un `.flp` guardado con la Fase 2 abre igual, con BREEZE y TIDE apagados.

---

## Fase 4: ECHO y SHORE
- [ ] ECHO en 1/8D sobre un pluck: las repeticiones caen a tiempo, también tras un loop o un salto.
- [ ] Cambia el tempo mientras suena: el eco se adapta sin clicks.
- [ ] Apaga ECHO y SHORE con la cola sonando: termina sola, sin corte.
- [ ] Dub con Feedback al 95 % durante un minuto: no se descontrola.
- [ ] Con **Smart disable** activo en FL, la cola no se corta al parar.
- [ ] Exporta con **Leave remainder**: la cola llega entera al final del WAV.
- [ ] Recorre los 4 lugares de SHORE: se distinguen claramente.

## Fase 5: ISLAND
- [ ] Un pluck real con Steel y Follow: el tambor toca la misma melodía y afina.
- [ ] Recorre Steel, Marimba, Kalimba y Bamboo. ¿Suenan a lo que dicen? (Aprobación de oído.)
- [ ] Acordes con NOTES FROM en Key: nada suena fuera de la tonalidad.
- [ ] **LISTEN** sobre tu progresión acierta la tonalidad (o la relativa).
- [ ] NOTES FROM en MIDI, con un canal MIDI Out: suenan las notas que envías. Con HOLD se quedan.
- [ ] Un pad sostenido con Strike golpea al empezar, y no todo el tiempo.

## Fase 6: SEA, SOURCE, macros y escenas
- [ ] Recorre las 8 escenas con el mismo synth: cada una tiene su carácter.
- [ ] SUMMER de 0 a 100 %: aparece el efecto sin que el volumen salte.
- [ ] SUNSET de 0 a 100 %: se vuelve cálido y oscuro sin subir de volumen.
- [ ] SEA con SYNC: la ola rompe en el compás.
- [ ] SOURCE en Vocal sobre una voz: las eses no molestan.

## Fase 7: ventana
- [ ] Revisión visual al 100 % y al 150 % de escala de Windows: textos nítidos y nada cortado.
- [ ] Prueba los 3 temas. Abre otro proyecto: conserva el tema.
- [ ] Cada control tiene descripción en el pie.
- [ ] Clic derecho: escribir valor, bloquear y asignar a MIDI. El teclado escribe en Sunwave y no
      dispara atajos de FL.
- [ ] Shift + arrastrar ajusta fino. Doble clic vuelve al valor por defecto.

## Fase 8: presets
- [ ] Recorre los presets con las flechas mientras suena un loop: sin clicks fuertes ni saltos de
      volumen.
- [ ] Guarda uno tuyo, ciérralo todo y reábrelo: sigue en User.
- [ ] Bloquea MIX, cambia de preset: MIX no se mueve.
- [ ] Guarda el `.flp` con un preset modificado, un bloqueo y un MIDI Learn. Reábrelo: todo está
      igual.
- [ ] Exporta un preset e impórtalo en otro proyecto.

## Fase 9: rendimiento
- [ ] Carga 10 instancias con **Beach Day** y buffer 256: sin cortes.
- [ ] Repite la carga y el sonido básico en el Mac.

---

## Prueba rápida (15 minutos)
1. [ ] Carga Sunwave en el Mixer sobre un pluck. La ventana se ve bien.
2. [ ] Pulsa SYNC: BPM y compás coinciden con FL, y al hacer un loop vuelve al inicio.
3. [ ] SCENE **Beach Day**, mueve SUMMER y SUNSET.
4. [ ] SCENE **Cumbia Haze** con un beat al lado: el eco cae a tiempo.
5. [ ] TIDE en Dembow, Volume al 80 %: pulsa con el bombo y la caja.
6. [ ] ISLAND en Follow: el steel pan sigue tu melodía.
7. [ ] Canal MIDI Out hacia Sunwave: en el panel SYNC aparece la última nota.
8. [ ] Guarda, cierra y reabre el `.flp`: todo sigue igual.
9. [ ] Exporta a WAV con Leave remainder: suena como en vivo y la cola no se corta.
10. [ ] Diez instancias a la vez: sin cortes.
