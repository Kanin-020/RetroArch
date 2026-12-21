// Test de host del plugin Twinpad de RetroArch: mapeo al RetroPad y recorte de
// la Segunda pantalla. No necesita RetroArch, ni libretro, ni un core.
//
// El wire, el micrófono y el encuadre los prueba el SDK de integración
// (`client-sdk/test/client_sdk_test.cpp`, TEST-0291): este plugin ya no
// mantiene copia propia del protocolo (CR-180, ADR-012).
//
// Contrato de referencia (repo Twinpad): SPEC-006 §7 R17, SPEC-004 §4,
// SPEC-003 §4.
//
// Se compila y ejecuta suelto (sin gtest): ver README §Verificar.

#include "Channels/TwinpadMetrics.h"
#include "Channels/TwinpadNfc.h"
#include "Channels/TwinpadPad.h"
#include "Channels/TwinpadScreen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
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

void TestPadMap() {
    // RetroPad: A = este, B = sur, X = norte, Y = oeste; el teléfono manda la
    // posición física de un pad de Switch.
    twinpad_input report{};
    report.player = 1;
    report.buttons = TWINPAD_BUTTON_A | TWINPAD_BUTTON_B | TWINPAD_BUTTON_X | TWINPAD_BUTTON_Y |
        TWINPAD_BUTTON_START | TWINPAD_BUTTON_SELECT | TWINPAD_BUTTON_L1 | TWINPAD_BUTTON_R1 |
        TWINPAD_BUTTON_L3 | TWINPAD_BUTTON_R3;
    report.trigger_l2 = 200;
    report.trigger_r2 = 255;
    report.dpad = 1;
    report.stick_lx = 127;
    report.stick_ly = -127;
    report.touch_x = 10;
    report.touch_y = 20;
    report.touch_pressed = 1;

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

    // Un `twinpad_input` a cero tiene dpad 0, que es «norte»: el neutro es 8.
    twinpad_input idle{};
    idle.dpad = TWINPAD_DPAD_NEUTRAL;
    twinpad_state neutral{};
    mapInput(idle, neutral);
    Check(neutral.buttons == 0 && neutral.left_x == 0 && neutral.left_y == 0,
        "padmap: neutro");
    // El mapeo no toca la parte táctil: la calcula el módulo (solo jugador 1).
    Check(neutral.has_touch == 0 && neutral.touch_x == 0 && neutral.touch_y == 0,
        "padmap: no escribe el táctil");
}

void TestSensor() {
    // CR-197: el wire da m/s² y rad/s en el marco landscape de AndroidDSU
    // (SPEC-004 §4); la interfaz de sensores de libretro pide g y rad/s, sin
    // cambiar ejes.
    twinpad_input report{};
    report.has_motion = 1;
    report.accel[0] = 0.0f;
    report.accel[1] = 9.80665f;
    report.accel[2] = -4.903325f;
    report.gyro[0] = 1.0f;
    report.gyro[1] = -2.0f;
    report.gyro[2] = 3.0f;

    float value = 0.0f;
    Check(sensorValue(report, TWINPAD_SENSOR_ACCEL_Y, &value) && value > 0.999f &&
            value < 1.001f,
        "sensor: acelerómetro Y en g");
    Check(sensorValue(report, TWINPAD_SENSOR_ACCEL_X, &value) && value == 0.0f,
        "sensor: acelerómetro X en reposo");
    Check(sensorValue(report, TWINPAD_SENSOR_ACCEL_Z, &value) && value < -0.499f &&
            value > -0.501f,
        "sensor: acelerómetro Z con signo");
    Check(sensorValue(report, TWINPAD_SENSOR_GYRO_Y, &value) && value == -2.0f,
        "sensor: giroscopio Y en rad/s");
    Check(sensorValue(report, TWINPAD_SENSOR_GYRO_Z, &value) && value == 3.0f,
        "sensor: giroscopio Z en rad/s");

    // Un id que no es de sensor no toca el destino.
    float untouched = 7.0f;
    Check(!sensorValue(report, 6u, &untouched) && untouched == 7.0f,
        "sensor: id fuera de rango");
    // El wire omite `motion` en los reportes de botones: el host conserva la
    // última muestra, no inventa una nueva.
    twinpad_input idle{};
    Check(!sensorValue(idle, TWINPAD_SENSOR_ACCEL_X, &value), "sensor: sin muestra");
    Check(!sensorValue(report, TWINPAD_SENSOR_ACCEL_X, nullptr), "sensor: sin destino");
}

