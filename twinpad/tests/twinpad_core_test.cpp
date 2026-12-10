// Test de host del plugin Twinpad de RetroArch: wire (base64url, NDJSON,
// parseo estricto), mapeo al RetroPad y recorte de la Segunda pantalla.
// No necesita RetroArch, ni libretro, ni un core.
//
// Contrato de referencia (repo Twinpad): SPEC-006 §4/§7, SPEC-004 §4,
// SPEC-003 §4.
//
// Se compila y ejecuta suelto (sin gtest): ver README §Verificar.

#include "Channels/TwinpadPad.h"
#include "Channels/TwinpadScreen.h"
#include "Core/TwinpadKeyframes.h"
#include "Core/TwinpadMic.h"
#include "Core/TwinpadProtocol.h"
#include "Video/TwinpadScale.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace twinpad;

int sFailures = 0;

void Check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FALLO: %s\n", what);
        ++sFailures;
    }
}

void TestAnnounce() {
    const auto line = BuildAnnounceLine();
    Check(line.find("\"type\":\"game_announce\"") != std::string::npos, "anuncio: type");
    Check(line.find("\"game_id\":\"retroarch\"") != std::string::npos, "anuncio: game_id");
    Check(line.find("\"game_name\":\"RetroArch\"") != std::string::npos, "anuncio: game_name");
    Check(line.find("\"capabilities\":[\"second_screen\",\"input_consumption\"]") !=
              std::string::npos,
        "anuncio: capabilities");
}

void TestBase64Url() {
    const std::string raw = "\x00\x01\xfb\xff hello?";
    const auto encoded = Base64UrlEncode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
    Check(encoded.find('+') == std::string::npos && encoded.find('/') == std::string::npos,
        "base64url: alfabeto sin + ni /");
    Check(encoded.find('=') == std::string::npos, "base64url: sin padding");
    std::vector<uint8_t> decoded;
    Check(DecodeBase64Url(encoded, decoded), "base64url: decodifica");
    Check(std::string(decoded.begin(), decoded.end()) == raw, "base64url: ida y vuelta");
    Check(!DecodeBase64Url("A", decoded), "base64url: rechaza 4n+1");
    Check(!DecodeBase64Url("!!!!", decoded), "base64url: rechaza carácter inválido");
}

void TestLineBuffer() {
    LineBuffer buffer;
    const std::string chunk = "{\"type\":\"a\"}\n{\"type\":\"b\"}\n{\"type\":\"c\"";
    buffer.append(chunk.data(), chunk.size());
    std::string line;
    Check(buffer.next(line) && line == "{\"type\":\"a\"}", "ndjson: primera línea");
    Check(buffer.next(line) && line == "{\"type\":\"b\"}", "ndjson: segunda línea");
    Check(!buffer.next(line), "ndjson: línea incompleta no se entrega");
    buffer.append("}\r\n", 3);
    Check(buffer.next(line) && line == "{\"type\":\"c\"}", "ndjson: tolera CRLF");
}

