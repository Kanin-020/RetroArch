#include "twinpad_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "configuration.h"

#include <file/file_path.h>

#include "../gfx/video_views.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include <verbosity.h>

typedef int (*twinpad_api_version_t)(void);
typedef int (*twinpad_available_t)(void);
typedef int (*twinpad_connected_t)(void);
typedef int (*twinpad_enabled_t)(void);
typedef void (*twinpad_set_enabled_t)(int);
typedef void (*twinpad_set_layout_t)(int);
typedef void (*twinpad_set_capture_t)(int);
typedef int (*twinpad_top_rect_t)(unsigned, unsigned, unsigned *, unsigned *,
      unsigned *, unsigned *);
typedef void (*twinpad_start_t)(const char *);
typedef void (*twinpad_stop_t)(void);
typedef int (*twinpad_frame_t)(const void *, unsigned, unsigned, size_t,
      unsigned);
typedef int (*twinpad_snapshot_t)(twinpad_state *);
typedef int (*twinpad_snapshot_player_t)(unsigned, twinpad_state *);
typedef int (*twinpad_screen_rect_t)(float *, float *, float *, float *);
typedef int (*twinpad_mic_open_t)(unsigned);
typedef void (*twinpad_mic_close_t)(void);
typedef void (*twinpad_mic_set_state_t)(int);
typedef int (*twinpad_mic_read_t)(int16_t *, unsigned, unsigned);
typedef int (*twinpad_sensor_t)(unsigned, unsigned, float *);

static int s_loaded;
static int s_disabled;
static int s_forced_off;
static int s_started;
static int s_layout = -1;
/* CR-218: último foco de ventana notificado (1 primer plano, 0 fuera). */
static int s_focus = -1;
static int s_frame_ok = -1;
/* CR-201: último estado de conexión visto por el cambio automático de
 * `Screen Layout` (-1 = todavía sin evaluar). */
static int s_auto_connected = -1;
#ifdef _WIN32
static HMODULE s_handle;
#else
static void *s_handle;
#endif

static twinpad_api_version_t s_api_version;
static twinpad_available_t s_available;
static twinpad_connected_t s_connected;
static twinpad_enabled_t s_enabled;
static twinpad_set_enabled_t s_set_enabled;
static twinpad_set_layout_t s_set_layout;
static twinpad_set_capture_t s_set_capture;
static twinpad_top_rect_t s_top_rect;
static twinpad_start_t s_start;
static twinpad_stop_t s_stop;
static twinpad_frame_t s_frame;
static twinpad_snapshot_t s_snapshot;
static twinpad_snapshot_player_t s_snapshot_player;
static twinpad_screen_rect_t s_screen_rect;
static twinpad_mic_open_t s_mic_open;
static twinpad_mic_close_t s_mic_close;
static twinpad_mic_set_state_t s_mic_set_state;
static twinpad_mic_read_t s_mic_read;
static twinpad_sensor_t s_sensor;

/* El puntero de `retro_microphone_t` es opaco para RetroArch. Mientras el
 * plugin tenga abierta una sesión lógica, este dummy identifica el handle. */
static int s_mic_handle;
static int s_mic_open_flag;
static int s_mic_active;
static unsigned s_mic_rate = 32000;

static int twinpad_host_layout_enabled(void);

/* El mismo reparto que Channels/TwinpadScreen.*: el PC se queda con la
 * pantalla superior (apilada) o izquierda (lado a lado). Sirve cuando el
 * plugin no está cargado, para que el ajuste recorte el PC igualmente. */
static int twinpad_layout_top_rect(unsigned width, unsigned height,
      unsigned *x, unsigned *y, unsigned *w, unsigned *h)
{
   if (!width || !height)
      return 0;
   if (     (unsigned long long)height * 100ull
         >= (unsigned long long)width * 115ull)
   {
      *x = 0;
      *y = 0;
      *w = width;
      *h = (height + 1) / 2;
      return *h ? 1 : 0;
   }
   if (     (unsigned long long)width * 100ull
         >= (unsigned long long)height * 200ull)
   {
      /* 3DS lado a lado (720x240): la superior ocupa 400/720 del ancho a la
       * izquierda. DS (512x192) es el segundo layout (CR-208): el PC recibe
       * la mitad derecha (la inferior) y el teléfono la izquierda. */
      if ((unsigned long long)width * 100ull
            >= (unsigned long long)height * 283ull)
      {
         *x = 0;
         *w = (unsigned)(((unsigned long long)width * 5ull + 4ull) / 9ull);
      }
      else
      {
         *x = (width + 1) / 2;
         *w = width - *x;
      }
      *y = 0;
      *h = height;
      return *w ? 1 : 0;
   }
   return 0;
}

