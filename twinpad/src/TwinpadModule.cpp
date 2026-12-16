#include "api.h"

#include "Channels/TwinpadMetrics.h"
#include "Channels/TwinpadNfc.h"
#include "Channels/TwinpadPad.h"
#include "Channels/TwinpadScreen.h"

// El wire, el transporte, el encoder y la cola del micrófono viven en el SDK de
// integración (CR-180, ADR-012). Este plugin aporta solo los enganches de
// libretro: el recorte del cuadro, el mapeo al RetroPad y el ciclo de vida.
#include <twinpad_client.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

// Punto de entrada del plugin. El pegamento de RetroArch no enlaza contra este
// archivo: lo carga con dlopen() y busca los símbolos de api.h. Aquí no hay
// ninguna cabecera de RetroArch ni de libretro; toda la conversión de formato y
// la geometría del recorte viven en Channels/TwinpadScreen.

namespace {

twinpad_client* sClient = nullptr;
std::atomic<bool> sEnabled{true};
std::atomic<bool> sLayout{false};
std::atomic<bool> sStarted{false};
std::mutex sLifecycleMutex;
std::atomic<unsigned> sFrameWidth{0};
std::atomic<unsigned> sFrameHeight{0};
std::atomic<bool> sWasConnected{false};
// CR-218: el host informa si su ventana está en primer plano; solo entonces
// el táctil se expone al core y se publica `input_capture` al Servidor.
std::atomic<bool> sCapture{false};
// Último `on` publicado: -1 = sin publicar en la conexión actual.
std::atomic<int> sCaptureSent{-1};
std::mutex sNfcMutex;
std::mutex sMetricsMutex;
twinpad::VideoMetrics sVideoMetrics;
std::string sLastWindowStagesJson;
uint64_t sLastHudStatsMs = 0;

// El core escribe frames desde su hilo de vídeo; el snapshot se lee desde el
// hilo de input. El cliente ya entrega ambos con su propio candado corto (nunca
// durante I/O), así que aquí no hace falta otro.
std::vector<uint8_t> sRgba;

// CR-197: última inercia de cada jugador. El wire omite `motion` en los
// reportes que no traen sensores, así que el host conserva la última muestra
// (el mismo criterio que el adaptador de Cemu). Lo lee el hilo de input, igual
// que `twinpad_snapshot`, sin candado propio.
struct MotionCache {
    bool has = false;
    twinpad_input sample{};
};
MotionCache sMotion[TWINPAD_CLIENT_MAX_PLAYERS];

bool layoutEnabled() {
    return sLayout.load(std::memory_order_acquire) || twinpad::twinpadLayoutEnabled();
}

void clearNfcBridge() {
    std::lock_guard<std::mutex> lock{sNfcMutex};
    twinpad::removeNfcBridgeFile(twinpad::nfcBridgePath());
}

void resetVideoMetrics() {
    std::lock_guard<std::mutex> lock{sMetricsMutex};
    sVideoMetrics.reset();
    sLastWindowStagesJson.clear();
    sLastHudStatsMs = 0;
}

void sendVideoStatsIfDue(unsigned inputWidth, unsigned inputHeight) {
    if (sClient == nullptr)
        return;
    const uint64_t nowMs = twinpad::monotonicMs();
    std::string stagesJson;
    bool due = false;
    {
        std::lock_guard<std::mutex> lock{sMetricsMutex};
        std::string closedStages;
        const bool windowClosed = sVideoMetrics.closeWindowIfDue(nowMs, closedStages);
        if (windowClosed)
            sLastWindowStagesJson = std::move(closedStages);
        if (windowClosed || twinpad::hudDetailsDue(nowMs, sLastHudStatsMs)) {
            sLastHudStatsMs = nowMs;
            stagesJson = sLastWindowStagesJson;
            due = true;
        }
    }
    if (!due)
        return;
    const bool hardware = twinpad_client_hardware_encoder_active(sClient) != 0;
    const std::string line = twinpad::buildVideoStatsLine(hardware, inputWidth, inputHeight,
        inputWidth, inputHeight, stagesJson);
    if (!line.empty())
        twinpad_client_send_line(sClient, line.c_str());
}

void syncCapture() {
    std::lock_guard<std::mutex> lock{sLifecycleMutex};
    if (!sStarted.load(std::memory_order_acquire) || sClient == nullptr ||
        twinpad_client_connected(sClient) == 0) {
        sCaptureSent.store(-1, std::memory_order_release);
        return;
    }
    const int on = sCapture.load(std::memory_order_acquire) ? 1 : 0;
    if (sCaptureSent.load(std::memory_order_acquire) == on)
        return;
    if (twinpad_client_send_line(sClient, twinpad::captureLine(on != 0)) != 0)
        sCaptureSent.store(on, std::memory_order_release);
}

void pollNfc() {
    if (sClient == nullptr)
        return;
    twinpad_nfc_tag tag{};
    while (twinpad_client_take_nfc(sClient, &tag)) {
        std::lock_guard<std::mutex> lock{sNfcMutex};
        const std::string path = twinpad::nfcBridgePath();
        if (tag.present)
            twinpad::writeNfcBridgeFile(path, tag);
        else
            twinpad::removeNfcBridgeFile(path);
    }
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
    const bool connected =
        sStarted.load(std::memory_order_acquire) && twinpad_client_connected(sClient) != 0;
    if (!connected && sWasConnected.exchange(false, std::memory_order_acq_rel)) {
        clearNfcBridge();
        resetVideoMetrics();
    } else if (connected)
        sWasConnected.store(true, std::memory_order_release);
    syncCapture();
    return connected ? 1 : 0;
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

void twinpad_set_capture(int capturing) {
    sCapture.store(capturing != 0, std::memory_order_release);
    syncCapture();
}

void twinpad_start(const char* /*core_name*/) {
    if (!sEnabled.load(std::memory_order_acquire))
        return;
    std::lock_guard<std::mutex> lock{sLifecycleMutex};
    if (sStarted.load(std::memory_order_acquire))
        return;
    if (sClient == nullptr) {
        twinpad_client_config config{};
        config.game_id = "retroarch";
        config.game_name = "RetroArch";
        // CR-218: consume solo el táctil en primer plano; el resto del
        // reporte lo espeja el Servidor en el DualSense virtual.
        config.capabilities = "\"second_screen\",\"touch_consumption\"";
        config.input_consumption = 0;
        sClient = twinpad_client_create(&config);
    }
    if (sClient == nullptr)
        return;
    resetVideoMetrics();
    sCaptureSent.store(-1, std::memory_order_release);
    twinpad_client_start(sClient);
    sStarted.store(true, std::memory_order_release);
}

void twinpad_stop(void) {
    std::lock_guard<std::mutex> lock{sLifecycleMutex};
    if (!sStarted.load(std::memory_order_acquire))
        return;
    clearNfcBridge();
    resetVideoMetrics();
    sWasConnected.store(false, std::memory_order_release);
    sCaptureSent.store(-1, std::memory_order_release);
    twinpad_client_destroy(sClient);
    sClient = nullptr;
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
    pollNfc();

    sFrameWidth.store(width, std::memory_order_relaxed);
    sFrameHeight.store(height, std::memory_order_relaxed);

    const twinpad::ScreenRect rect =
        twinpad::secondScreenRect(width, height, layoutEnabled());
    unsigned crop_w = 0;
    unsigned crop_h = 0;
    const uint64_t convertStartNs = twinpad::monotonicNs();
    if (!twinpad::cropToRgba(static_cast<const uint8_t*>(pixels), width, height, pitch, pix_fmt,
            rect, sRgba, crop_w, crop_h))
        return 0;
    const uint64_t convertElapsedNs = twinpad::monotonicNs() - convertStartNs;
    {
        std::lock_guard<std::mutex> lock{sMetricsMutex};
        sVideoMetrics.recordPixelConvert(convertElapsedNs);
    }

    const int published = twinpad_client_publish_frame(sClient, sRgba.data(), crop_w, crop_h);
    sendVideoStatsIfDue(crop_w, crop_h);
    return published;
}

int twinpad_snapshot(twinpad_state* out) {
    return twinpad_snapshot_player(1, out);
}

int twinpad_snapshot_player(unsigned player, twinpad_state* out) {
    if (out == nullptr || !twinpad_connected() || player < 1 ||
        player > TWINPAD_CLIENT_MAX_PLAYERS)
        return 0;

    twinpad_input report{};
    if (!twinpad_client_take_input(sClient, player, &report)) {
        std::memset(out, 0, sizeof(*out));
        return 1;
    }

    twinpad::mapInput(report, *out);
    // CR-174/CR-218: el táctil compartido es el del jugador 1 y solo se
    // expone mientras la ventana del host está en primer plano.
    twinpad::applyTouch(report, sCapture.load(std::memory_order_acquire), player, *out);
    return 1;
}

int twinpad_sensor(unsigned player, unsigned id, float* value) {
    if (value == nullptr || sClient == nullptr || player < 1 ||
        player > TWINPAD_CLIENT_MAX_PLAYERS)
        return 0;

    MotionCache& cache = sMotion[player - 1];
    twinpad_input report{};
    if (twinpad_client_take_input(sClient, player, &report) && report.has_motion) {
        cache.has = true;
        cache.sample = report;
    }
    if (!cache.has)
        return 0;
    return twinpad::sensorValue(cache.sample, id, value) ? 1 : 0;
}

int twinpad_mic_open(unsigned rate) {
    (void)rate;
    if (!sEnabled.load(std::memory_order_acquire))
        return 0;
    if (!sStarted.load(std::memory_order_acquire))
        twinpad_start(nullptr);
    // Una apertura nueva no arrastra PCM de una demanda anterior. El core
    // activa el micrófono con `twinpad_mic_set_state(1)` cuando lo necesita.
    twinpad_client_set_mic_demand(sClient, 0);
    return 1;
}

void twinpad_mic_close(void) {
    twinpad_client_set_mic_demand(sClient, 0);
}

void twinpad_mic_set_state(int on) {
    if (!sEnabled.load(std::memory_order_acquire))
        return;
    twinpad_client_set_mic_demand(sClient, on != 0 ? 1 : 0);
}

int twinpad_mic_read(int16_t* samples, unsigned count, unsigned rate) {
    if (samples == nullptr || count == 0)
        return 0;
    return static_cast<int>(twinpad_client_read_mic(sClient, samples, count, rate));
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
        twinpad::touchScreenRect(width, height, layoutEnabled());
    *x = rect.x;
    *y = rect.y;
    *w = rect.w;
    *h = rect.h;
    return 1;
}

}  // extern "C"
