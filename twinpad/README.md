# Twinpad para RetroArch

Host del Plugin SDK de Twinpad para RetroArch: publica **la Segunda pantalla** de
DS/3DS como `game_frame` H.264 y aplica el `input_report` del teléfono a la
entrada del core, táctil incluido. Es un host más del contrato (SPEC-006 §7 del
repo Twinpad); no cambia el wire.

## Por qué es una biblioteca aparte

RetroArch es C89 y su build cubre muchas plataformas; este adaptador es C++17,
habla H.264 y mantiene un hilo de red. Para no arrastrar nada de eso al core:

- el plugin vive en este directorio y **se compila solo** (CMake propio);
- RetroArch lo carga con `dlopen()` y usa únicamente los símbolos de
  `src/api.h` (C puro);
- si la biblioteca no está, RetroArch funciona igual: el pegamento no encuentra
  el archivo y no hace nada.

El pegamento del lado de RetroArch es `twinpad/twinpad_host.c` (C89) y se
engancha en tres sitios:

| Sitio | Qué hace |
|---|---|
| `runloop.c` (por cuadro) | lee el cuadro cacheado con `video_driver_cached_frame_read()` y lo ofrece al plugin, que recorta la Segunda pantalla y la publica |
| `input/input_driver.c` (`input_state_internal`) | mezcla botones, sticks y puntero del teléfono en el puerto 0 |
| `retroarch.c` (arranque/cierre) | carga la biblioteca con `dlopen()` y la descarga al salir; el hilo de red arranca con el primer cuadro y reintenta cada 2 s |

## La Segunda pantalla

DS y 3DS dibujan las dos pantallas en un solo framebuffer y libretro no tiene
una API de segunda pantalla, así que el plugin **recorta** la parte táctil:

- layout apilado (alto ≥ 1,15 × ancho, p. ej. 256×384 o 400×480): mitad inferior;
- layout lado a lado (ancho ≥ 2 × alto, p. ej. 512×192 o 720×240): mitad derecha;
- una sola pantalla (4:3, 16:9…): el cuadro completo.

Se puede fijar a mano con `TWINPAD_SCREEN=top|bottom|left|right|full`. El táctil
del teléfono se mapea al puntero del core (`RETRO_DEVICE_POINTER`) con las
coordenadas normalizadas a ese recorte: es el equivalente al `tpData` de Cemu,
pero sobre la pantalla que el teléfono muestra.

## Compilar

Primero el plugin (C++17 + `openh264` por pkg-config):

```bash
cmake -S twinpad -B twinpad/build -DCMAKE_BUILD_TYPE=Release
cmake --build twinpad/build -j
ctest --test-dir twinpad/build --output-on-failure
```

El resultado es `twinpad/build/libtwinpad.so` (o `.dylib`/`.dll`).

Después RetroArch con el pegamento activado (está desactivado por defecto, como
el resto de extras):

```bash
./configure --enable-twinpad
make -j
```

## Cargarlo en RetroArch

El pegamento busca la biblioteca, por orden:

1. `TWINPAD_PLUGIN=/ruta/libtwinpad.so`;
2. `./libtwinpad.so` en el directorio de trabajo;
3. `libtwinpad.so` por la búsqueda del cargador (`LD_LIBRARY_PATH`, rpath, caché).

Variables:

| Variable | Efecto |
|---|---|
| `TWINPAD_PLUGIN` | ruta explícita de la biblioteca |
| `TWINPAD=0` | desactiva el host sin quitar la biblioteca |
| `TWINPAD_SCREEN` | recorte de la Segunda pantalla (ver arriba) |
| `TWINPAD_IPC_PORT` | puerto del Servidor, solo al compilar el plugin |

El `game_id` anunciado es `retroarch` y el anuncio sale por el canal primario
(`127.0.0.1:8421`), igual que Cemu, Dusklight y Eden Duo.

## Límites de esta primera versión

- Solo hay vídeo cuando el core entrega píxeles en CPU (render por software).
  Un core con render por GPU (p. ej. Citra) llega como `RETRO_HW_FRAME_BUFFER_VALID`
  y el plugin no tiene readback todavía.
- El puntero va normalizado al cuadro del core; si el core dibuja las pantallas
  con un layout distinto del apilado/lado a lado, hay que fijar `TWINPAD_SCREEN`.
- No hay inercia, rumble ni cambio de pantalla: el wire los define para otros
  hosts y aquí no hay aún consumidor.