static void twinpad_host_clear_symbols(void)
{
   s_api_version  = NULL;
   s_available    = NULL;
   s_connected    = NULL;
   s_enabled      = NULL;
   s_set_enabled  = NULL;
   s_set_layout   = NULL;
   s_set_capture  = NULL;
   s_top_rect     = NULL;
   s_start        = NULL;
   s_stop         = NULL;
   s_frame        = NULL;
   s_snapshot     = NULL;
   s_snapshot_player = NULL;
   s_screen_rect  = NULL;
   s_mic_open     = NULL;
   s_mic_close    = NULL;
   s_mic_set_state = NULL;
   s_mic_read     = NULL;
   s_sensor       = NULL;
   s_mic_open_flag = 0;
   s_mic_active   = 0;
}

static void twinpad_host_unload(void)
{
   twinpad_host_clear_symbols();
   if (s_handle)
   {
#ifdef _WIN32
      FreeLibrary(s_handle);
#else
      dlclose(s_handle);
#endif
      s_handle = NULL;
   }
   s_loaded   = 0;
   s_frame_ok = -1;
   s_auto_connected = -1;
}

void twinpad_host_init(void)
{
   const char *path = getenv("TWINPAD_PLUGIN");
   const char *off  = getenv("TWINPAD");

   if (s_loaded || s_disabled)
      return;
   if (off && off[0] == '0' && off[1] == '\0')
   {
      s_forced_off = 1;
      s_disabled   = 1;
      return;
   }

#ifdef _WIN32
   if (path)
      s_handle = LoadLibraryA(path);
   else
   {
      char app[PATH_MAX_LENGTH];
      char dir[PATH_MAX_LENGTH];
      char local[PATH_MAX_LENGTH];
      app[0] = dir[0] = local[0] = '\0';
      fill_pathname_application_path(app, sizeof(app));
      if (app[0])
      {
         fill_pathname_basedir(dir, app, sizeof(dir));
         snprintf(local, sizeof(local), "%stwinpad\\build\\twinpad.dll", dir);
         s_handle = LoadLibraryA(local);
      }
      if (!s_handle)
         s_handle = LoadLibraryA("twinpad.dll");
   }
#else
   if (path)
      s_handle = dlopen(path, RTLD_NOW);
   else
   {
      char app[PATH_MAX_LENGTH];
      char dir[PATH_MAX_LENGTH];
      char local[PATH_MAX_LENGTH];
      /* Junto al ejecutable (el layout del repo), luego el directorio de
       * trabajo y por último la búsqueda del cargador. */
      app[0] = dir[0] = local[0] = '\0';
      fill_pathname_application_path(app, sizeof(app));
      if (app[0])
      {
         fill_pathname_basedir(dir, app, sizeof(dir));
#ifdef __APPLE__
         snprintf(local, sizeof(local), "%stwinpad/build/libtwinpad.dylib", dir);
#else
         snprintf(local, sizeof(local), "%stwinpad/build/libtwinpad.so", dir);
#endif
         s_handle = dlopen(local, RTLD_NOW);
      }
      if (!s_handle)
         s_handle = dlopen("./libtwinpad.so", RTLD_NOW);
      if (!s_handle)
         s_handle = dlopen("libtwinpad.so", RTLD_NOW);
   }
#endif
   if (!s_handle)
   {
      RARCH_LOG("[Twinpad] plugin not found; second screen and phone input disabled.\n");
      s_disabled = 1;
      return;
   }

#ifdef _WIN32
   s_api_version = (twinpad_api_version_t)GetProcAddress(s_handle, "twinpad_api_version");
   s_available   = (twinpad_available_t)GetProcAddress(s_handle, "twinpad_available");
   s_connected   = (twinpad_connected_t)GetProcAddress(s_handle, "twinpad_connected");
   s_enabled     = (twinpad_enabled_t)GetProcAddress(s_handle, "twinpad_enabled");
   s_set_enabled = (twinpad_set_enabled_t)GetProcAddress(s_handle, "twinpad_set_enabled");
   s_set_layout  = (twinpad_set_layout_t)GetProcAddress(s_handle, "twinpad_set_layout");
   s_set_capture = (twinpad_set_capture_t)GetProcAddress(s_handle, "twinpad_set_capture");
   s_top_rect    = (twinpad_top_rect_t)GetProcAddress(s_handle, "twinpad_top_rect");
   s_start       = (twinpad_start_t)GetProcAddress(s_handle, "twinpad_start");
   s_stop        = (twinpad_stop_t)GetProcAddress(s_handle, "twinpad_stop");
   s_frame       = (twinpad_frame_t)GetProcAddress(s_handle, "twinpad_frame");
   s_snapshot    = (twinpad_snapshot_t)GetProcAddress(s_handle, "twinpad_snapshot");
   s_snapshot_player = (twinpad_snapshot_player_t)GetProcAddress(s_handle, "twinpad_snapshot_player");
   s_screen_rect = (twinpad_screen_rect_t)GetProcAddress(s_handle, "twinpad_screen_rect");
   s_mic_open    = (twinpad_mic_open_t)GetProcAddress(s_handle, "twinpad_mic_open");
   s_mic_close   = (twinpad_mic_close_t)GetProcAddress(s_handle, "twinpad_mic_close");
   s_mic_set_state = (twinpad_mic_set_state_t)GetProcAddress(s_handle, "twinpad_mic_set_state");
   s_mic_read    = (twinpad_mic_read_t)GetProcAddress(s_handle, "twinpad_mic_read");
   s_sensor      = (twinpad_sensor_t)GetProcAddress(s_handle, "twinpad_sensor");
#else
   s_api_version = (twinpad_api_version_t)dlsym(s_handle, "twinpad_api_version");
   s_available   = (twinpad_available_t)dlsym(s_handle, "twinpad_available");
   s_connected   = (twinpad_connected_t)dlsym(s_handle, "twinpad_connected");
   s_enabled     = (twinpad_enabled_t)dlsym(s_handle, "twinpad_enabled");
   s_set_enabled = (twinpad_set_enabled_t)dlsym(s_handle, "twinpad_set_enabled");
   s_set_layout  = (twinpad_set_layout_t)dlsym(s_handle, "twinpad_set_layout");
   s_set_capture = (twinpad_set_capture_t)dlsym(s_handle, "twinpad_set_capture");
   s_top_rect    = (twinpad_top_rect_t)dlsym(s_handle, "twinpad_top_rect");
   s_start       = (twinpad_start_t)dlsym(s_handle, "twinpad_start");
   s_stop        = (twinpad_stop_t)dlsym(s_handle, "twinpad_stop");
   s_frame       = (twinpad_frame_t)dlsym(s_handle, "twinpad_frame");
   s_snapshot    = (twinpad_snapshot_t)dlsym(s_handle, "twinpad_snapshot");
   s_snapshot_player = (twinpad_snapshot_player_t)dlsym(s_handle, "twinpad_snapshot_player");
   s_screen_rect = (twinpad_screen_rect_t)dlsym(s_handle, "twinpad_screen_rect");
   s_mic_open    = (twinpad_mic_open_t)dlsym(s_handle, "twinpad_mic_open");
   s_mic_close   = (twinpad_mic_close_t)dlsym(s_handle, "twinpad_mic_close");
   s_mic_set_state = (twinpad_mic_set_state_t)dlsym(s_handle, "twinpad_mic_set_state");
   s_mic_read    = (twinpad_mic_read_t)dlsym(s_handle, "twinpad_mic_read");
   s_sensor      = (twinpad_sensor_t)dlsym(s_handle, "twinpad_sensor");
#endif

   if (   !s_api_version || !s_available || !s_connected || !s_enabled
       || !s_set_enabled || !s_set_layout || !s_set_capture || !s_start || !s_stop
       || !s_frame || !s_snapshot || !s_screen_rect || !s_top_rect
       || !s_mic_open || !s_mic_close || !s_mic_set_state || !s_mic_read
       || !s_sensor
       || s_api_version() != TWINPAD_API_VERSION || !s_available())
   {
      RARCH_WARN("[Twinpad] plugin ABI mismatch; second screen and phone input disabled.\n");
      twinpad_host_unload();
      s_disabled = 1;
      return;
   }

   s_loaded = 1;
   s_layout = -1;
   if (s_focus >= 0)
      s_set_capture(s_focus);
   twinpad_host_layout_sync();
   RARCH_LOG("[Twinpad] plugin loaded; Screen Layout=%u; Twinpad=%d; second screen and phone input enabled.\n",
         config_get_ptr() ? config_get_ptr()->uints.video_screen_layout : 0,
         twinpad_host_layout_enabled());
}

