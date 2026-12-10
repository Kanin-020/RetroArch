#include "api.h"

#include "Channels/TwinpadPad.h"
#include "Channels/TwinpadScreen.h"
#include "Client/TwinpadClient.h"

#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

// Punto de entrada del plugin. El pegamento de RetroArch no enlaza contra este
// archivo: lo carga con dlopen() y busca los símbolos de api.h. Aquí no hay
// ninguna cabecera de RetroArch ni de libretro; toda la conversión de formato y
// la geometría del recorte viven en Channels/TwinpadScreen.

namespace {

twinpad::Client sClient;
std::atomic<bool> sEnabled{true};
std::atomic<bool> sLayout{false};
std::atomic<bool> sStarted{false};
std::mutex sLifecycleMutex;
std::atomic<unsigned> sFrameWidth{0};
std::atomic<unsigned> sFrameHeight{0};

// El core escribe frames desde su hilo de vídeo; el snapshot se lee desde el
// hilo de input. El cliente ya entrega ambos con su propio candado corto (nunca
// durante I/O), así que aquí no hace falta otro.
std::vector<uint8_t> sRgba;

bool layoutEnabled() {
    return sLayout.load(std::memory_order_acquire) || twinpad::twinpadLayoutEnabled();
}

}  // namespace

extern "C" {

int twinpad_api_version(void) {
    return TWINPAD_API_VERSION;
}

int twinpad_available(void) {
    return 1;
}

int twinpad_connected(void) {
    return sStarted.load(std::memory_order_acquire) && sClient.connected() ? 1 : 0;
}

int twinpad_enabled(void) {
    return sEnabled.load(std::memory_order_acquire) ? 1 : 0;
}

void twinpad_set_enabled(int enabled) {
    sEnabled.store(enabled != 0, std::memory_order_release);
    if (!enabled)
        twinpad_stop();
}

void twinpad_set_layout(int enabled) {
    sLayout.store(enabled != 0, std::memory_order_release);
}

void twinpad_start(const char* /*core_name*/) {
    if (!sEnabled.load(std::memory_order_acquire))
        return;
    std::lock_guard<std::mutex> lock{sLifecycleMutex};
    if (sStarted.load(std::memory_order_acquire))
        return;
    sClient.start();
    sStarted.store(true, std::memory_order_release);
}

void twinpad_stop(void) {
    std::lock_guard<std::mutex> lock{sLifecycleMutex};
    if (!sStarted.load(std::memory_order_acquire))
        return;
    sClient.stop();
    sStarted.store(false, std::memory_order_release);
}

int twinpad_frame(const void* pixels, unsigned width, unsigned height, size_t pitch,
    unsigned pix_fmt) {
    if (!sEnabled.load(std::memory_order_acquire) || pixels == nullptr || width == 0 ||
        height == 0)
        return 0;
    // El primer cuadro arranca el hilo de red; a partir de ahí solo se publica
    // si hay teléfono, para no convertir ni copiar sin destino.
    if (!sStarted.load(std::memory_order_acquire))
        twinpad_start(nullptr);
    if (!twinpad_connected())
        return 0;

    sFrameWidth.store(width, std::memory_order_relaxed);
    sFrameHeight.store(height, std::memory_order_relaxed);

    const twinpad::ScreenRect rect =
        twinpad::secondScreenRect(width, height, layoutEnabled());
    unsigned crop_w = 0;
    unsigned crop_h = 0;
    if (!twinpad::cropToRgba(static_cast<const uint8_t*>(pixels), width, height, pitch, pix_fmt,
            rect, sRgba, crop_w, crop_h))
        return 0;

    return sClient.publishFrame(std::move(sRgba), crop_w, crop_h) ? 1 : 0;
}

int twinpad_snapshot(twinpad_state* out) {
    return twinpad_snapshot_player(1, out);
}

int twinpad_snapshot_player(unsigned player, twinpad_state* out) {
    if (out == nullptr || !twinpad_connected() || player < 1 ||
        player > twinpad::kMaxTwinpadPlayers)
        return 0;

    twinpad::InputReport report;
    if (!sClient.takeInput(static_cast<uint8_t>(player), report)) {
        std::memset(out, 0, sizeof(*out));
        return 1;
    }

    twinpad::mapInput(report, *out);
    // CR-174: el táctil compartido es el del jugador 1; los demás no lo llevan.
    const bool touch = player == 1 && report.touchPressed;
    out->has_touch = touch ? 1 : 0;
    out->touch_x = player == 1 ? report.touchX : 0;
    out->touch_y = player == 1 ? report.touchY : 0;
    out->touch_pressed = touch ? 1 : 0;
    return 1;
}

int twinpad_mic_open(unsigned rate) {
    (void)rate;
    if (!sEnabled.load(std::memory_order_acquire))
        return 0;
    if (!sStarted.load(std::memory_order_acquire))
        twinpad_start(nullptr);
    // Una apertura nueva no arrastra PCM de una demanda anterior. El core
    // activa el micrófono con `twinpad_mic_set_state(1)` cuando lo necesita.
    sClient.setMicDemand(false);
    return 1;
}

void twinpad_mic_close(void) {
    sClient.setMicDemand(false);
}

void twinpad_mic_set_state(int on) {
    if (!sEnabled.load(std::memory_order_acquire))
        return;
    sClient.setMicDemand(on != 0);
}

int twinpad_mic_read(int16_t* samples, unsigned count, unsigned rate) {
    if (samples == nullptr || count == 0)
        return 0;
    return static_cast<int>(sClient.readMic(samples, count, rate));
}

int twinpad_top_rect(unsigned width, unsigned height, unsigned* x, unsigned* y, unsigned* w,
    unsigned* h) {
    if (x == nullptr || y == nullptr || w == nullptr || h == nullptr || width == 0 ||
        height == 0 || !layoutEnabled())
        return 0;
    const twinpad::ScreenRect rect = twinpad::topScreenRect(width, height, true);
    if (rect.w >= 1.0f && rect.h >= 1.0f)
        return 0;
    *x = static_cast<unsigned>(rect.x * static_cast<float>(width) + 0.5f);
    *y = static_cast<unsigned>(rect.y * static_cast<float>(height) + 0.5f);
    *w = static_cast<unsigned>(rect.w * static_cast<float>(width) + 0.5f);
    *h = static_cast<unsigned>(rect.h * static_cast<float>(height) + 0.5f);
    return (*w != 0 && *h != 0) ? 1 : 0;
}

int twinpad_screen_rect(float* x, float* y, float* w, float* h) {
    if (x == nullptr || y == nullptr || w == nullptr || h == nullptr)
        return 0;
    const unsigned width = sFrameWidth.load(std::memory_order_relaxed);
    const unsigned height = sFrameHeight.load(std::memory_order_relaxed);
    if (width == 0 || height == 0)
        return 0;
    const twinpad::ScreenRect rect =
        twinpad::secondScreenRect(width, height, layoutEnabled());
    *x = rect.x;
    *y = rect.y;
    *w = rect.w;
    *h = rect.h;
    return 1;
}

}  // extern "C"