void TestCapture() {
    // TEST-0322 / CR-218: el táctil solo se expone al core con captura activa y
    // jugador 1; los botones siguen mapeados para el resto de la ruta.
    twinpad_input report{};
    report.player = 1;
    report.buttons = TWINPAD_BUTTON_A;
    report.touch_x = 1234;
    report.touch_y = 5678;
    report.touch_pressed = 1;

    twinpad_state out{};
    mapInput(report, out);
    applyTouch(report, false, 1, out);
    Check(out.has_touch == 0 && out.touch_pressed == 0 && out.touch_x == 0 && out.touch_y == 0,
        "captura: sin primer plano el táctil no se expone");
    Check((out.buttons & (1u << TWINPAD_BTN_A)) != 0, "captura: los botones siguen mapeados");

    applyTouch(report, true, 1, out);
    Check(out.has_touch == 1 && out.touch_pressed == 1 && out.touch_x == 1234 &&
            out.touch_y == 5678,
        "captura: en primer plano el táctil del jugador 1 se expone");

    applyTouch(report, true, 2, out);
    Check(out.has_touch == 0 && out.touch_pressed == 0 && out.touch_x == 0 && out.touch_y == 0,
        "captura: el táctil compartido no se expone a otros jugadores");

    report.touch_pressed = 0;
    applyTouch(report, true, 1, out);
    Check(out.has_touch == 0 && out.touch_pressed == 0, "captura: sin contacto no inventa toque");

    Check(std::string(captureLine(true)) == "{\"type\":\"input_capture\",\"on\":true}",
        "captura: línea on=true");
    Check(std::string(captureLine(false)) == "{\"type\":\"input_capture\",\"on\":false}",
        "captura: línea on=false");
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
    // Layout Twinpad: DS lado a lado (segundo layout del core, CR-208) el
    // teléfono recibe la pantalla superior, la mitad izquierda.
    const auto side = secondScreenRect(512, 192, true);
    Check(side.x == 0.0f && side.y == 0.0f && side.w == 0.5f && side.h == 1.0f,
        "screen: Twinpad lado a lado -> mitad izquierda para el teléfono");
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
    Check(top_side.x == 0.5f && top_side.y == 0.0f &&
          top_side.w == 0.5f && top_side.h == 1.0f,
        "screen: Twinpad lado a lado -> mitad derecha para el PC");
    const auto top_single = topScreenRect(256, 192, true);
    Check(top_single.x == 0.0f && top_single.w == 1.0f && top_single.h == 1.0f,
        "screen: Twinpad pantalla única -> cuadro entero para el PC");
    const auto top_off = topScreenRect(256, 384, false);
    Check(top_off.x == 0.0f && top_off.w == 1.0f && top_off.h == 1.0f,
        "screen: sin layout el PC ve el cuadro entero");
}

