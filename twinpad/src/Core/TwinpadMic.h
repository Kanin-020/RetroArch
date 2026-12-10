#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>

// Cola de PCM del micrófono del teléfono (SPEC-006 §4, CR-035/CR-175).
//
// El hilo de red empuja los `mic_chunk` ya validados a 32 kHz; el hilo del core
// los consume desde read_mic. La cola es FIFO con drop-old de 1 s y solo
// conserva muestras con la demanda vigente: al abrir/cerrar el micrófono se
// descarta lo pendiente para que un `on` nuevo no reproduzca audio viejo.
namespace twinpad {

class MicBuffer {
public:
    static constexpr unsigned kSampleRate = 32000;
    static constexpr size_t kCapacity = kSampleRate;  // 1 s

    void reset();
    void setDemand(bool on);
    bool demand() const;

    // Ignora el PCM si no hay demanda vigente. Si el bloque no cabe, descarta
    // las muestras más antiguas.
    void push(const int16_t* samples, size_t count);

    // Rellena `count` muestras a `rate` Hz. Devuelve 0 con el micrófono
    // desactivado; con la demanda activa pero sin datos, rellena silencio.
    size_t read(int16_t* samples, size_t count, unsigned rate);

private:
    mutable std::mutex mMutex;
    std::deque<int16_t> mSamples;
    // Índice absoluto de mSamples.front() en el flujo de 32 kHz.
    uint64_t mBase = 0;
    // Posición absoluta (con fracción) de la siguiente muestra de salida.
    double mNext = 0.0;
    bool mDemand = false;
};

}  // namespace twinpad
