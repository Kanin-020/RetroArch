#pragma once

#include "api.h"
#include "Core/TwinpadProtocol.h"

// Traducción pura de `input_report` (SPEC-004 §4) a la convención del
// RetroPad: posiciones físicas, no etiquetas. No incluye libretro.h ni conoce
// RetroArch, así que se prueba en host.
namespace twinpad {

// `base` permite conservar la parte táctil ya calculada; el mapeo escribe
// botones y sticks. Y+ es abajo, como RETRO_DEVICE_ANALOG.
void mapInput(const InputReport& report, twinpad_state& out);

}  // namespace twinpad
