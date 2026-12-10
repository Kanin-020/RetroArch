#include "Channels/TwinpadScreen.h"

#include "api.h"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace twinpad {
namespace {

bool equalsIgnoreCase(const char* value, const char* expected) {
    if (value == nullptr || expected == nullptr)
        return false;
    while (*value != '\0' && *expected != '\0') {
        if (std::tolower(static_cast<unsigned char>(*value)) !=
            std::tolower(static_cast<unsigned char>(*expected)))
            return false;
        ++value;
        ++expected;
    }
    return *value == '\0' && *expected == '\0';
}

bool rectFromEnv(ScreenRect& out) {
    const char* value = std::getenv("TWINPAD_SCREEN");
    if (value == nullptr || value[0] == '\0')
        return false;
    if (std::strcmp(value, "top") == 0)
        out = ScreenRect{0.0f, 0.0f, 1.0f, 0.5f};
    else if (std::strcmp(value, "bottom") == 0)
        out = ScreenRect{0.0f, 0.5f, 1.0f, 0.5f};
    else if (std::strcmp(value, "left") == 0)
        out = ScreenRect{0.0f, 0.0f, 0.5f, 1.0f};
    else if (std::strcmp(value, "right") == 0)
        out = ScreenRect{0.5f, 0.0f, 0.5f, 1.0f};
    else if (std::strcmp(value, "full") == 0)
        out = ScreenRect{0.0f, 0.0f, 1.0f, 1.0f};
    else
        return false;
    return true;
}

unsigned roundFraction(float fraction, unsigned extent) {
    const long value = static_cast<long>(fraction * static_cast<float>(extent) + 0.5f);
    if (value < 0)
        return 0;
    if (value > static_cast<long>(extent))
        return extent;
    return static_cast<unsigned>(value);
}

inline uint8_t scale5(unsigned value) {
    return static_cast<uint8_t>((value * 255u + 15u) / 31u);
}

inline uint8_t scale6(unsigned value) {
    return static_cast<uint8_t>((value * 255u + 31u) / 63u);
}

}  // namespace

bool twinpadLayoutEnabled() {
    return equalsIgnoreCase(std::getenv("TWINPAD_LAYOUT"), "twinpad");
}

ScreenRect topScreenRect(unsigned width, unsigned height, bool twinpad_layout) {
    ScreenRect rect;
    if (width == 0 || height == 0)
        return rect;
    // Sin el layout Twinpad el PC ve lo mismo que el teléfono: el cuadro entero.
    if (!twinpad_layout)
        return rect;
    // Apilado (DS 256x384, 3DS 400x480): la superior es la de arriba.
    if (static_cast<unsigned long long>(height) * 100u >=
        static_cast<unsigned long long>(width) * 115u)
        return ScreenRect{0.0f, 0.0f, 1.0f, 0.5f};
    // Lado a lado (DS 512x192, 3DS 720x240): la superior es la de la izquierda.
    if (static_cast<unsigned long long>(width) * 100u >=
        static_cast<unsigned long long>(height) * 200u)
        return ScreenRect{0.0f, 0.0f, 0.5f, 1.0f};
    // Una sola pantalla: no hay nada que recortar.
    return rect;
}

ScreenRect secondScreenRect(unsigned width, unsigned height, bool twinpad_layout) {
    ScreenRect rect;
    if (rectFromEnv(rect))
        return rect;
    if (width == 0 || height == 0)
        return rect;
    // Sin el layout Twinpad no se recorta: el teléfono ve lo mismo que el PC.
    if (!twinpad_layout)
        return rect;
    // Apilado (DS 256x384, 3DS 400x480): la táctil es la de abajo.
    if (static_cast<unsigned long long>(height) * 100u >=
        static_cast<unsigned long long>(width) * 115u)
        return ScreenRect{0.0f, 0.5f, 1.0f, 0.5f};
    // Lado a lado (DS 512x192, 3DS 720x240): la táctil es la de la derecha.
    if (static_cast<unsigned long long>(width) * 100u >=
        static_cast<unsigned long long>(height) * 200u)
        return ScreenRect{0.5f, 0.0f, 0.5f, 1.0f};
    // Una sola pantalla: no hay nada que recortar.
    return rect;
}

bool cropToRgba(const uint8_t* pixels, unsigned width, unsigned height, size_t pitch,
    unsigned pix_fmt, const ScreenRect& rect, std::vector<uint8_t>& out,
    unsigned& crop_w, unsigned& crop_h) {
    if (pixels == nullptr || width == 0 || height == 0)
        return false;

    const unsigned x0 = roundFraction(rect.x, width);
    const unsigned y0 = roundFraction(rect.y, height);
    const unsigned x1 = roundFraction(rect.x + rect.w, width);
    const unsigned y1 = roundFraction(rect.y + rect.h, height);
    if (x1 <= x0 || y1 <= y0)
        return false;

    crop_w = x1 - x0;
    crop_h = y1 - y0;
    out.resize(static_cast<size_t>(crop_w) * crop_h * 4u);

    for (unsigned y = 0; y < crop_h; ++y) {
        const uint8_t* src = pixels + static_cast<size_t>(y + y0) * pitch;
        uint8_t* dst = out.data() + static_cast<size_t>(y) * crop_w * 4u;
        for (unsigned x = 0; x < crop_w; ++x) {
            uint8_t r = 0, g = 0, b = 0;
            switch (pix_fmt) {
            case TWINPAD_PIXFMT_XRGB8888: {
                // XRGB8888 en memoria little-endian: B, G, R, X.
                const uint8_t* p = src + static_cast<size_t>(x + x0) * 4u;
                b = p[0];
                g = p[1];
                r = p[2];
                break;
            }
            case TWINPAD_PIXFMT_RGB565: {
                const uint8_t* p = src + static_cast<size_t>(x + x0) * 2u;
                const unsigned v = static_cast<unsigned>(p[0]) | (static_cast<unsigned>(p[1]) << 8);
                r = scale5((v >> 11) & 0x1fu);
                g = scale6((v >> 5) & 0x3fu);
                b = scale5(v & 0x1fu);
                break;
            }
            case TWINPAD_PIXFMT_0RGB1555: {
                const uint8_t* p = src + static_cast<size_t>(x + x0) * 2u;
                const unsigned v = static_cast<unsigned>(p[0]) | (static_cast<unsigned>(p[1]) << 8);
                r = scale5((v >> 10) & 0x1fu);
                g = scale5((v >> 5) & 0x1fu);
                b = scale5(v & 0x1fu);
                break;
            }
            default:
                return false;
            }
            *dst++ = r;
            *dst++ = g;
            *dst++ = b;
            *dst++ = 0xff;
        }
    }
    return true;
}

}  // namespace twinpad
