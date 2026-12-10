#include "Core/TwinpadMic.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace twinpad {

void MicBuffer::reset() {
    std::lock_guard<std::mutex> lock{mMutex};
    mSamples.clear();
    mBase = 0;
    mNext = 0.0;
}

void MicBuffer::setDemand(bool on) {
    std::lock_guard<std::mutex> lock{mMutex};
    mDemand = on;
    mSamples.clear();
    mBase = 0;
    mNext = 0.0;
}

bool MicBuffer::demand() const {
    std::lock_guard<std::mutex> lock{mMutex};
    return mDemand;
}

void MicBuffer::push(const int16_t* samples, size_t count) {
    if (samples == nullptr || count == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock{mMutex};
    if (!mDemand) {
        return;
    }

    // Un bloque mayor que la cola: solo interesa su cola (lo más reciente).
    if (count > kCapacity) {
        const size_t skip = count - kCapacity;
        samples += skip;
        count = kCapacity;
    }

    while (mSamples.size() + count > kCapacity) {
        mSamples.pop_front();
        ++mBase;
    }
    mSamples.insert(mSamples.end(), samples, samples + count);
    if (mNext < static_cast<double>(mBase)) {
        mNext = static_cast<double>(mBase);
    }
}

size_t MicBuffer::read(int16_t* samples, size_t count, unsigned rate) {
    if (samples == nullptr || count == 0) {
        return 0;
    }
    std::lock_guard<std::mutex> lock{mMutex};
    if (!mDemand) {
        return 0;
    }

    const double outputRate = rate != 0 ? static_cast<double>(rate) : kSampleRate;
    const double step = static_cast<double>(kSampleRate) / outputRate;
    size_t produced = 0;

    for (; produced < count; ++produced) {
        const double position = mNext + static_cast<double>(produced) * step;
        const uint64_t index = static_cast<uint64_t>(position);
        if (index < mBase || index >= mBase + mSamples.size()) {
            break;
        }
        const size_t local = static_cast<size_t>(index - mBase);
        double value = static_cast<double>(mSamples[local]);
        // En el último sample no hay vecino derecho: se repite el actual en vez
        // de perder la muestra (el bloque de 32 samples entrega 32).
        if (local + 1 < mSamples.size()) {
            const double fraction = position - static_cast<double>(index);
            value = value * (1.0 - fraction) +
                static_cast<double>(mSamples[local + 1]) * fraction;
        }
        samples[produced] = static_cast<int16_t>(std::lround(value));
    }

    // Sin datos suficientes se completa con silencio y no se avanza el reloj:
    // el audio que llegue después empieza donde toca, no desplazado.
    if (produced == 0) {
        std::memset(samples, 0, count * sizeof(int16_t));
        return count;
    }
    for (size_t index = produced; index < count; ++index) {
        samples[index] = 0;
    }

    mNext += static_cast<double>(produced) * step;
    const uint64_t consumed = static_cast<uint64_t>(std::floor(mNext));
    if (consumed > mBase) {
        size_t drop = static_cast<size_t>(consumed - mBase);
        drop = std::min(drop, mSamples.size());
        mSamples.erase(mSamples.begin(), mSamples.begin() + static_cast<std::ptrdiff_t>(drop));
        mBase += drop;
        mNext -= static_cast<double>(drop);
    }
    return count;
}

}  // namespace twinpad
