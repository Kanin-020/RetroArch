# Twinpad para RetroArch

Host del Plugin SDK de Twinpad para RetroArch: publica la salida del core como
`game_frame` H.264 (**duplicada** en el teléfono por defecto, o solo la pantalla
inferior con el layout **Twinpad**) y aplica el `input_report` del teléfono a la
entrada del core, táctil incluido. Es un host más del contrato (SPEC-006 §7 del
repo Twinpad); no cambia el wire.

El layout **Twinpad** no es una variable de entorno: es una opción de
`Settings > Video > Game Screens > Screen Layout` (`Twinpad`), o
`video_screen_layout = "3"` en `retroarch.cfg`. La opción es global: aparece
igual con cores de DS y de 3DS (por ejemplo Azahar) y no depende del core. Sin
esa opción, todos los layouts del core se duplican en PC y teléfono.

CR-201: con el plugin cargado, el host la cambia sola según la conexión con el
Servidor: al conectar pone `Screen Layout = Twinpad` y al desconectar lo
devuelve al valor por defecto `Vertical` (`video_screen_layout = 0`). El cambio
se registra como `[Twinpad] Screen Layout auto -> Twinpad.` o
`[Twinpad] Screen Layout auto -> Vertical (default).` y no bloquea cambios
manuales posteriores hasta la próxima transición de conexión.

El plugin reporta `video_stage_stats` con la etapa `pixel_convert` de su
conversión/recorte RGBA y la geometría E/S del frame publicado cada ≤1 s, con
ventana de 5 s, para que «Métricas avanzadas» del teléfono muestre datos con
RetroArch (CR-217, SPEC-002 R26/R26a).

## Por qué es una biblioteca aparte

RetroArch es C89 y su build cubre muchas plataformas; este adaptador es C++17
y enlaza el SDK de integración, que mantiene el transporte, el H.264 y su hilo
de red. Para no arrastrar nada de eso al core:

- el plugin vive en este directorio y **se compila solo** (CMake propio);
- RetroArch lo carga con `dlopen()` y usa únicamente los símbolos de
  `src/api.h` (C puro);
- si la biblioteca no está, RetroArch funciona igual: el pegamento no encuentra
  el archivo y no hace nada.
- en Windows la biblioteca es `twinpad.dll` y se carga con `LoadLibraryA`; el
  pegamento la busca junto al ejecutable, en `twinpaduild	winpad.dll` o en
  la búsqueda del cargador.

El pegamento del lado de RetroArch es `twinpad/twinpad_host.c` (C89) y se
engancha en estos sitios:

| Sitio | Qué hace |
|---|---|
| `runloop.c` (por cuadro) | lee el cuadro cacheado con `video_driver_cached_frame_read()` y lo ofrece al plugin, que publica el cuadro completo o el recorte del layout Twinpad |
| `gfx/video_driver.c` (por cuadro SW) | entrega al driver solo la pantalla que le toca al PC (la superior, o la inferior en el segundo layout de DS) cuando el ajuste Twinpad está activo; el plugin ya leyó el cuadro completo del cache |
| `gfx/video_driver.c` (por cuadro HW) | si el core dibuja en GPU, lee el viewport presentado (`read_viewport_bgrx`/`read_viewport`, la misma vía que la grabación) y lo ofrece al plugin |
| `input/input_driver.c` (`input_state_internal`) | mezcla botones, sticks y puntero del teléfono en el puerto del jugador |
| `input/input_driver.c` (`input_core_get_sensor_state_inst`) | entrega la inercia del teléfono al `get_sensor_input` del core (CR-197) |
| `retroarch.c` (arranque/cierre) | carga la biblioteca con `dlopen()` y la descarga al salir; el hilo de red arranca con el primer cuadro y reintenta cada 2 s |

## La Segunda pantalla

Por defecto el host **duplica** el cuadro: el teléfono recibe exactamente lo que
se ve en el PC, sin recortar y sin tocar el layout del core. Los layouts del
core (`top/bottom`, `left/right`, `top only`…) se ven igual en las dos
pantallas.

El layout **Twinpad** (opción `Twinpad` de `Screen Layout`) es el único que
reparte las pantallas: por defecto la superior se muestra **solo** en el PC y
la inferior **solo** en el teléfono; el segundo layout de DS lado a lado las
intercambia (CR-208). DS y 3DS dibujan las dos pantallas en un solo
framebuffer y libretro no tiene una API de segunda pantalla, así que en este
layout el host **recorta** las dos vistas:

- layout apilado (alto ≥ 1,15 × ancho, p. ej. 256×384 o 400×480): el PC ve la
  mitad superior y el teléfono la inferior; en 3DS (relación 5:6, p. ej.
  400×480 o el viewport escalado 900×1080) la inferior mide 320/400 del ancho
  y va centrada (`x=0.1, w=0.8`), no se estira a todo el ancho;