void TestScreenRectDsSwap() {
    // TEST-0311 / CR-208: segundo layout de DS (lado a lado, p. ej. melonDS
    // 512x192). El PC recibe la inferior (derecha) y el teléfono la superior
    // (izquierda); el toque sigue apuntando a la pantalla táctil.
    const auto pc = topScreenRect(512, 192, true);
    Check(pc.x == 0.5f && pc.y == 0.0f && pc.w == 0.5f && pc.h == 1.0f,
        "ds swap: PC recibe la mitad derecha (inferior)");
    const auto phone = secondScreenRect(512, 192, true);
    Check(phone.x == 0.0f && phone.y == 0.0f && phone.w == 0.5f && phone.h == 1.0f,
        "ds swap: teléfono recibe la mitad izquierda (superior)");
    const auto touch = touchScreenRect(512, 192, true);
    Check(touch.x == 0.5f && touch.y == 0.0f && touch.w == 0.5f && touch.h == 1.0f,
        "ds swap: el táctil apunta a la pantalla inferior");
    const auto touch_stacked = touchScreenRect(256, 384, true);
    Check(touch_stacked.x == 0.0f && touch_stacked.y == 0.5f &&
          touch_stacked.w == 1.0f && touch_stacked.h == 0.5f,
        "ds swap: apilado mantiene el táctil abajo");
    // 3DS lado a lado no se invierte: sigue igual que antes (CR-200).
    const auto pc3ds = topScreenRect(720, 240, true);
    Check(pc3ds.x == 0.0f && pc3ds.y == 0.0f &&
          pc3ds.w > 0.555f && pc3ds.w < 0.557f && pc3ds.h == 1.0f,
        "ds swap: 3DS lado a lado no se invierte");
    // Sin layout Twinpad no hay reparto.
    const auto mirror = secondScreenRect(512, 192, false);
    Check(mirror.x == 0.0f && mirror.y == 0.0f &&
          mirror.w == 1.0f && mirror.h == 1.0f,
        "ds swap: sin layout se duplica el cuadro entero");
}

void TestScreenRect3ds() {
    // CR-200: 3DS apilado (400x480). La táctil mide 320 de 400 y va centrada.
    const auto stacked = secondScreenRect(400, 480, true);
    Check(stacked.x == 0.1f && stacked.y == 0.5f && stacked.w == 0.8f && stacked.h == 0.5f,
        "3ds: apilado -> táctil centrada 80% del ancho");
    // El viewport escalado que entrega Azahar (900x1080) da el mismo recorte.
    const auto scaled = secondScreenRect(900, 1080, true);
    Check(scaled.x == 0.1f && scaled.y == 0.5f && scaled.w == 0.8f && scaled.h == 0.5f,
        "3ds: viewport escalado 900x1080 -> mismo recorte táctil");
    const auto top_stacked = topScreenRect(400, 480, true);
    Check(top_stacked.x == 0.0f && top_stacked.y == 0.0f &&
          top_stacked.w == 1.0f && top_stacked.h == 0.5f,
        "3ds: apilado -> superior ocupa todo el ancho y media altura");
    // 3DS lado a lado (720x240): superior 400/720 y táctil 320/720.
    const auto side = secondScreenRect(720, 240, true);
    Check(side.x > 0.555f && side.x < 0.557f && side.y == 0.0f &&
          side.w > 0.444f && side.w < 0.446f && side.h == 1.0f,
        "3ds: lado a lado -> táctil 320/720 a la derecha");
    const auto top_side = topScreenRect(720, 240, true);
    Check(top_side.x == 0.0f && top_side.y == 0.0f &&
          top_side.w > 0.555f && top_side.w < 0.557f && top_side.h == 1.0f,
        "3ds: lado a lado -> superior 400/720 a la izquierda");
}