void twinpad_host_shutdown(void)
{
   if (s_loaded && s_stop)
      s_stop();
   s_started = 0;
   twinpad_host_unload();
}

static int twinpad_host_layout_enabled(void)
{
   settings_t *settings = config_get_ptr();
   return settings && settings->uints.video_screen_layout
         == VIDEO_SCREEN_LAYOUT_TWINPAD;
}

void twinpad_host_set_focus(int focused)
{
   focused = focused ? 1 : 0;
   if (focused == s_focus)
      return;
   s_focus = focused;
   if (s_loaded && s_set_capture)
      s_set_capture(focused);
}

void twinpad_host_layout_sync(void)
{
   int enabled;

   if (!s_loaded || !s_set_layout)
      return;
   enabled = twinpad_host_layout_enabled();
   if (enabled == s_layout)
      return;
   s_set_layout(enabled);
   s_layout = enabled;
   RARCH_LOG("[Twinpad] layout %s.\n", enabled ? "on" : "off");
}

void twinpad_host_auto_layout(void)
{
   settings_t *settings = config_get_ptr();
   int connected;
   unsigned wanted;

   if (!s_loaded || !settings)
      return;
   connected = twinpad_host_connected();
   if (connected == s_auto_connected)
      return;
   s_auto_connected = connected;
   wanted = connected ? VIDEO_SCREEN_LAYOUT_TWINPAD
                      : VIDEO_SCREEN_LAYOUT_VERTICAL;
   if (settings->uints.video_screen_layout != wanted)
   {
      configuration_set_uint(settings, settings->uints.video_screen_layout,
            wanted);
      RARCH_LOG("[Twinpad] Screen Layout auto -> %s.\n",
            connected ? "Twinpad" : "Vertical (default)");
   }
   twinpad_host_layout_sync();
}

