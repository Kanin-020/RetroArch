// Encuadre del frame de emisión (CR-179, SPEC-003 §4.1).
//
// La resolución de `video_config` es un presupuesto de calidad y de píxeles,
// no la geometría del contenido: el frame capturado se escala al mayor
// rectángulo con SU relación de aspecto que cabe en el marco pedido, se centra
// y el resto del marco se rellena con negro opaco. El frame codificado mide
// exactamente el marco pedido; la imagen nunca se deforma.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace twinpad {

/// Rectángulo del contenido dentro del marco de emisión.
struct FitRect {
    uint32_t width;
    uint32_t height;
    uint32_t x;
    uint32_t y;
};

/// Mayor rectángulo con la relación de aspecto `src` que cabe centrado en
/// `dst`. Aritmética entera (sin coma flotante) y lados pares para I420.
inline FitRect fitPreservingAspect(uint32_t srcWidth, uint32_t srcHeight,
    uint32_t dstWidth, uint32_t dstHeight) {
    if (srcWidth == 0 || srcHeight == 0 || dstWidth == 0 || dstHeight == 0) {
        return FitRect{0, 0, 0, 0};
    }
    uint32_t width = dstWidth;
    uint32_t height = dstHeight;
    // Productos en 64 bits: 3840x2160 no desborda, pero un panel mayor sí.
    if (static_cast<uint64_t>(srcWidth) * dstHeight <= static_cast<uint64_t>(srcHeight) * dstWidth) {
        // Fuente más estrecha que el marco: pillarbox, manda la altura.
        height = dstHeight;
        width = static_cast<uint32_t>(static_cast<uint64_t>(srcWidth) * dstHeight / srcHeight);
    } else {
        // Fuente más ancha que el marco: letterbox, manda el ancho.
        width = dstWidth;
        height = static_cast<uint32_t>(static_cast<uint64_t>(srcHeight) * dstWidth / srcWidth);
    }
    width = std::clamp(width, 2u, dstWidth) & ~1u;
    height = std::clamp(height, 2u, dstHeight) & ~1u;
    return FitRect{width, height, (dstWidth - width) / 2, (dstHeight - height) / 2};
}

/// Copia `src` (RGBA) al marco `dstWidth`x`dstHeight`: contenido escalado
/// nearest-neighbor dentro de `fit`, barras negras opacas alrededor.
inline void letterboxRgba(const uint8_t* src, uint32_t srcWidth, uint32_t srcHeight,
    uint32_t dstWidth, uint32_t dstHeight, const FitRect& fit,
    std::vector<uint8_t>& out) {
    out.assign(static_cast<size_t>(dstWidth) * dstHeight * 4, 0);
    if (src == nullptr || srcWidth == 0 || srcHeight == 0 || dstWidth == 0 ||
        dstHeight == 0 || fit.width == 0 || fit.height == 0) {
        return;
    }
    // Negro opaco en todo el marco; con el alfa en 0 la conversión a I420
    // tomaría el negro transparente del buffer.
    for (size_t alpha = 3; alpha < out.size(); alpha += 4) {
        out[alpha] = 0xFF;
    }
    for (uint32_t y = 0; y < fit.height; ++y) {
        const uint32_t srcRow = std::min(srcHeight - 1, y * srcHeight / fit.height);
        const uint8_t* row = src + static_cast<size_t>(srcRow) * srcWidth * 4;
        uint8_t* dstRow = out.data() + (static_cast<size_t>(fit.y + y) * dstWidth + fit.x) * 4;
        for (uint32_t x = 0; x < fit.width; ++x) {
            const uint32_t srcCol = std::min(srcWidth - 1, x * srcWidth / fit.width);
            const uint8_t* pixel = row + static_cast<size_t>(srcCol) * 4;
            std::memcpy(dstRow + static_cast<size_t>(x) * 4, pixel, 4);
        }
    }
}

}  // namespace twinpad
