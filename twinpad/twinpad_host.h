#ifndef RARCH_TWINPAD_HOST_H__
#define RARCH_TWINPAD_HOST_H__

#include <retro_common_api.h>
#include <libretro.h>

#include "src/api.h"

RETRO_BEGIN_DECLS

/* Carga la biblioteca del plugin (dlopen) y comprueba su ABI. Sin plugin no
 * hace nada: RetroArch funciona igual. */
void twinpad_host_init(void);
void twinpad_host_shutdown(void);

/* Arranca el cliente si hace falta y dice si hay teléfono. */
int twinpad_host_connected(void);

/* Sincroniza la opción Twinpad de `Screen Layout` con el plugin. */
void twinpad_host_layout_sync(void);

/* CR-218: informa al plugin si la ventana del host está en primer plano.
 * Solo en primer plano el táctil del teléfono se consume como táctil de la
 * integración; el resto de inputs va por el DualSense virtual. */
void twinpad_host_set_focus(int focused);

/* CR-201: con Twinpad conectado pone `Screen Layout` en Twinpad; al
 * desconectarse lo devuelve al valor por defecto (Vertical). */
void twinpad_host_auto_layout(void);

/* Recorte que ve el PC con el layout Twinpad. Devuelve 1 y escribe el origen
 * y las dimensiones visibles; 0 si el PC muestra el cuadro entero. */
int twinpad_host_top_rect(unsigned width, unsigned height,
      unsigned *out_x, unsigned *out_y,
      unsigned *out_width, unsigned *out_height);

/* Ofrece el cuadro del core; el plugin recorta la Segunda pantalla. */
void twinpad_host_frame(const void *data, unsigned width, unsigned height,
      size_t pitch, unsigned pix_fmt);

/* CR-175: rellena la interfaz de micrófono de libretro con el micrófono del
 * teléfono. Devuelve 1 si el plugin está cargado y expone el wire de
 * `mic_request`/`mic_chunk`; 0 si no. */
int twinpad_host_microphone_interface(struct retro_microphone_interface *interface);

/* CR-197/CR-200: 1 si el plugin puede habilitar los sensores del core aunque
 * el driver nativo de RetroArch no los soporte. */
int twinpad_host_sensor_available(void);

/* CR-197: un eje de sensor de libretro (RETRO_SENSOR_*) del teléfono del
 * puerto. Devuelve 1 y escribe `value` si el jugador ya envió inercia; 0 si el
 * plugin no está cargado o no hay muestra. */
int twinpad_host_sensor(unsigned port, unsigned id, float *value);

/* CR-218: solo superpone el puntero táctil cuando hay contacto capturado;
 * el resto de inputs (botones, sticks, gatillos) no se toca. */
int16_t twinpad_host_input(unsigned port, unsigned device, unsigned idx,
      unsigned id, int16_t result);

RETRO_END_DECLS

#endif