int twinpad_host_top_rect(unsigned width, unsigned height,
      unsigned *out_x, unsigned *out_y,
      unsigned *out_width, unsigned *out_height)
{
   unsigned x = 0;
   unsigned y = 0;
   unsigned w = 0;
   unsigned h = 0;

   if (   !out_x || !out_y || !out_width || !out_height
       || width == 0 || height == 0 || s_forced_off)
      return 0;
   *out_x      = 0;
   *out_y      = 0;
   *out_width  = width;
   *out_height = height;
   if (!twinpad_host_layout_enabled())
      return 0;
   if (s_loaded && s_set_layout && s_top_rect)
   {
      twinpad_host_layout_sync();
      if (     s_top_rect(width, height, &x, &y, &w, &h)
            && x <= width && y <= height
            && w != 0 && h != 0 && w <= width - x && h <= height - y)
      {
         *out_x      = x;
         *out_y      = y;
         *out_width  = w;
         *out_height = h;
         return 1;
      }
   }
   if (!twinpad_layout_top_rect(width, height, &x, &y, &w, &h))
      return 0;
   *out_x      = x;
   *out_y      = y;
   *out_width  = w;
   *out_height = h;
   return 1;
}

static retro_microphone_t *twinpad_host_mic_open(
      const retro_microphone_params_t *params)
{
   unsigned rate = params && params->rate ? params->rate : 32000;

   if (!s_loaded || !s_mic_open || s_mic_open_flag)
      return NULL;
   if (!s_started)
   {
      s_start(NULL);
      s_started = 1;
   }
   if (!s_mic_open(rate))
      return NULL;
   RARCH_LOG("[Twinpad] microphone open rate=%u.\n", rate);
   s_mic_rate      = rate;
   s_mic_active    = 0;
   s_mic_open_flag = 1;
   return (retro_microphone_t *)&s_mic_handle;
}