- layout lado a lado en 3DS (relación 3:1, p. ej. 720×240): el PC ve la
  mitad izquierda (superior, 400/720) y el teléfono la derecha (inferior,
  320/720);
- segundo layout de DS lado a lado (relación 2:1..2,83:1, p. ej. 512×192 de
  `Left/Right` en melonDS DS, CR-208): el reparto se invierte; el teléfono ve
  la mitad izquierda (pantalla superior) y el PC la mitad derecha (pantalla
  inferior);
- una sola pantalla (4:3, 16:9…): las dos pantallas ven el cuadro completo.

DS mantiene las mitades completas en el layout apilado. En el segundo layout
lado a lado de DS el táctil del teléfono sigue apuntando a la pantalla táctil
(mitad derecha del cuadro), aunque el teléfono muestre la superior; en el resto
de layouts el recorte del táctil usa el mismo rectángulo que la pantalla
inferior.

El viewport del PC se recalcula con el aspecto de esa mitad (4:3 en los
layouts de DS), así que la pantalla mostrada no sale estirada. El recorte del
PC no depende de que el plugin esté cargado: si falta la biblioteca, el host
recorta igualmente (con el origen x/y de la mitad que le toca). Con render por GPU (CR-202) y cuadros de hardware, el host
crea un mapa de vistas con una sola vista (la mitad que le toca al PC: la
pantalla superior, o la inferior en el segundo layout de DS) para que el PC
muestre solo esa mitad, aunque el core haya dibujado las dos pantallas en su
FBO. El plugin recibe el FBO completo del core mediante el callback opcional
`read_hw_frame_bgrx` del driver (`glcore` lee `hw_render_fbo` en BGRX) y recorta
la pantalla del teléfono; si el driver no expone ese callback, se usa el
viewport presentado como respaldo.

`TWINPAD_SCREEN=top|bottom|left|right|full` fija el recorte del teléfono a mano
y tiene precedencia sobre el layout. El táctil del teléfono se mapea al puntero
del core (`RETRO_DEVICE_POINTER`) con las coordenadas normalizadas a lo que el
teléfono muestra: es el equivalente al `tpData` de Cemu.

Con el plugin cargado, el host también responde
`RETRO_ENVIRONMENT_GET_MICROPHONE_INTERFACE` con el micrófono del teléfono
(CR-175). Los cores que usan la interfaz de micrófono de libretro reciben PCM
s16le mono: `open_mic` fija la tasa, `set_mic_state(true)` publica
`mic_request on=true` y `read_mic` entrega una cola drop-old de 1 s resampleada
desde 32 kHz. Sin demanda no se envía `on` ni se consume la cola. El micrófono
queda **experimental** hasta probarlo con un core y un teléfono reales.

Con el plugin cargado, el host acepta además `set_sensor_state` de
acelerómetro/giroscopio (`ENABLE`/`DISABLE`) aunque el driver nativo de
sensores no exista (CR-200). El core debe pedir
`RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE` y tener activo `Input → Sensors`; las
muestras salen de `get_sensor_input` con la inercia del teléfono (CR-197).

**El core debe implementar la interfaz.** melonDS DS la usa; DeSmuME y
DeSmuME 2015 solo ofrecen ruido interno/aleatorio, no leen un micrófono físico
y no llaman a `GET_MICROPHONE_INTERFACE`, así que el teléfono no puede
alimentarlos por esta vía.

En melonDS DS, configura `Core Options → Audio → Microphone Input Mode =
Microphone` y `Microphone Button Mode = Always` (o mantén pulsado el botón
«Microphone»). El valor por defecto de ese botón es `Hold`: el core abre el
micrófono, pero no llama a `set_mic_state(true)` ni pide muestras hasta que se
pulsa, así que el juego recibe silencio.

## NFC (Amiibo)

El manifiesto del Servidor declara `amiibo_tag` para RetroArch y Android abre
el lector NFC con «cemu» o «retroarch» seleccionado, siempre que el ajuste
«Activar envío NFC» esté activo (CR-200). El plugin consume `take_nfc` y deja
el volcado NTAG215 de 540 B (los primeros 532 B del SDK y 8 B de contraseña a
cero) en un archivo puente:

- `TWINPAD_NFC_FILE` si está definido;
- si no, `$XDG_RUNTIME_DIR/twinpad-nfc.bin`;
- si no, `twinpad-nfc.bin` en el temporal del sistema.

El archivo se escribe de forma atómica y se borra al recibir `present:false`,
al desconectar o al cerrar. El core de fábrica de Azahar **no tiene interfaz
NFC de libretro**: para que el juego 3DS monte el tag hay que compilarlo con
[`patches/azahar-nfc.patch`](patches/azahar-nfc.patch) (aplica a Azahar
`6d60f10`), que sondea el archivo en cada `retro_run` y llama a
`LoadAmiibo`/`RemoveAmiibo` sobre `nfc:u`:

