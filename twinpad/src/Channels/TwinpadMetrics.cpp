#include "Channels/TwinpadMetrics.h"

#include <twinpad_client.h>

#include <chrono>
#include <vector>

namespace twinpad {
namespace {

std::string pixelConvertJson(uint64_t count, uint64_t totalNs, uint64_t maxNs) {
    if (count == 0)
        return {};
    const uint64_t capped = count > kVideoMetricsCountCap ? kVideoMetricsCountCap : count;
    return std::string("{\"stage\":\"pixel_convert\",\"count\":") + std::to_string(capped) +
        ",\"avg_us\":" + std::to_string(totalNs / count / 1000) +
        ",\"max_us\":" + std::to_string(maxNs / 1000) + "}";
}

}  // namespace

uint64_t monotonicMs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

uint64_t monotonicNs() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool hudDetailsDue(uint64_t nowMs, uint64_t lastSentMs) {
    if (lastSentMs == 0)
        return true;
    if (nowMs < lastSentMs)
        return false;
    return nowMs - lastSentMs >= kVideoMetricsRefreshMs;
}

void VideoMetrics::recordPixelConvert(uint64_t elapsedNs) {
    ++m_pixelConvertCount;
    m_pixelConvertTotalNs += elapsedNs;
    if (elapsedNs > m_pixelConvertMaxNs)
        m_pixelConvertMaxNs = elapsedNs;
}

bool VideoMetrics::closeWindowIfDue(uint64_t nowMs, std::string& stagesJson) {
    stagesJson.clear();
    if (!m_windowOpen) {
        m_windowOpen = true;
        m_lastWindowMs = nowMs;
        return false;
    }
    if (nowMs < m_lastWindowMs || nowMs - m_lastWindowMs < kVideoMetricsWindowMs)
        return false;

    stagesJson = pixelConvertJson(m_pixelConvertCount, m_pixelConvertTotalNs,
        m_pixelConvertMaxNs);
    m_lastWindowMs = nowMs;
    clearCounters();
    return true;
}

void VideoMetrics::reset() {
    m_lastWindowMs = 0;
    m_windowOpen = false;
    clearCounters();
}

void VideoMetrics::clearCounters() {
    m_pixelConvertCount = 0;
    m_pixelConvertTotalNs = 0;
    m_pixelConvertMaxNs = 0;
}

std::string buildVideoStatsLine(bool hardwareActive, unsigned inWidth, unsigned inHeight,
    unsigned outWidth, unsigned outHeight, const std::string& stagesJson) {
    std::vector<char> buffer(512 + stagesJson.size(), '\0');
    const unsigned long written = twinpad_client_build_stats_line(
        static_cast<unsigned long>(kVideoMetricsWindowMs), hardwareActive ? 1 : 0, inWidth,
        inHeight, outWidth, outHeight, stagesJson.c_str(), "", buffer.data(),
        static_cast<unsigned long>(buffer.size()));
    if (written == 0)
        return {};
    return std::string(buffer.data(), written);
}

}  // namespace twinpad
