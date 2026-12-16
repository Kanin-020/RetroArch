#pragma once

#include "api.h"
#include <twinpad_client.h>

// Traducción pura del `twinpad_input` que entrega el SDK (SPEC-004 §4) a la
// convención del RetroPad: posiciones físicas, no etiquetas. No incluye
// libretro.h ni conoce RetroArch, así que se prueba en host.
namespace twinpad {

// `base` permite conservar la parte táctil ya calculada; el mapeo escribe
// botones y sticks. Y+ es abajo, como RETRO_DEVICE_ANALOG.
void mapInput(const twinpad_input& report, twinpad_state& out);

// CR-218: el táctil solo se expone al core si el host está en primer plano
// (`capture`) y el reporte es del jugador 1 (el táctil es compartido).
void applyTouch(const twinpad_input& report, bool capture, unsigned player, twinpad_state& out);

// CR-218: línea NDJSON que informa al Servidor si se captura el táctil.
const char* captureLine(bool capture);

// CR-197: un eje de la interfaz de sensores de libretro (TWINPAD_SENSOR_*). El
// wire ya viene en el marco landscape de AndroidDSU (X derecha, Y arriba, Z
// hacia el usuario; SPEC-004 §4), el mismo de `RETRO_SENSOR_*`, así que solo
// cambia la unidad del acelerómetro (m/s² → g). Devuelve false sin muestra o
// con un id que no es de sensor.
bool sensorValue(const twinpad_input& report, unsigned id, float* out);

}  // namespace twinpad