```bash
git clone --recurse-submodules https://github.com/azahar-emu/azahar.git azahar
git -C azahar apply /ruta/a/twinpad/integrations/retroarch/twinpad/patches/azahar-nfc.patch
cmake -S azahar -B azahar/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_LIBRETRO=ON -DENABLE_QT=OFF -DENABLE_LTO=OFF
cmake --build azahar/build --target azahar_libretro -j
```

Sustituye `~/.config/retroarch/cores/azahar_libretro.so` por
`azahar/build/bin/Release/azahar_libretro.so` (guarda una copia del original).
Con GCC 16, `externals/teakra/src/jit_x64.h` puede fallar por `CHAR_BIT` no
declarado; añade `#include <climits>` antes de compilar si aparece ese error.
Sin el parche, el plugin escribe el puente pero el juego sigue esperando el
tag; no se corta la sesión.

## Compilar

Primero el plugin (C++17; compila el SDK de integración desde `client-sdk`):

```bash
cmake -S twinpad -B twinpad/build -DCMAKE_BUILD_TYPE=Release
cmake --build twinpad/build -j
ctest --test-dir twinpad/build --output-on-failure
```

El resultado es `twinpad/build/libtwinpad.so` (o `.dylib` en macOS; en Windows
`twinpad.dll`).

En Windows el SDK necesita OpenH264 y, para el encoder por hardware, FFmpeg
con NVENC/QSV/AMF. Instálalos con vcpkg
(`vcpkg install openh264:x64-windows-static`, `vcpkg install "ffmpeg[avcodec,amf,nvcodec,qsv]:x64-windows-static"`)
y configura el plugin con `-DOPENH264_ROOT=<vcpkg>/installed/x64-windows-static`,
`-DFFMPEG_ROOT=<vcpkg>/installed/x64-windows-static` y
`-DTWINPAD_CLIENT_HARDWARE_ENCODER=ON`. Si usas el triplet dinámico, copia
`openh264.dll` junto a `twinpad.dll` y `retroarch.exe`. Sin FFmpeg el SDK
compila con el stub y solo codifica con OpenH264 (CMake avisa con un warning). El SDK de integración se encuentra en
el superrepo Twinpad; fuera de él pasa también
`-DTWINPAD_CLIENT_SDK_DIR=<ruta>/client-sdk`. El pegamento de RetroArch se
activa en Windows con `HAVE_TWINPAD = 1` (ya puesto en `Makefile.win` y
`Makefile.msvc`).

Después RetroArch con el pegamento activado (está desactivado por defecto, como
el resto de extras):

```bash
./configure --enable-twinpad
make -j
```

## Cargarlo en RetroArch

El pegamento busca la biblioteca, por orden:

1. `TWINPAD_PLUGIN=/ruta/libtwinpad.so` (o `twinpad.dll`);
2. junto al ejecutable, en `twinpad/build/libtwinpad.so` (en Windows
   `twinpaduild	winpad.dll`; en macOS `.dylib`), que es el layout del repo;
3. `./libtwinpad.so` en el directorio de trabajo (en Windows `twinpad.dll`);
4. `libtwinpad.so` por la búsqueda del cargador (`LD_LIBRARY_PATH`, rpath, caché);
   en Windows `LoadLibraryA("twinpad.dll")`.

Así se puede lanzar el `retroarch` del repo desde cualquier directorio sin
exportar `TWINPAD_PLUGIN`.

Variables:

| Variable | Efecto |
|---|---|
| `TWINPAD_PLUGIN` | ruta explícita de la biblioteca |
| `TWINPAD=0` | desactiva el host sin quitar la biblioteca |
| `TWINPAD_LAYOUT` | override de desarrollo: `twinpad` activa el layout sin tocar `Screen Layout` |
| `TWINPAD_SCREEN` | recorte explícito de la Segunda pantalla (ver arriba) |
| `TWINPAD_NFC_FILE` | ruta explícita del puente NFC (debe coincidir con la que lee el core Azahar parcheado) |

El `game_id` anunciado es `retroarch` y el anuncio sale por el canal primario
(`127.0.0.1:8421`), igual que Cemu, Dusklight y Eden Duo.

## Táctil en 3DS (core Citra)

El core `citra_libretro` trae `citra_touch_touchscreen = "disabled"` por
defecto y solo lee `RETRO_DEVICE_POINTER` cuando está en `enabled`; el ratón
táctil está activo por defecto y puede competir con el toque del teléfono. Copia
la plantilla del repo a la carpeta de opciones del core (en Windows, junto al
ejecutable):

