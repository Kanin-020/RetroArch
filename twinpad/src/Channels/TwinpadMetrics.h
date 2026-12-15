#pragma once

#include <cstdint>
#include <string>

// Métricas de la etapa de host del plugin (SPEC-002 R26/R26a, CR-053/CR-147):
// la ventana de 5 s agrega `pixel_convert` y la línea `video_stage_stats`
// refresca detalles cada ≤1 s con las etapas de la última ventana cerrada.
namespace twinpad {

constexpr uint64_t kVideoMetricsWindowMs = 5000;
constexpr uint64_t kVideoMetricsRefreshMs = 1000;
constexpr uint64_t kVideoMetricsCountCap = 100000;

uint64_t monotonicMs();
uint64_t monotonicNs();

bool hudDetailsDue(uint64_t nowMs, uint64_t lastSentMs);

class VideoMetrics {
public:
    void recordPixelConvert(uint64_t elapsedNs);

    // La primera llamada abre la ventana en `nowMs`. Las siguientes cierran
    // cuando pasan 5 s, dejan el JSON de etapas en `stagesJson` (vacío si no
    // hubo frames) y reinician los contadores.
    bool closeWindowIfDue(uint64_t nowMs, std::string& stagesJson);

    void reset();

private:
    void clearCounters();

    uint64_t m_lastWindowMs = 0;
    bool m_windowOpen = false;
    uint64_t m_pixelConvertCount = 0;
    uint64_t m_pixelConvertTotalNs = 0;
    uint64_t m_pixelConvertMaxNs = 0;
};

// El SDK serializa la línea `video_stage_stats`; el host aporta su fragmento
// de etapas y geometría. `events` queda vacío: RetroArch no tiene eventos de
// flujo propios como el readback de Cemu.
std::string buildVideoStatsLine(bool hardwareActive, unsigned inWidth, unsigned inHeight,
    unsigned outWidth, unsigned outHeight, const std::string& stagesJson);

}  // namespace twinpad
