#include "twinpad_host.h"

#include <stdlib.h>
#include <string.h>

#include "configuration.h"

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
typedef int (*twinpad_top_rect_t)(unsigned, unsigned, unsigned *, unsigned *,
      unsigned *, unsigned *);
typedef void (*twinpad_start_t)(const char *);
typedef void (*twinpad_stop_t)(void);
typedef int (*twinpad_frame_t)(const void *, unsigned, unsigned, size_t,
      unsigned);
typedef int (*twinpad_snapshot_t)(twinpad_state *);
typedef int (*twinpad_screen_rect_t)(float *, float *, float *, float *);

static int s_loaded;
static int s_disabled;
static int s_started;
static int s_layout = -1;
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
static twinpad_top_rect_t s_top_rect;
static twinpad_start_t s_start;
static twinpad_stop_t s_stop;
static twinpad_frame_t s_frame;
static twinpad_snapshot_t s_snapshot;
static twinpad_screen_rect_t s_screen_rect;

static void twinpad_host_clear_symbols(void)
{
   s_api_version  = NULL;
   s_available    = NULL;
   s_connected    = NULL;
   s_enabled      = NULL;
   s_set_enabled  = NULL;
   s_set_layout   = NULL;
   s_top_rect     = NULL;
   s_start        = NULL;
   s_stop         = NULL;
   s_frame        = NULL;
   s_snapshot     = NULL;
   s_screen_rect  = NULL;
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
   s_loaded = 0;
}

void twinpad_host_init(void)
{
   const char *path = getenv("TWINPAD_PLUGIN");
   const char *off  = getenv("TWINPAD");

   if (s_loaded || s_disabled)
      return;
   if (off && off[0] == '0' && off[1] == '\0')
   {
      s_disabled = 1;
      return;
   }

#ifdef _WIN32
   s_handle = LoadLibraryA(path ? path : "twinpad.dll");
#else
   if (path)
      s_handle = dlopen(path, RTLD_NOW);
   else
   {
      /* Directorio de trabajo primero; luego la búsqueda del cargador
       * (LD_LIBRARY_PATH, rpath, caché). */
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
   s_top_rect    = (twinpad_top_rect_t)GetProcAddress(s_handle, "twinpad_top_rect");
   s_start       = (twinpad_start_t)GetProcAddress(s_handle, "twinpad_start");
   s_stop        = (twinpad_stop_t)GetProcAddress(s_handle, "twinpad_stop");
   s_frame       = (twinpad_frame_t)GetProcAddress(s_handle, "twinpad_frame");
   s_snapshot    = (twinpad_snapshot_t)GetProcAddress(s_handle, "twinpad_snapshot");
   s_screen_rect = (twinpad_screen_rect_t)GetProcAddress(s_handle, "twinpad_screen_rect");
#else
   s_api_version = (twinpad_api_version_t)dlsym(s_handle, "twinpad_api_version");
   s_available   = (twinpad_available_t)dlsym(s_handle, "twinpad_available");
   s_connected   = (twinpad_connected_t)dlsym(s_handle, "twinpad_connected");
   s_enabled     = (twinpad_enabled_t)dlsym(s_handle, "twinpad_enabled");
   s_set_enabled = (twinpad_set_enabled_t)dlsym(s_handle, "twinpad_set_enabled");
   s_set_layout  = (twinpad_set_layout_t)dlsym(s_handle, "twinpad_set_layout");
   s_top_rect    = (twinpad_top_rect_t)dlsym(s_handle, "twinpad_top_rect");
   s_start       = (twinpad_start_t)dlsym(s_handle, "twinpad_start");
   s_stop        = (twinpad_stop_t)dlsym(s_handle, "twinpad_stop");
   s_frame       = (twinpad_frame_t)dlsym(s_handle, "twinpad_frame");
   s_snapshot    = (twinpad_snapshot_t)dlsym(s_handle, "twinpad_snapshot");
   s_screen_rect = (twinpad_screen_rect_t)dlsym(s_handle, "twinpad_screen_rect");
#endif

   if (   !s_api_version || !s_available || !s_connected || !s_enabled
       || !s_set_enabled || !s_set_layout || !s_start || !s_stop
       || !s_frame || !s_snapshot || !s_screen_rect || !s_top_rect
       || s_api_version() != TWINPAD_API_VERSION || !s_available())
   {
      RARCH_WARN("[Twinpad] plugin ABI mismatch; second screen and phone input disabled.\n");
      twinpad_host_unload();
      s_disabled = 1;
      return;
   }

   s_loaded = 1;
   s_layout = -1;
   twinpad_host_layout_sync();
   RARCH_LOG("[Twinpad] plugin loaded; second screen and phone input enabled.\n");
}

void twinpad_host_shutdown(void)
{
   if (s_loaded && s_stop)
      s_stop();
   s_started = 0;
   twinpad_host_unload();
}

void twinpad_host_layout_sync(void)
{
   settings_t *settings;
   int enabled;

   if (!s_loaded || !s_set_layout)
      return;
   settings = config_get_ptr();
   enabled  = (settings && settings->bools.twinpad_layout) ? 1 : 0;
   if (enabled == s_layout)
      return;
   s_set_layout(enabled);
   s_layout = enabled;
}

int twinpad_host_top_rect(unsigned width, unsigned height,
      unsigned *out_width, unsigned *out_height)
{
   unsigned x = 0;
   unsigned y = 0;
   unsigned w = 0;
   unsigned h = 0;
   settings_t *settings;

   if (!out_width || !out_height || width == 0 || height == 0)
      return 0;
   *out_width  = width;
   *out_height = height;
   if (!s_loaded || !s_set_layout || !s_top_rect)
      return 0;
   settings = config_get_ptr();
   if (!settings || !settings->bools.twinpad_layout)
      return 0;
   twinpad_host_layout_sync();
   if (!s_top_rect(width, height, &x, &y, &w, &h) || x != 0 || y != 0
         || w == 0 || h == 0)
      return 0;
   *out_width  = w;
   *out_height = h;
   return 1;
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
   if (!s_loaded || !s_frame || !data || width == 0 || height == 0)
      return;
   if (!s_started)
   {
      s_start(NULL);
      s_started = 1;
   }
   twinpad_host_layout_sync();
   s_frame(data, width, height, pitch, pix_fmt);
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

int16_t twinpad_host_input(unsigned device, unsigned idx, unsigned id,
      int16_t result)
{
   twinpad_state state;

   if (!s_loaded || !s_snapshot)
      return result;
   if (!s_snapshot(&state))
      return result;

   switch (device & RETRO_DEVICE_MASK)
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
      case RETRO_DEVICE_POINTER:
         if (idx == 0)
            return twinpad_host_pointer(&state, id);
         break;
      default:
         break;
   }
   return result;
}
