#pragma once

#include <twinpad_client.h>

#include <string>

namespace twinpad {

// CR-200: puente local para el core Azahar, que no tiene interfaz libretro de
// NFC. El plugin deja el volcado NTAG215 (540 B) en un archivo y el core lo
// monta en su HLE `nfc:u`.
std::string nfcBridgePath();

// Escribe el volcado de 540 B (primeros 532 B del SDK + 8 B de contraseña a
// cero) de forma atómica. Devuelve false si no se pudo escribir.
bool writeNfcBridgeFile(const std::string& path, const twinpad_nfc_tag& tag);

// Borra el archivo puente (tag retirado, desconexión o parada).
bool removeNfcBridgeFile(const std::string& path);

}  // namespace twinpad
