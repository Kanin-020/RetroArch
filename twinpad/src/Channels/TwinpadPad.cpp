#include "Channels/TwinpadPad.h"

namespace twinpad {
namespace {

// int8 del wire (-127..127) al eje del RetroPad (-32768..32767).
int axis(int value) {
    return static_cast<int>(value) * 258;
}

// Gravedad estándar: el wire da m/s² y `RETRO_SENSOR_ACCELEROMETER_*` pide g.
constexpr float kStandardGravity = 9.80665f;

}  // namespace

bool sensorValue(const twinpad_input& report, unsigned id, float* out) {
    if (out == nullptr || !report.has_motion)
        return false;
    if (id <= TWINPAD_SENSOR_ACCEL_Z)
        *out = report.accel[id] / kStandardGravity;
    else if (id <= TWINPAD_SENSOR_GYRO_Z)
        *out = report.gyro[id - TWINPAD_SENSOR_GYRO_X];
    else
        return false;
    return true;
}

void mapInput(const twinpad_input& report, twinpad_state& out) {
    out.buttons = 0;
    if (report.buttons & TWINPAD_BUTTON_A)
        out.buttons |= 1u << TWINPAD_BTN_A;
    if (report.buttons & TWINPAD_BUTTON_B)
        out.buttons |= 1u << TWINPAD_BTN_B;
    if (report.buttons & TWINPAD_BUTTON_X)
        out.buttons |= 1u << TWINPAD_BTN_X;
    if (report.buttons & TWINPAD_BUTTON_Y)
        out.buttons |= 1u << TWINPAD_BTN_Y;

    if (report.buttons & TWINPAD_BUTTON_START)
        out.buttons |= 1u << TWINPAD_BTN_START;
    if (report.buttons & TWINPAD_BUTTON_SELECT)
        out.buttons |= 1u << TWINPAD_BTN_SELECT;

    if (report.buttons & TWINPAD_BUTTON_L1)
        out.buttons |= 1u << TWINPAD_BTN_L;
    if (report.buttons & TWINPAD_BUTTON_R1)
        out.buttons |= 1u << TWINPAD_BTN_R;
    // El RetroPad ve los gatillos analógicos como un botón digital.
    if (report.trigger_l2 != 0)
        out.buttons |= 1u << TWINPAD_BTN_L2;
    if (report.trigger_r2 != 0)
        out.buttons |= 1u << TWINPAD_BTN_R2;

    if (report.buttons & TWINPAD_BUTTON_L3)
        out.buttons |= 1u << TWINPAD_BTN_L3;
    if (report.buttons & TWINPAD_BUTTON_R3)
        out.buttons |= 1u << TWINPAD_BTN_R3;

    // d-pad 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW; 8 = neutro.
    if (report.dpad <= 7u) {
        if (report.dpad == 0 || report.dpad == 1 || report.dpad == 7)
            out.buttons |= 1u << TWINPAD_BTN_UP;
        if (report.dpad == 1 || report.dpad == 2 || report.dpad == 3)
            out.buttons |= 1u << TWINPAD_BTN_RIGHT;
        if (report.dpad == 3 || report.dpad == 4 || report.dpad == 5)
            out.buttons |= 1u << TWINPAD_BTN_DOWN;
        if (report.dpad == 5 || report.dpad == 6 || report.dpad == 7)
            out.buttons |= 1u << TWINPAD_BTN_LEFT;
    }

    // El wire trae Y+ = abajo y el RetroPad también, así que no se invierte.
    out.left_x = axis(report.stick_lx);
    out.left_y = axis(report.stick_ly);
    out.right_x = axis(report.stick_rx);
    out.right_y = axis(report.stick_ry);
}

void applyTouch(const twinpad_input& report, bool capture, unsigned player, twinpad_state& out) {
    const bool touch = capture && player == 1 && report.touch_pressed != 0;
    out.has_touch = touch ? 1 : 0;
    out.touch_x = touch ? static_cast<int>(report.touch_x) : 0;
    out.touch_y = touch ? static_cast<int>(report.touch_y) : 0;
    out.touch_pressed = touch ? 1 : 0;
}

const char* captureLine(bool capture) {
    return capture ? "{\"type\":\"input_capture\",\"on\":true}"
                   : "{\"type\":\"input_capture\",\"on\":false}";
}

}  // namespace twinpad
