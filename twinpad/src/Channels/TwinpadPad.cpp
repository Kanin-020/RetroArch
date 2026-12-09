#include "Channels/TwinpadPad.h"

namespace twinpad {
namespace {

// int8 del wire (-127..127) al eje del RetroPad (-32768..32767).
int axis(int8_t value) {
    return static_cast<int>(value) * 258;
}

}  // namespace

void mapInput(const InputReport& report, twinpad_state& out) {
    out.buttons = 0;
    if (report.buttons & kButtonA)
        out.buttons |= 1u << TWINPAD_BTN_A;
    if (report.buttons & kButtonB)
        out.buttons |= 1u << TWINPAD_BTN_B;
    if (report.buttons & kButtonX)
        out.buttons |= 1u << TWINPAD_BTN_X;
    if (report.buttons & kButtonY)
        out.buttons |= 1u << TWINPAD_BTN_Y;

    if (report.buttons & kButtonStart)
        out.buttons |= 1u << TWINPAD_BTN_START;
    if (report.buttons & kButtonSelect)
        out.buttons |= 1u << TWINPAD_BTN_SELECT;

    if (report.buttons & kButtonL1)
        out.buttons |= 1u << TWINPAD_BTN_L;
    if (report.buttons & kButtonR1)
        out.buttons |= 1u << TWINPAD_BTN_R;
    // El RetroPad ve los gatillos analógicos como un botón digital.
    if (report.triggerL2 != 0)
        out.buttons |= 1u << TWINPAD_BTN_L2;
    if (report.triggerR2 != 0)
        out.buttons |= 1u << TWINPAD_BTN_R2;

    if (report.buttons & kButtonL3)
        out.buttons |= 1u << TWINPAD_BTN_L3;
    if (report.buttons & kButtonR3)
        out.buttons |= 1u << TWINPAD_BTN_R3;

    // d-pad 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW; 8 = neutro.
    if (report.dpad <= 7) {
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
    out.left_x = axis(report.stickLx);
    out.left_y = axis(report.stickLy);
    out.right_x = axis(report.stickRx);
    out.right_y = axis(report.stickRy);
}

}  // namespace twinpad
