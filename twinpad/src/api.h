#pragma once

#include <stddef.h>
#include <stdint.h>

/* Stable C ABI between RetroArch's small glue and this plugin.
 * The glue never links against this library: it dlopen()s it and looks the
 * symbols below up by name, so the plugin can be built (and shipped) on its
 * own timeline. Keep this header C89-clean. */

#define TWINPAD_API_VERSION 5

/* libretro pixel formats, mirrored so the plugin does not include libretro.h. */
enum {
    TWINPAD_PIXFMT_0RGB1555 = 0,
    TWINPAD_PIXFMT_XRGB8888 = 1,
    TWINPAD_PIXFMT_RGB565 = 2
};

/* RetroPad button indices (libretro RETRO_DEVICE_ID_JOYPAD_*). */
enum {
    TWINPAD_BTN_B = 0,
    TWINPAD_BTN_Y = 1,
    TWINPAD_BTN_SELECT = 2,
    TWINPAD_BTN_START = 3,
    TWINPAD_BTN_UP = 4,
    TWINPAD_BTN_DOWN = 5,
    TWINPAD_BTN_LEFT = 6,
    TWINPAD_BTN_RIGHT = 7,
    TWINPAD_BTN_A = 8,
    TWINPAD_BTN_X = 9,
    TWINPAD_BTN_L = 10,
    TWINPAD_BTN_R = 11,
    TWINPAD_BTN_L2 = 12,
    TWINPAD_BTN_R2 = 13,
    TWINPAD_BTN_L3 = 14,
    TWINPAD_BTN_R3 = 15
};

/* What the phone sent, in RetroPad terms. */
typedef struct twinpad_state {
    /* One bit per TWINPAD_BTN_*, already remapped to the RetroPad. */
    unsigned buttons;
    /* -32768..32767, Y+ down, the convention of RETRO_DEVICE_ANALOG. */
    int left_x;
    int left_y;
    int right_x;
    int right_y;
    /* Touch over the published second screen, 0..65535 both axes. */
    int has_touch;
    int touch_x;
    int touch_y;
    int touch_pressed;
} twinpad_state;

/* La biblioteca se compila con visibilidad oculta: solo estos símbolos salen. */
#if defined(_WIN32)
#define TWINPAD_API __declspec(dllexport)
#elif defined(__GNUC__)
#define TWINPAD_API __attribute__((visibility("default")))
#else
#define TWINPAD_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

TWINPAD_API int twinpad_api_version(void);
TWINPAD_API int twinpad_available(void);
TWINPAD_API int twinpad_connected(void);
TWINPAD_API int twinpad_enabled(void);
TWINPAD_API void twinpad_set_enabled(int enabled);

/* Layout Twinpad: 1 reparte superior (PC) / inferior (teléfono), 0 duplica.
 * RetroArch lo fija desde la opción Twinpad de `Screen Layout`. */
TWINPAD_API void twinpad_set_layout(int enabled);

/* CR-218: 1 si la ventana del host está en primer plano. Solo entonces el
 * táctil del teléfono se ofrece al core y el plugin publica `input_capture`
 * `on:true`; con 0 el táctil no se consume y el Servidor lo espeja como
 * touchpad del DualSense virtual. */
TWINPAD_API void twinpad_set_capture(int capturing);

/* Start/stop the network thread. `core_name` selects the screen profile and
 * may be NULL. */
TWINPAD_API void twinpad_start(const char *core_name);
TWINPAD_API void twinpad_stop(void);

/* Offer one core frame. `pixels` is the core framebuffer, `pitch` its stride
 * in bytes and `pix_fmt` one of TWINPAD_PIXFMT_*. Crops and converts the
 * second screen and hands it to the encoder; returns 1 if the frame was
 * accepted (there is a phone and the frame is usable). */
TWINPAD_API int twinpad_frame(const void *pixels, unsigned width, unsigned height,
    size_t pitch, unsigned pix_fmt);

/* Last phone input. Returns 1 only while a phone is connected; after a
 * disconnect the caller must release what it held. */
TWINPAD_API int twinpad_snapshot(twinpad_state *out);

/* CR-174: snapshot de un Twinpad concreto (1..8). `twinpad_snapshot` sigue
 * siendo el del jugador 1. Solo el jugador 1 lleva datos táctiles. */
TWINPAD_API int twinpad_snapshot_player(unsigned player, twinpad_state *out);

/* CR-197: ids de la interfaz de sensores de libretro (RETRO_SENSOR_*),
 * espejados para no incluir libretro.h. */
enum {
    TWINPAD_SENSOR_ACCEL_X = 0,
    TWINPAD_SENSOR_ACCEL_Y = 1,
    TWINPAD_SENSOR_ACCEL_Z = 2,
    TWINPAD_SENSOR_GYRO_X = 3,
    TWINPAD_SENSOR_GYRO_Y = 4,
    TWINPAD_SENSOR_GYRO_Z = 5
};

/* CR-197: un eje del teléfono en la convención de `RETRO_SENSOR_*`
 * (acelerómetro en g, giroscopio en rad/s). Devuelve 1 y escribe `value` si el
 * jugador ya envió inercia (se conserva la última muestra cuando un reporte
 * llega sin `motion`); 0 si nunca hubo muestra o el id no es de sensor. */
TWINPAD_API int twinpad_sensor(unsigned player, unsigned id, float *value);

/* CR-175: micrófono del teléfono para cores que usan la interfaz de libretro.
 * `twinpad_mic_open` abre una sesión lógica (rate = tasa que pedirá el core; 0
 * = 32000) y `twinpad_mic_set_state` publica `mic_request` on/off en el wire.
 * `twinpad_mic_read` devuelve muestras s16 a `rate` Hz (0 = 32000) o 0 si no
 * hay demanda. La cola es drop-old de 1 s y se alimenta con `mic_chunk`. */
TWINPAD_API int twinpad_mic_open(unsigned rate);
TWINPAD_API void twinpad_mic_close(void);
TWINPAD_API void twinpad_mic_set_state(int on);
TWINPAD_API int twinpad_mic_read(int16_t *samples, unsigned count, unsigned rate);

/* Geometry of the published screen inside the core frame, 0..1. */
TWINPAD_API int twinpad_screen_rect(float *x, float *y, float *w, float *h);

/* La parte del cuadro que se queda el PC con el layout Twinpad, en píxeles.
 * Devuelve 1 si hay que recortar (x/y dan el origen del recorte, p. ej. la
 * mitad derecha en el segundo layout de DS, CR-208) y 0 si el PC muestra el
 * cuadro entero. */
TWINPAD_API int twinpad_top_rect(unsigned width, unsigned height,
    unsigned *x, unsigned *y, unsigned *w, unsigned *h);

#ifdef __cplusplus
}
#endif
