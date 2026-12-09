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

/* Ofrece el cuadro del core; el plugin recorta la Segunda pantalla. */
void twinpad_host_frame(const void *data, unsigned width, unsigned height,
      size_t pitch, unsigned pix_fmt);

/* Mezcla el mando y el táctil del teléfono en el resultado del puerto 0. */
int16_t twinpad_host_input(unsigned device, unsigned idx, unsigned id,
      int16_t result);

RETRO_END_DECLS

#endif