void TestInputReport() {
    InputReport report;
    Check(ParseInputReport(
              R"({"type":"input_report","seq":7,"stick_lx":-127,"stick_ly":127,"stick_rx":0,"stick_ry":0,)"
              R"("dpad":2,"buttons":3,"trigger_l2":0,"trigger_r2":255,"touch_x":10,"touch_y":20,)"
              R"("touch_pressed":true})",
              report),
        "input_report: válido");
    Check(report.seq == 7 && report.stickLx == -127 && report.dpad == 2 && report.buttons == 3,
        "input_report: campos");
    Check(!ParseInputReport(R"({"type":"input_report","seq":1})", report),
        "input_report: campos faltantes");
    Check(!ParseInputReport(
              R"({"type":"input_report","seq":1,"stick_lx":0,"stick_ly":0,"stick_rx":0,"stick_ry":0,)"
              R"("dpad":9,"buttons":0})",
              report),
        "input_report: dpad fuera de rango");
    Check(!ParseInputReport(
              R"({"type":"input_report","seq":1,"stick_lx":0,"stick_ly":0,"stick_rx":0,"stick_ry":0,)"
              R"("dpad":8,"buttons":0,"extra":1})",
              report),
        "input_report: campo desconocido");
    // TEST-0284 (CR-174): `player` opcional 1..8, ausente = Jugador 1.
    Check(report.player == 1, "input_report: jugador por defecto");
    Check(ParseInputReport(
              R"({"type":"input_report","player":8,"seq":1,"stick_lx":0,"stick_ly":0,)"
              R"("stick_rx":0,"stick_ry":0,"dpad":8,"buttons":0,"trigger_l2":0,)"
              R"("trigger_r2":0,"touch_x":0,"touch_y":0,"touch_pressed":false})",
              report) && report.player == 8,
        "input_report: jugador 8");
    Check(!ParseInputReport(
              R"({"type":"input_report","player":0,"seq":1,"stick_lx":0,"stick_ly":0,)"
              R"("stick_rx":0,"stick_ry":0,"dpad":8,"buttons":0,"trigger_l2":0,)"
              R"("trigger_r2":0,"touch_x":0,"touch_y":0,"touch_pressed":false})",
              report),
        "input_report: jugador fuera de rango");
}

void TestMicrophone() {
    // TEST-0285 (CR-175): `mic_request` canónico y `mic_chunk` estricto.
    Check(BuildMicRequestLine(true) == R"({"type":"mic_request","on":true})",
        "mic: request on");
    Check(BuildMicRequestLine(false) == R"({"type":"mic_request","on":false})",
        "mic: request off");

    std::vector<int16_t> pcm(32);
    pcm.front() = 1;
    pcm.back() = -1;
    std::vector<uint8_t> bytes;
    for (int16_t sample : pcm) {
        const auto raw = static_cast<uint16_t>(sample);
        bytes.push_back(static_cast<uint8_t>(raw & 0xff));
        bytes.push_back(static_cast<uint8_t>(raw >> 8));
    }
    const auto encoded = Base64UrlEncode(bytes.data(), bytes.size());
    const std::string line =
        "{\"type\":\"mic_chunk\",\"samples\":32,\"data\":\"" + encoded + "\"}";
    std::vector<int16_t> parsed;
    Check(ParseMicChunk(line, parsed) && parsed.size() == 32 && parsed.front() == 1 &&
              parsed.back() == -1,
        "mic_chunk: válido");
    Check(!ParseMicChunk(
              "{\"type\":\"mic_chunk\",\"samples\":33,\"data\":\"" + encoded + "\"}", parsed),
        "mic_chunk: samples no coincide con data");
    Check(!ParseMicChunk(
              "{\"type\":\"mic_chunk\",\"samples\":32,\"data\":\"" + encoded +
                  "\",\"extra\":1}",
              parsed),
        "mic_chunk: campo desconocido");
    Check(!ParseMicChunk("{\"type\":\"mic_chunk\",\"samples\":32}", parsed),
        "mic_chunk: falta data");

    // TEST-0285 (CR-175): cola s16 drop-old de 1 s, demanda y resampling.
    MicBuffer mic;
    int16_t out[64]{};
    Check(mic.read(out, 32, 32000) == 0, "mic: sin demanda no entrega");
    mic.setDemand(true);
    mic.push(pcm.data(), pcm.size());
    Check(mic.read(out, 32, 32000) == 32 && out[0] == 1 && out[31] == -1,
        "mic: entrega PCM a 32 kHz");
    Check(mic.read(out, 32, 32000) == 32 && out[0] == 0 && out[31] == 0,
        "mic: sin datos rellena silencio");

    std::vector<int16_t> ramp(64);
    for (size_t index = 0; index < ramp.size(); ++index)
        ramp[index] = static_cast<int16_t>(index);
    mic.push(ramp.data(), ramp.size());
    Check(mic.read(out, 32, 16000) == 32 && out[0] == 0 && out[1] == 2 && out[2] == 4,
        "mic: resamplea 32 kHz a la tasa pedida");
    mic.setDemand(false);
    Check(mic.read(out, 32, 32000) == 0, "mic: apagar descarta la cola");
}

