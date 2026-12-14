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

#include "Channels/TwinpadPad.h"
#include "Channels/TwinpadScreen.h"

#include <cstdio>
#include <cstdlib>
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

}  // namespace

int main() {
    TestPadMap();
    TestSensor();
    TestScreenRect();
    TestCropXrgb();
    TestCropRgb565();
    if (sFailures != 0) {
        std::fprintf(stderr, "%d fallo(s)\n", sFailures);
        return EXIT_FAILURE;
    }
    std::puts("OK. twinpad (RetroArch) core tests");
    return EXIT_SUCCESS;
}
