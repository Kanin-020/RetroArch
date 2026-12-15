#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// La Segunda pantalla dentro del cuadro del core. Por defecto el teléfono
// duplica lo que ve el PC: se publica el cuadro completo, sin tocar el layout
// del core. El layout Twinpad (opción Twinpad de `Screen Layout`) es el
// único que reparte las pantallas: la superior se queda en el PC y la inferior
// va al teléfono. DS y 3DS dibujan las dos pantallas en un solo framebuffer,
// así que allí la Segunda pantalla es un recorte: abajo cuando el layout es
// apilado (el táctil del DS/3DS es la inferior) y a la derecha cuando es lado a
// lado. En DS lado a lado (segundo layout del core) el reparto se invierte:
// la superior va al teléfono y la inferior al PC (CR-208). No hay API de segunda
// pantalla en libretro; la geometría es una convención, sobreescribible con
// TWINPAD_SCREEN=top|bottom|left|right|full.
namespace twinpad {

struct ScreenRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 1.0f;
    float h = 1.0f;
};

// true si TWINPAD_LAYOUT=twinpad (override de desarrollo); la opción
// Twinpad de Screen Layout llega por twinpad_set_layout(). Cualquier otro
// valor duplica.
bool twinpadLayoutEnabled();

ScreenRect secondScreenRect(unsigned width, unsigned height, bool twinpad_layout);

// Rectángulo de la pantalla táctil dentro del cuadro del core, 0..1. Coincide
// con secondScreenRect salvo en el segundo layout de DS lado a lado (CR-208):
// el teléfono muestra la pantalla superior, pero el toque sigue apuntando a la
// pantalla táctil (mitad derecha del cuadro).
ScreenRect touchScreenRect(unsigned width, unsigned height, bool twinpad_layout);

// La pantalla superior dentro del cuadro del core, 0..1. Con el layout
// Twinpad es la mitad de arriba en un cuadro apilado, la izquierda en uno
// lado a lado (derecha en el segundo layout de DS lado a lado, CR-208) y el
// cuadro entero en una pantalla única (o sin layout).
ScreenRect topScreenRect(unsigned width, unsigned height, bool twinpad_layout);

// Recorta el rect y convierte el formato del core a RGBA8 empaquetado, de
// arriba abajo. `out` queda con crop_w*crop_h*4 bytes, ya redondeados en píxeles
// (los tamaños de salida los devuelve por `crop_w`/`crop_h`). `pix_fmt` es
// TWINPAD_PIXFMT_*.
bool cropToRgba(const uint8_t* pixels, unsigned width, unsigned height, size_t pitch,
    unsigned pix_fmt, const ScreenRect& rect, std::vector<uint8_t>& out,
    unsigned& crop_w, unsigned& crop_h);

}  // namespace twinpad