static void twinpad_host_mic_close(retro_microphone_t *microphone)
{
   if (!microphone || !s_mic_open_flag)
      return;
   if (s_mic_close)
      s_mic_close();
   s_mic_open_flag = 0;
   s_mic_active    = 0;
}

static bool twinpad_host_mic_get_params(const retro_microphone_t *microphone,
      retro_microphone_params_t *params)
{
   if (!microphone || !params || !s_mic_open_flag)
      return false;
   params->rate = s_mic_rate ? s_mic_rate : 32000;
   return true;
}

static bool twinpad_host_mic_set_state(retro_microphone_t *microphone,
      bool state)
{
   if (!microphone || !s_mic_open_flag || !s_mic_set_state)
      return false;
   s_mic_active = state ? 1 : 0;
   RARCH_LOG("[Twinpad] microphone state=%d.\n", s_mic_active);
   s_mic_set_state(s_mic_active);
   return true;
}

static bool twinpad_host_mic_get_state(const retro_microphone_t *microphone)
{
   return microphone && s_mic_open_flag && s_mic_active;
}

static int twinpad_host_mic_read(retro_microphone_t *microphone,
      int16_t *samples, size_t num_samples)
{
   static int logged_read;
   int copied;

   if (!microphone || !samples || !s_mic_open_flag || !s_mic_active)
      return -1;
   if (num_samples == 0)
      return 0;
   copied = s_mic_read(samples, (unsigned)num_samples, s_mic_rate);
   if (!logged_read)
   {
      RARCH_LOG("[Twinpad] microphone first read=%d samples.\n", copied);
      logged_read = 1;
   }
   return copied < 0 ? -1 : copied;
}

int twinpad_host_microphone_interface(struct retro_microphone_interface *iface)
{
   static int logged;

   if (!iface || !s_loaded || !s_mic_open || !s_mic_read)
   {
      if (!logged)
      {
         RARCH_LOG("[Twinpad] microphone interface unavailable (loaded=%d symbols=%d).\n",
               s_loaded, (s_mic_open && s_mic_read) ? 1 : 0);
         logged = 1;
      }
      return 0;
   }

   memset(iface, 0, sizeof(*iface));
   iface->interface_version = RETRO_MICROPHONE_INTERFACE_VERSION;
   iface->open_mic          = twinpad_host_mic_open;
   iface->close_mic         = twinpad_host_mic_close;
   iface->get_params        = twinpad_host_mic_get_params;
   iface->set_mic_state     = twinpad_host_mic_set_state;
   iface->get_mic_state     = twinpad_host_mic_get_state;
   iface->read_mic          = twinpad_host_mic_read;
   if (!logged)
   {
      RARCH_LOG("[Twinpad] microphone iface exposed to core.\n");
      logged = 1;
   }
   return 1;
}

int twinpad_host_sensor_available(void)
{
   /* CR-218: la inercia ya no se captura para el core; el giro del telefono
    * va por el DualSense virtual como el resto de inputs. */
   return 0;
}

int twinpad_host_sensor(unsigned port, unsigned id, float *value)
{
   (void)port;
   (void)id;
   (void)value;
   return 0;
}

int twinpad_host_connected(void)
{
   if (!s_loaded)
      return 0;
   if (!s_started)
   {
      s_start(NULL);
      s_started = 1;
   }
   return s_connected ? s_connected() : 0;
}

void twinpad_host_frame(const void *data, unsigned width, unsigned height,
      size_t pitch, unsigned pix_fmt)
{
   int ok;

   if (!s_loaded || !s_frame || !data || width == 0 || height == 0)
      return;
   if (!s_started)
   {
      s_start(NULL);
      s_started = 1;
   }
   twinpad_host_layout_sync();
   ok = s_frame(data, width, height, pitch, pix_fmt);
   if (ok != s_frame_ok)
   {
      RARCH_LOG("[Twinpad] phone frame %s (%ux%u).\n",
            ok ? "on" : "waiting", width, height);
      s_frame_ok = ok;
   }
}

