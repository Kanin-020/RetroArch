#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Contrato de wire del adaptador Twinpad (SPEC-006 §4/§7, SPEC-004 §4,
// SPEC-003 §4 del repo Twinpad). Este archivo NO conoce RetroArch ni libretro:
// solo std. Es la única pieza que sabe cómo se llaman los campos, para que el
// transporte, el cliente y los tests no los repitan por su cuenta.
//
// El servidor valida con `deny_unknown_fields` y rangos estrictos: cualquier
// desviación cierra el canal, así que el parseo de aquí es igual de estricto
// (campo desconocido, tipo equivocado o valor fuera de rango = línea inválida).

namespace twinpad {

// Puerto del canal primario del Servidor Twinpad en loopback (ADR-008). Lleva
// anuncio, frames y `input_report`; no hay QR ni selección de lado del juego.
// Sobreescribible al compilar para pruebas de host que no deben chocar con un
// servidor real en la máquina (misma idea que el hook E2E de Cemu): el default
// es siempre el del protocolo.
#ifndef TWINPAD_IPC_PORT
#define TWINPAD_IPC_PORT 8421
#endif
inline constexpr uint16_t kGameIpcPort = TWINPAD_IPC_PORT;

// Identidad anunciada. `game_id` debe cumplir [a-z0-9_.-] y 1..64 chars.
inline constexpr std::string_view kGameId = "retroarch";
inline constexpr std::string_view kGameName = "RetroArch";

// D-pad neutro de SPEC-004 §4 (0..7 = dirección, 8 = neutro).
inline constexpr uint8_t kDpadNeutral = 8;

// Bits canónicos de `buttons` (SPEC-004 §2: bit 0 = button_a).
enum ButtonBit : uint16_t {
    kButtonA = 1u << 0,
    kButtonB = 1u << 1,
    kButtonX = 1u << 2,
    kButtonY = 1u << 3,
    kButtonL1 = 1u << 4,
    kButtonR1 = 1u << 5,
    kButtonL3 = 1u << 6,
    kButtonR3 = 1u << 7,
    kButtonStart = 1u << 8,
    kButtonSelect = 1u << 9,
    kButtonExtra1 = 1u << 10,
    kButtonExtra2 = 1u << 11,
};

// Último `input_report` aceptado. `motion` (SPEC-004 §4) es opcional: si
// aparece, `timestamp_us`, `accel` y `gyro` son obligatorios y se retienen ya
// en el marco AndroidDSU landscape que envía la app (m/s² y rad/s).
constexpr uint8_t kMaxTwinpadPlayers = 8;

struct InputReport {
    // CR-174: jugador 1..8; el Servidor lo omite para el jugador 1.
    uint8_t player = 1;
    uint32_t seq = 0;
    int8_t stickLx = 0;
    int8_t stickLy = 0;
    int8_t stickRx = 0;
    int8_t stickRy = 0;
    uint8_t dpad = kDpadNeutral;
    uint16_t buttons = 0;
    uint8_t triggerL2 = 0;
    uint8_t triggerR2 = 0;
    uint16_t touchX = 0;
    uint16_t touchY = 0;
    bool touchPressed = false;
    // Inercia opcional. Sin `motion` válido el pad conserva la última muestra.
    bool hasMotion = false;
    uint64_t motionTimestampUs = 0;
    float accel[3] = {};
    float gyro[3] = {};
};

// Configuración de emisión vigente de la sesión (SPEC-003 §4, CR-027/CR-030/
// CR-074). `width`/`height` en 0/0 significan «dimensión nativa del panel»; el
// encoder escala a lo pedido antes de codificar. `bitrateKbps` ya viene
// clampeado al rango del contrato (1.000–30.000).
struct VideoConfig {
    uint32_t width = 0;
    uint32_t height = 0;
    int bitrateKbps = 8000;
};

// Línea de anuncio (§7 paso 1). `second_screen` porque este adaptador publica
// el panel; `input_consumption` porque aplica el gamepad del teléfono.
std::string BuildAnnounceLine();

// Línea `mic_request` (SPEC-006 §4, CR-175): la demanda de micrófono del core
// hacia el teléfono. Forma canónica exacta, con `on` booleano.
std::string BuildMicRequestLine(bool on);

// Línea `game_frame` con una access unit H.264 Annex B completa. `annexBBase64Url`
// ya viene codificado. `ts_capture_us` es monotónico y `idr` marca las unidades
// que llevan SPS/PPS (SPEC-003 §4): el servidor solo relaya H.264.
std::string BuildFrameLine(uint64_t gfn, uint16_t width, uint16_t height,
    uint64_t timestampUs, bool idr, std::string_view annexBBase64Url);

// El servidor pide un keyframe al entrar un cliente nuevo (DES-004 §7.4). El
// adaptador solo reconoce esta línea además de `input_report`.
bool IsForceIdrLine(std::string_view line);

// base64url sin padding: el mismo alfabeto y semántica que el resto del wire
// (SPEC-006 §7), para que el servidor no distinga quién lo emite.
std::string Base64UrlEncode(const uint8_t* data, size_t size);
// Decodificación estricta: rechaza la cadena entera ante un carácter inválido
// o un tamaño 4n+1 (misma semántica que el transporte de Cemu).
bool DecodeBase64Url(std::string_view text, std::vector<uint8_t>& out);

// Acumulador NDJSON: TCP no conserva límites de mensaje. `next` entrega una
// línea por llamada, sin el `\n` (y sin el `\r` de un peer que lo añada).
class LineBuffer {
public:
    void append(const char* data, size_t size);
    bool next(std::string& line);
    void clear();

private:
    std::string m_buffer;
};

// Parseo estricto de una línea `mic_chunk` (sin `\n`, SPEC-006 §4): `samples`
// 32..32000 y `data` base64url de exactamente 2·samples bytes PCM s16le mono.
// Devuelve las muestras en orden de reproducción (s16 host).
bool ParseMicChunk(std::string_view line, std::vector<int16_t>& out);

// Parseo estricto de una línea `input_report` (sin `\n`). Devuelve false ante
// cualquier desviación: `type` distinto, campo desconocido o faltante, valor no
// entero o fuera de rango.
bool ParseInputReport(std::string_view line, InputReport& out);

// Orden de los `input_report` (SPEC-004 R2: `seq` estrictamente creciente dentro de
// una sesión). El canal primario Server↔host sobrevive a que se reabra la app, y una
// sesión nueva vuelve a empezar en 0: sin reconocer esa serie, el host descartaría
// todos los reportes del teléfono (botones, sticks, inercia y táctil) mientras el
// socket siga vivo, que es justo lo que ocurre al reconectar la app durante el juego.
class InputSequenceGate {
public:
    // ¿Se aplica este reporte? Descarta el repetido y el viejo de la serie vigente y
    // acepta el 0 que abre una serie nueva (el primer reporte de un canal de gamepad).
    bool Accept(uint32_t seq) {
        if (!mSeen) {
            mSeen = true;
            mLast = seq;
            return true;
        }
        if (seq == mLast) {
            return false;
        }
        if (seq > mLast) {
            mLast = seq;
            return true;
        }
        // Serie nueva: la app reinició su canal (SPEC-004 §6, H0→H1) y empieza en 0.
        if (seq == 0) {
            mLast = 0;
            return true;
        }
        return false;
    }

    // Sin conexión no hay serie vigente: el siguiente reporte abre una nueva.
    void Reset() {
        mSeen = false;
        mLast = 0;
    }

private:
    bool mSeen = false;
    uint32_t mLast = 0;
};

// Parseo de una línea `video_config` (sin `\n`), la que el Servidor reenvía del
// drawer de la app (SPEC-003 §4). `type` es obligatorio; `w`/`h` van juntos (o
// no van) y `0/0` es el centinela de dimensión nativa. Los campos desconocidos
// se saltan a propósito: el Servidor puede añadir metadata (`fps` de apps
// antiguas, sin efecto desde CR-029). Devuelve false si la línea no configura
// nada o si un campo conocido tiene forma inválida.
bool ParseVideoConfig(std::string_view line, VideoConfig& out);

}  // namespace twinpad