void TestVideoConfig() {
    VideoConfig config;
    Check(ParseVideoConfig(R"({"type":"video_config","w":1280,"h":720,"bitrate_kbps":20000})", config),
        "video_config: válido");
    Check(config.width == 1280 && config.height == 720 && config.bitrateKbps == 20000,
        "video_config: campos");
    Check(ParseVideoConfig(R"({"type":"video_config","w":0,"h":0})", config) && config.width == 0,
        "video_config: nativo 0/0");
    Check(!ParseVideoConfig(R"({"type":"video_config","w":1280})", config),
        "video_config: w sin h");
}

void TestForceIdr() {
    Check(IsForceIdrLine(R"({"type":"video_force_idr"})"), "force_idr: reconocido");
    Check(!IsForceIdrLine(R"({"type":"input_report"})"), "force_idr: otra línea no");
}

void TestPadMap() {
    // RetroPad: A = este, B = sur, X = norte, Y = oeste; el teléfono manda la
    // posición física de un pad de Switch.
    InputReport report;
    report.buttons = kButtonA | kButtonB | kButtonX | kButtonY | kButtonStart | kButtonSelect |
        kButtonL1 | kButtonR1 | kButtonL3 | kButtonR3;
    report.triggerL2 = 200;
    report.triggerR2 = 255;
    report.dpad = 1;
    report.stickLx = 127;
    report.stickLy = -127;
    twinpad_state pad{};
    mapInput(report, pad);
    Check(pad.buttons & (1u << TWINPAD_BTN_A), "padmap: A");
    Check(pad.buttons & (1u << TWINPAD_BTN_B), "padmap: B");
    Check(pad.buttons & (1u << TWINPAD_BTN_X), "padmap: X");
    Check(pad.buttons & (1u << TWINPAD_BTN_Y), "padmap: Y");
    Check(pad.buttons & (1u << TWINPAD_BTN_START), "padmap: Start");
    Check(pad.buttons & (1u << TWINPAD_BTN_SELECT), "padmap: Select");
    Check(pad.buttons & (1u << TWINPAD_BTN_L) && pad.buttons & (1u << TWINPAD_BTN_R),
        "padmap: L/R");
    Check(pad.buttons & (1u << TWINPAD_BTN_L2) && pad.buttons & (1u << TWINPAD_BTN_R2),
        "padmap: gatillos");
    Check(pad.buttons & (1u << TWINPAD_BTN_L3) && pad.buttons & (1u << TWINPAD_BTN_R3),
        "padmap: clics de stick");
    Check(pad.buttons & (1u << TWINPAD_BTN_UP) && pad.buttons & (1u << TWINPAD_BTN_RIGHT),
        "padmap: d-pad NE");
    Check(pad.left_x == 127 * 258 && pad.left_y == -127 * 258, "padmap: stick izquierdo");

    twinpad_state neutral{};
    mapInput(InputReport{}, neutral);
    Check(neutral.buttons == 0 && neutral.left_x == 0 && neutral.left_y == 0,
        "padmap: neutro");
}

void TestKeyframes() {
    KeyframeScheduler scheduler;
    Check(scheduler.Due(0), "keyframes: el primer frame pide IDR");
    scheduler.NoteEncoded(true, 1'000'000);
    Check(!scheduler.Due(1'500'000), "keyframes: recién emitido no toca");
    Check(!scheduler.Due(2'999'999), "keyframes: antes del plazo no toca");
    Check(scheduler.Due(3'000'000), "keyframes: a los 2 s toca de nuevo");
    scheduler.NoteEncoded(false, 3'500'000);
    Check(scheduler.Due(3'500'000), "keyframes: el P-frame no aplaza el respaldo");
    scheduler.NoteEncoded(true, 4'000'000);
    Check(!scheduler.Due(4'000'000) && scheduler.Due(6'000'000),
        "keyframes: el IDR reinicia el plazo");
    Check(!scheduler.Due(1), "keyframes: reloj hacia atrás no fuerza");
}