void TestVideoMetrics() {
    // TEST-0318 / CR-217: ventana de 5 s con `pixel_convert` de la conversión
    // del plugin y línea `video_stage_stats` serializada por el SDK.
    twinpad::VideoMetrics metrics;
    std::string stages;
    Check(!metrics.closeWindowIfDue(1000, stages),
        "metrics: la primera llamada abre la ventana");
    metrics.recordPixelConvert(1000);
    metrics.recordPixelConvert(3000);
    Check(!metrics.closeWindowIfDue(5999, stages), "metrics: antes de 5 s no cierra");
    Check(metrics.closeWindowIfDue(6000, stages), "metrics: cierra a los 5 s");
    Check(stages == "{\"stage\":\"pixel_convert\",\"count\":2,\"avg_us\":2,\"max_us\":3}",
        "metrics: pixel_convert agrega contador, promedio y máximo");
    const std::string line = twinpad::buildVideoStatsLine(true, 320, 240, 320, 240, stages);
    Check(line == "{\"type\":\"video_stage_stats\",\"window_ms\":5000,\"hw\":true,"
                   "\"in_w\":320,\"in_h\":240,\"out_w\":320,\"out_h\":240,"
                   "\"stages\":[{\"stage\":\"pixel_convert\",\"count\":2,\"avg_us\":2,"
                   "\"max_us\":3}],\"events\":[]}",
        "metrics: línea video_stage_stats con geometría y etapas");

    Check(metrics.closeWindowIfDue(11000, stages), "metrics: la siguiente ventana vence");
    Check(stages.empty(), "metrics: ventana sin frames queda vacía");
    metrics.recordPixelConvert(7000);
    Check(!metrics.closeWindowIfDue(11499, stages), "metrics: nueva ventana abierta");
    Check(metrics.closeWindowIfDue(16000, stages) && stages.find("pixel_convert") != std::string::npos,
        "metrics: vuelve a agregar tras reiniciar contadores");

    Check(twinpad::hudDetailsDue(1000, 0), "metrics: primer refresco inmediato");
    Check(!twinpad::hudDetailsDue(1999, 1000), "metrics: no repite antes de 1 s");
    Check(twinpad::hudDetailsDue(2000, 1000), "metrics: refresco de detalles a 1 s");
    Check(!twinpad::hudDetailsDue(500, 1000), "metrics: reloj hacia atrás no fuerza envío");
}

void TestNfcBridge() {
#ifdef _WIN32
    const char* tmp = std::getenv("TEMP");
    if (tmp == nullptr || tmp[0] == 0)
        tmp = std::getenv("TMP");
    const std::string base = (tmp != nullptr && tmp[0] != 0) ? tmp : ".";
    const std::string path = base + "/twinpad-nfc-test.bin";
#else
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    const std::string base = (xdg != nullptr && xdg[0] != 0) ? xdg : "/tmp";
    const std::string path = base + "/twinpad-nfc-test.bin";
#endif
    removeNfcBridgeFile(path);

    twinpad_nfc_tag tag{};
    tag.present = 1;
    for (unsigned i = 0; i < sizeof(tag.data); ++i)
        tag.data[i] = static_cast<unsigned char>(i * 7u + 3u);
    Check(writeNfcBridgeFile(path, tag), "nfc: escribe el volcado");
    std::FILE* file = std::fopen(path.c_str(), "rb");
    unsigned char dump[540] = {};
    const bool read = file != nullptr && std::fread(dump, 1, sizeof(dump), file) == sizeof(dump);
    if (file != nullptr)
        std::fclose(file);
    Check(read, "nfc: el puente tiene 540 bytes");
    Check(std::memcmp(dump, tag.data, sizeof(tag.data)) == 0,
        "nfc: primeros 532 bytes intactos");
    bool tail_zero = true;
    for (unsigned i = sizeof(tag.data); i < sizeof(dump); ++i)
        tail_zero = tail_zero && dump[i] == 0;
    Check(tail_zero, "nfc: contraseña de 8 bytes a cero");

    tag.present = 0;
    Check(writeNfcBridgeFile(path, tag), "nfc: present=false borra el puente");
    file = std::fopen(path.c_str(), "rb");
    Check(file == nullptr, "nfc: el archivo ya no existe tras retirar");
    if (file != nullptr)
        std::fclose(file);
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

}  // namespace

int main() {
    TestPadMap();
    TestSensor();
    TestCapture();
    TestScreenRect();
    TestScreenRectDsSwap();
    TestScreenRect3ds();
    TestVideoMetrics();
    TestNfcBridge();
    TestCropXrgb();
    TestCropRgb565();
    if (sFailures != 0) {
        std::fprintf(stderr, "%d fallo(s)\n", sFailures);
        return EXIT_FAILURE;
    }
    std::puts("OK. twinpad (RetroArch) core tests");
    return EXIT_SUCCESS;
}