```bash
mkdir -p config/Citra
cp twinpad/core-options/Citra/Citra.opt config/Citra/Citra.opt
```

```ini
citra_touch_touchscreen = "enabled"
citra_mouse_touchscreen = "disabled"
```

En Windows la ruta es
`integrations/retroarch/pkg/msvc/x64/Release/config/Citra/Citra.opt`. RetroArch
lee ese archivo como `config/<biblioteca>/<biblioteca>.opt` (CR-231). Sin él,
el toque del teléfono llega al plugin pero el core Citra lo ignora. Azahar
trae el táctil activado por defecto.

## Diagnóstico

Con `--verbose`, el arranque deja estas líneas:

```
[Twinpad] layout on.
[Twinpad] plugin loaded; Screen Layout=3; Twinpad=1; ...
```

Y cada cambio de estado del envío al teléfono:

```
[Twinpad] phone frame on (960x720).
[Twinpad] phone frame waiting (960x720).
```

Para el micrófono, un core que use la interfaz deja además:

```
[Twinpad] microphone interface exposed to core.
[Twinpad] microphone open rate=48000.
[Twinpad] microphone state=1.
[Twinpad] microphone first read=480 samples.
```

Si no aparece `microphone open`, ese core no está usando la interfaz de
micrófono de libretro.

Para el giro, el primer eje que pida el core deja la línea:

```
[Twinpad] sensor interface in use (port 0).
```

Para el recorte con render GPU, el primer cuadro deja:

```
[Twinpad] PC view 400x240 of 400x480.
[Twinpad] phone frame on (400x480).
```

Para el NFC, el core Azahar parcheado registra (con `--verbose`):

```
[libretro INFO] ... Service.NFC ... Twinpad NFC tag detected
[libretro INFO] ... Service.NFC ... Twinpad NFC tag mounted
[libretro INFO] ... Service.NFC ... Twinpad NFC tag removed
```

`waiting` significa que el plugin está cargado pero no hay teléfono conectado al
Servidor; el PC sigue recortando si el layout es Twinpad. Si no aparece ninguna
línea `plugin loaded`, el host no encontró la biblioteca y el teléfono no puede
recibir imagen.

## Límites de esta primera versión

- Con render por GPU (Citra/Azahar y similares) el cuadro se lee del FBO del
  core (`hw_render_fbo`) con `read_hw_frame_bgrx` de `glcore`, en el tamaño
  completo del cuadro del core (p. ej. 400×480 en Azahar 3DS), antes de que el
  driver lo recorte al PC. Así el PC ve solo la mitad que le toca y el plugin
  recibe las dos pantallas para recortar la del teléfono (en el segundo layout
  de DS, el PC ve la inferior y el teléfono la superior). Con render por
  software se usa el framebuffer del core.
- El readback síncrono se salta con vídeo en hilo (`video_threaded`), porque el
  contexto pertenece al hilo de vídeo.
- El puntero va normalizado a lo que muestra el teléfono: el cuadro completo en
  modo duplicado y el recorte inferior/derecho en el layout Twinpad. En el
  segundo layout de DS lado a lado el teléfono muestra la superior pero el toque
  sigue apuntando a la pantalla táctil (mitad derecha). Si el core dibuja las
  pantallas con un layout distinto del apilado/lado a lado, hay que fijar
  `TWINPAD_SCREEN`.
- El táctil llega al core como `RETRO_DEVICE_POINTER` (absoluto). Los cores DS
  que usan el ratón relativo por defecto no lo leen hasta cambiar su opción de
  puntero:
  - DeSmuME: `Quick Menu > Options > Pointer Type` → `touch`
    (`desmume_pointer_type = "touch"`). El valor por defecto, `mouse`, usa
    `RETRO_DEVICE_MOUSE` y el táctil del teléfono no mueve el stylus.
  - melonDS: `Quick Menu > Options > Touch mode` → `Touch`
    (`melonds_touch_mode = "Touch"`).
- En el teléfono, un toque dentro de la hitbox de un control visible se consume
  como botón/stick, no como pantalla táctil. Para usar el stylus, toca una zona
  libre del vídeo u oculta los controles.
- La inercia sale solo por la interfaz de sensores de libretro: el core debe
  pedirla (`RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE`) y RetroArch tener activo
  `Input → Sensors`. Sin muestra del teléfono el core lee el driver de sensores
  del PC. No hay rumble ni cambio de pantalla: el wire los define para otros
  hosts y aquí no hay aún consumidor.
- El micrófono depende de que el core use la interfaz de libretro; no sustituye
  al driver de micrófono de RetroArch ni activa `microphone_enable`.
- El NFC en 3DS depende del core Azahar parcheado; el de fábrica no expone
  interfaz NFC a libretro. El montaje real con un Amiibo físico y un juego que
  busque NFC no se probó todavía.
