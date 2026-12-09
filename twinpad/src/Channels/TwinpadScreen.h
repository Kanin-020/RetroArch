#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// La Segunda pantalla dentro del cuadro del core. DS y 3DS dibujan las dos
// pantallas en un solo framebuffer, así que la Segunda pantalla es un recorte:
// abajo cuando el layout es apilado (el táctil del DS/3DS es la inferior) y a la
// derecha cuando es lado a lado. El emulador no expone la pantalla por separado
// y no hay API de segunda pantalla en libretro, así que la geometría es una
// convención, sobreescribible con TWINPAD_SCREEN=top|bottom|left|right|full.
namespace twinpad {

struct ScreenRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 1.0f;
    float h = 1.0f;
};

// `core_name` puede ser NULL; hoy solo se usa para diagnósticos.
ScreenRect secondScreenRect(unsigned width, unsigned height, const char* core_name);

// Recorta el rect y convierte el formato del core a RGBA8 empaquetado, de
// arriba abajo. `out` queda con crop_w*crop_h*4 bytes, ya redondeados en píxeles
// (los tamaños de salida los devuelve por `crop_w`/`crop_h`). `pix_fmt` es
// TWINPAD_PIXFMT_*.
bool cropToRgba(const uint8_t* pixels, unsigned width, unsigned height, size_t pitch,
    unsigned pix_fmt, const ScreenRect& rect, std::vector<uint8_t>& out,
    unsigned& crop_w, unsigned& crop_h);

}  // namespace twinpad