static int16_t twinpad_host_merge_axis(int16_t current, int value)
{
   int magnitude      = value < 0 ? -value : value;
   int current_mag    = current < 0 ? -(int)current : (int)current;
   return magnitude > current_mag ? (int16_t)value : current;
}

static int16_t twinpad_host_pointer(const twinpad_state *state, unsigned id)
{
   float rx = 0.0f;
   float ry = 0.0f;
   float rw = 1.0f;
   float rh = 1.0f;
   int x;
   int y;

   if (s_screen_rect)
      s_screen_rect(&rx, &ry, &rw, &rh);

   x = (int)((rx + (state->touch_x / 65535.0f) * rw) * 65535.0f) - 32768;
   y = (int)((ry + (state->touch_y / 65535.0f) * rh) * 65535.0f) - 32768;

   switch (id)
   {
      case RETRO_DEVICE_ID_POINTER_X:
         return (int16_t)x;
      case RETRO_DEVICE_ID_POINTER_Y:
         return (int16_t)y;
      case RETRO_DEVICE_ID_POINTER_PRESSED:
      case RETRO_DEVICE_ID_POINTER_COUNT:
         return state->touch_pressed ? 1 : 0;
      case RETRO_DEVICE_ID_POINTER_IS_OFFSCREEN:
         return 0;
      default:
         break;
   }
   return 0;
}

int16_t twinpad_host_input(unsigned port, unsigned device, unsigned idx,
      unsigned id, int16_t result)
{
   twinpad_state state;
   unsigned mask = device & RETRO_DEVICE_MASK;
   static int direct_input = -1;

   if (!s_loaded)
      return result;
   if (direct_input < 0)
   {
      const char *env = getenv("TWINPAD_TEST_DIRECT_INPUT");
      direct_input = (env && env[0] == '1' && env[1] == '\0') ? 1 : 0;
   }
   /* CR-218: en el puerto 0 el plugin solo consume el puntero táctil;
    * botones, sticks, gatillos y giro llegan por el DualSense virtual del SO.
    * Los jugadores >1 (puertos >0) conservan la inyección directa CR-174.
    * TWINPAD_TEST_DIRECT_INPUT=1 permite probar en hosts sin mando virtual. */
   if (port == 0 && mask != RETRO_DEVICE_POINTER && !direct_input)
      return result;
   if (mask == RETRO_DEVICE_POINTER && idx != 0)
      return result;
   /* CR-174: cada puerto lee su Twinpad; sin el símbolo nuevo solo el 1. */
   if (s_snapshot_player)
   {
      if (!s_snapshot_player(port + 1, &state))
         return result;
   }
   else if (port == 0 && s_snapshot)
   {
      if (!s_snapshot(&state))
         return result;
   }
   else
      return result;
   if (mask == RETRO_DEVICE_POINTER)
   {
      /* Sin contacto táctil capturado no se pisa el puntero del SO (cursor). */
      if (!state.has_touch)
         return result;
      return twinpad_host_pointer(&state, id);
   }
   switch (mask)
   {
      case RETRO_DEVICE_JOYPAD:
         if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
            return (int16_t)(result | (int16_t)(state.buttons & 0xffffu));
         if (id < 16u && (state.buttons & (1u << id)))
            return 1;
         break;
      case RETRO_DEVICE_ANALOG:
         if (idx == RETRO_DEVICE_INDEX_ANALOG_LEFT)
         {
            if (id == RETRO_DEVICE_ID_ANALOG_X)
               return twinpad_host_merge_axis(result, state.left_x);
            if (id == RETRO_DEVICE_ID_ANALOG_Y)
               return twinpad_host_merge_axis(result, state.left_y);
         }
         else if (idx == RETRO_DEVICE_INDEX_ANALOG_RIGHT)
         {
            if (id == RETRO_DEVICE_ID_ANALOG_X)
               return twinpad_host_merge_axis(result, state.right_x);
            if (id == RETRO_DEVICE_ID_ANALOG_Y)
               return twinpad_host_merge_axis(result, state.right_y);
         }
         break;
      default:
         break;
   }
   return result;
}
