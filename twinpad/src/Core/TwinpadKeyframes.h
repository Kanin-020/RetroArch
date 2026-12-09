#pragma once

#include <cstdint>

// Respaldo de keyframe por reloj (SPEC-006 R15: «respaldo cada ~2 s»).
//
// El Servidor solo anuncia `stream_start` —y el relay media solo entrega su
// primera access unit— cuando ve un IDR. Atar ese respaldo al número de frames
// del encoder (como hace `uiIntraPeriod`) deja al teléfono en negro cuando el
// juego dibuja poco: en el título, los menús y la pausa el lienzo cambia a
// 1–9 fps, así que 60 frames pueden ser un minuto sin IDR. Este planificador
// cuenta tiempo real y no conoce el wire ni el encoder: el cliente le pregunta
// si toca forzar y le informa de cada AU codificada.
namespace twinpad {

class KeyframeScheduler {
public:
    // Presupuesto de SPEC-006 R15 para el keyframe de respaldo.
    static constexpr uint64_t kIntervalUs = 2'000'000;

    // ¿Toca forzar un IDR en el frame que se va a codificar? El primero también
    // lo pide: una conexión nueva necesita SPS/PPS antes de cualquier imagen.
    bool Due(uint64_t nowUs) const {
        if (!mSeen) {
            return true;
        }
        return nowUs >= mLastIdrUs && nowUs - mLastIdrUs >= kIntervalUs;
    }

    // Registra el resultado de `encode`: solo un IDR reinicia el plazo.
    void NoteEncoded(bool idr, uint64_t nowUs) {
        if (!idr) {
            return;
        }
        mSeen = true;
        mLastIdrUs = nowUs;
    }

private:
    bool mSeen = false;
    uint64_t mLastIdrUs = 0;
};

}  // namespace twinpad