void TestInputSequence() {
    InputSequenceGate gate;
    Check(gate.Accept(0) && gate.Accept(1) && gate.Accept(2), "seq: serie nueva avanza");
    Check(!gate.Accept(2), "seq: el repetido no se aplica");
    Check(!gate.Accept(1), "seq: el viejo no se aplica");
    Check(gate.Accept(3), "seq: sigue tras descartar");
    Check(gate.Accept(0), "seq: el 0 de una serie nueva se acepta");
    Check(gate.Accept(1) && gate.Accept(7), "seq: la serie nueva sigue desde 0");
    gate.Reset();
    Check(gate.Accept(5) && gate.Accept(6), "seq: tras reiniciar la conexión");
}

void TestScreenRect() {
    // Sin el layout Twinpad el teléfono duplica el cuadro completo del PC,
    // sea cual sea el layout del core.
    const auto mirror_stacked = secondScreenRect(256, 384, false);
    Check(mirror_stacked.x == 0.0f && mirror_stacked.y == 0.0f &&
          mirror_stacked.w == 1.0f && mirror_stacked.h == 1.0f,
        "screen: layout por defecto duplica el cuadro apilado");
    const auto mirror_side = secondScreenRect(512, 192, false);
    Check(mirror_side.x == 0.0f && mirror_side.y == 0.0f &&
          mirror_side.w == 1.0f && mirror_side.h == 1.0f,
        "screen: layout por defecto duplica el cuadro lado a lado");

    // Layout Twinpad: DS apilado (256x384), la táctil es la de abajo.
    const auto stacked = secondScreenRect(256, 384, true);
    Check(stacked.x == 0.0f && stacked.y == 0.5f && stacked.w == 1.0f && stacked.h == 0.5f,
        "screen: Twinpad apilado -> mitad inferior");
    // Layout Twinpad: lado a lado, la táctil es la de la derecha.
    const auto side = secondScreenRect(512, 192, true);
    Check(side.x == 0.5f && side.y == 0.0f && side.w == 0.5f && side.h == 1.0f,
        "screen: Twinpad lado a lado -> mitad derecha");
    // Una sola pantalla no se recorta ni con el layout Twinpad.
    const auto single = secondScreenRect(256, 192, true);
    Check(single.x == 0.0f && single.w == 1.0f && single.h == 1.0f,
        "screen: Twinpad pantalla única sin recorte");

    // El PC se queda la pantalla superior del mismo reparto.
    const auto top_stacked = topScreenRect(256, 384, true);
    Check(top_stacked.x == 0.0f && top_stacked.y == 0.0f &&
          top_stacked.w == 1.0f && top_stacked.h == 0.5f,
        "screen: Twinpad apilado -> mitad superior para el PC");
    const auto top_side = topScreenRect(512, 192, true);
    Check(top_side.x == 0.0f && top_side.y == 0.0f &&
          top_side.w == 0.5f && top_side.h == 1.0f,
        "screen: Twinpad lado a lado -> mitad izquierda para el PC");
    const auto top_single = topScreenRect(256, 192, true);
    Check(top_single.x == 0.0f && top_single.w == 1.0f && top_single.h == 1.0f,
        "screen: Twinpad pantalla única -> cuadro entero para el PC");
    const auto top_off = topScreenRect(256, 384, false);
    Check(top_off.x == 0.0f && top_off.w == 1.0f && top_off.h == 1.0f,
        "screen: sin layout el PC ve el cuadro entero");
}

void TestCropXrgb() {
    // 2x2 XRGB8888 (B,G,R,X en memoria). El recorte inferior derecho deja la
    // segunda fila y la segunda columna.
    const uint8_t pixels[] = {
        0, 0, 0, 0, 1, 2, 3, 0,
        4, 5, 6, 0, 7, 8, 9, 0,
    };
    std::vector<uint8_t> rgba;
    unsigned w = 0, h = 0;
    const ScreenRect rect{0.5f, 0.5f, 0.5f, 0.5f};
    Check(cropToRgba(pixels, 2, 2, 8, TWINPAD_PIXFMT_XRGB8888, rect, rgba, w, h),
        "crop: acepta XRGB8888");
    Check(w == 1 && h == 1 && rgba.size() == 4, "crop: 1x1 y RGBA");
    Check(rgba[0] == 9 && rgba[1] == 8 && rgba[2] == 7 && rgba[3] == 0xff,
        "crop: BGRX -> RGBA");

    Check(!cropToRgba(nullptr, 2, 2, 8, TWINPAD_PIXFMT_XRGB8888, rect, rgba, w, h),
        "crop: sin píxeles falla");
    Check(!cropToRgba(pixels, 2, 2, 8, 99, rect, rgba, w, h), "crop: formato desconocido falla");
}

void TestCropRgb565() {
    // 1x1 RGB565 rojo puro (0xF800) en little-endian.
    const uint8_t pixels[] = {0x00, 0xf8};
    std::vector<uint8_t> rgba;
    unsigned w = 0, h = 0;
    Check(cropToRgba(pixels, 1, 1, 2, TWINPAD_PIXFMT_RGB565, ScreenRect{}, rgba, w, h),
        "crop: acepta RGB565");
    Check(rgba.size() == 4 && rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0,
        "crop: RGB565 -> RGBA rojo");
}

// TEST-0290 (CR-179): la resolución de `video_config` es un marco de calidad;
// el contenido se encuadra con su relación de aspecto y barras negras, y el
// frame codificado mide exactamente el marco pedido.
void TestVideoFrameFit() {
    const FitRect pillar = fitPreservingAspect(256, 192, 1920, 1080);
    Check(pillar.width == 1440 && pillar.height == 1080, "encuadre: 4:3 en 16:9 ocupa 1440x1080");
    Check(pillar.x == 240 && pillar.y == 0, "encuadre: 4:3 en 16:9 queda centrado");

    const FitRect same = fitPreservingAspect(1280, 720, 1920, 1080);
    Check(same.width == 1920 && same.height == 1080 && same.x == 0 && same.y == 0,
        "encuadre: misma relación llena el marco");

    const FitRect tall = fitPreservingAspect(256, 384, 1920, 1080);
    Check(tall.width == 720 && tall.height == 1080 && tall.x == 600,
        "encuadre: 2:3 en 16:9 conserva la forma");

    const FitRect ultrawide = fitPreservingAspect(2560, 1080, 1920, 1080);
    Check(ultrawide.width == 1920 && ultrawide.height == 810 && ultrawide.y == 135,
        "encuadre: 21:9 en 16:9 deja bandas");

    // 4x2 rojo dentro de un marco 4x4: contenido de 4x2 en la fila 1 y barras
    // negras opacas arriba y abajo.
    const uint8_t red[4 * 2 * 4] = {
        255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255,
        255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255};
    std::vector<uint8_t> frame;
    letterboxRgba(red, 4, 2, 4, 4, fitPreservingAspect(4, 2, 4, 4), frame);
    Check(frame.size() == 4 * 4 * 4, "encuadre: el marco codificado es el pedido");
    Check(frame[0] == 0 && frame[3] == 255, "encuadre: la barra es negra opaca");
    Check(frame[(1 * 4 + 0) * 4] == 255 && frame[(2 * 4 + 3) * 4] == 255,
        "encuadre: el contenido se copia dentro del marco");
    Check(frame[(3 * 4 + 0) * 4] == 0, "encuadre: la barra inferior no lleva contenido");
}

}  // namespace

int main() {
    TestAnnounce();
    TestBase64Url();
    TestLineBuffer();
    TestInputReport();
    TestMicrophone();
    TestVideoConfig();
    TestForceIdr();
    TestPadMap();
    TestKeyframes();
    TestInputSequence();
    TestScreenRect();
    TestCropXrgb();
    TestCropRgb565();
    TestVideoFrameFit();
    if (sFailures != 0) {
        std::fprintf(stderr, "%d fallo(s)\n", sFailures);
        return EXIT_FAILURE;
    }
    std::puts("OK. twinpad (RetroArch) core tests");
    return EXIT_SUCCESS;
}
