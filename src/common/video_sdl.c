/*============================================================================
//
//   SSSS    tt          lll  lll
//  SS  SS   tt           ll   ll
//  SS     tttttt  eeee   ll   ll   aaaa
//   SSSS    tt   ee  ee  ll   ll      aa
//      SS   tt   eeeeee  ll   ll   aaaaa  --  "An Atari 2600 VCS Emulator"
//  SS  SS   tt   ee      ll   ll  aa  aa
//   SSSS     ttt  eeeee llll llll  aaaaa
//
// Copyright (c) 1995-2024 by Bradford W. Mott, Stephen Anthony
// and the Stella Team
//
// See the file "License.txt" for information on usage and redistribution of
// this file, and for a DISCLAIMER OF ALL WARRANTIES.
//==========================================================================*/

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <SDL.h>

#include <compat/strl.h>

#include "logger.h"
#include "video_sdl.h"

#if !defined(BSPF_MACOS) && !defined(RETRON77)
#include "stella_icon.h"
#endif

#define PIXEL_FORMAT SDL_PIXELFORMAT_ARGB8888

static void say_error(const char *what)
{
   char text[400];

   sprintf(text, "ERROR: %s: %.300s", what, SDL_GetError());
   logger_error(text);
}

/* ---------------------------------------------------------------------- */
/* What there is                                                          */
/* ---------------------------------------------------------------------- */

/* Only for the log: a line for each resolution */
static void log_modes(int display, const SDL_DisplayMode *desktop)
{
   int i;
   char text[400];
   int width       = 0;
   int height      = 0;
   const int count = SDL_GetNumDisplayModes(display);
   const char *name = SDL_GetDisplayName(display);

   sprintf(text, "Supported video modes (%d) for display %d (%.200s):", count, display,
         name ? name : "");
   for (i = 0; i < count; i++)
   {
      SDL_DisplayMode mode;
      char rate[40];

      if (SDL_GetDisplayMode(display, i, &mode))
         continue;
      if (mode.w != width || mode.h != height)
      {
         logger_debug(text);
         width  = mode.w;
         height = mode.h;
         sprintf(text, "  %4dx%4d: ", width, height);
      }
      sprintf(rate, "%dHz%s", mode.refresh_rate, mode.w == desktop->w && mode.h == desktop->h &&
            mode.refresh_rate == desktop->refresh_rate ? "* " : "  ");
      strlcat(text, rate, sizeof(text));
   }
   logger_debug(text);
}

static void find_displays(video_t *video)
{
   int i;
   int top    = 0;
   int bottom = 0;
#if SDL_VERSION_ATLEAST(2,0,5)
   /* The title of a window isn't a part of its size. */
   SDL_Window *window = SDL_CreateWindow("", 0, 0, 0, 0, SDL_WINDOW_HIDDEN);

   if (window)
   {
      SDL_GetWindowBordersSize(window, &top, NULL, &bottom, NULL);
      SDL_DestroyWindow(window);
   }
#endif

   video->num_displays = SDL_max(SDL_min(SDL_GetNumVideoDisplays(), VIDEO_MAX_DISPLAYS), 0);
   for (i = 0; i < video->num_displays; i++)
   {
      SDL_Rect rect;
      SDL_DisplayMode mode;
      video_display_t *display = &video->displays[i];

      memset(&mode, 0, sizeof(mode));
      SDL_GetDesktopDisplayMode(i, &mode);
      display->width         = mode.w;
      display->height        = mode.h;
      display->window_width  = mode.w;
      display->window_height = mode.h;
#if SDL_VERSION_ATLEAST(2,0,5)
      if (!SDL_GetDisplayUsableBounds(i, &rect))
      {
         display->window_width  = rect.w;
         display->window_height = rect.h - top - bottom;
      }
#endif
      log_modes(i, &mode);
   }
}

static void find_renderers(video_t *video)
{
   static const video_renderer_t known[] = {
      { "direct3d",   "Direct3D"    },
      { "direct3d11", "Direct3D 11" },
      { "direct3d12", "Direct3D 12" },
      { "metal",      "Metal"       },
      { "opengl",     "OpenGL"      },
      { "opengles",   "OpenGL ES"   },
      { "opengles2",  "OpenGL ES 2" },
      { "software",   "Software"    }
   };
   int i, j;
   const int count = SDL_GetNumRenderDrivers();

   for (i = 0; i < count && video->num_renderers < VIDEO_MAX_RENDERERS; i++)
   {
      SDL_RendererInfo info;
      video_renderer_t *renderer = &video->renderers[video->num_renderers];

      if (SDL_GetRenderDriverInfo(i, &info))
         continue;
      strlcpy(renderer->name, info.name, sizeof(renderer->name));
      strlcpy(renderer->label, info.name, sizeof(renderer->label));
      for (j = 0; j < (int)(sizeof(known) / sizeof(known[0])); j++)
         if (!strcmp(info.name, known[j].name))
            strcpy(renderer->label, known[j].label);
      video->num_renderers++;
   }
}

bool video_init(video_t *video, settings_t *settings)
{
   memset(video, 0, sizeof(*video));
   video->settings = settings;
   if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0)
      return false;

   find_displays(video);
   find_renderers(video);
   return true;
}

/* Before the window, which it belongs to */
static void destroy_renderer(video_t *video)
{
   if (!video->renderer)
      return;
   SDL_DestroyRenderer(video->renderer);
   video->renderer = NULL;
   video->renderer_number++;
}

static void free_textures(video_surface_t *surface);

void video_free(video_t *video)
{
   /* Their owners may keep them a bit longer. */
   while (video->surfaces)
   {
      video_surface_t *surface = video->surfaces;

      free_textures(surface);
      video->surfaces = surface->next;
      surface->video  = NULL;
      surface->link   = NULL;
      surface->next   = NULL;
   }

   destroy_renderer(video);
   if (video->window)
   {
      /* Some systems crash otherwise */
      SDL_SetWindowFullscreen(video->window, 0);
      SDL_DestroyWindow(video->window);
      video->window = NULL;
   }
   if (SDL_WasInit(SDL_INIT_VIDEO))
      SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_TIMER);
}

/* ---------------------------------------------------------------------- */
/* The window                                                             */
/* ---------------------------------------------------------------------- */

static void set_icon(video_t *video)
{
#if !defined(BSPF_MACOS) && !defined(RETRON77)
   SDL_Surface *surface = SDL_CreateRGBSurfaceFrom((void*)stella_icon, 32, 32, 32, 32 * 4,
         0xFF0000, 0x00FF00, 0x0000FF, 0xFF000000);

   SDL_SetWindowIcon(video->window, surface);
   SDL_FreeSurface(surface);
#else
   (void)video;
#endif
}

/* At least a part of it has to be on one of the displays. */
static void find_position(const video_t *video, const video_mode_t *mode, int *x, int *y)
{
   int i;
   int x1 = INT_MAX;
   int y1 = INT_MAX;
   int x2 = 0;
   int y2 = 0;

   for (i = 0; i < video->num_displays; i++)
   {
      SDL_Rect rect;

#if SDL_VERSION_ATLEAST(2,0,5)
      if (SDL_GetDisplayUsableBounds(i, &rect))
#else
      if (SDL_GetDisplayBounds(i, &rect))
#endif
         continue;
      x1 = SDL_min(x1, rect.x);
      y1 = SDL_min(y1, rect.y);
      x2 = SDL_max(x2, rect.x + rect.w);
      y2 = SDL_max(y2, rect.y + rect.h);
   }
   *x = mode->x;
   *y = mode->y;
   if (x1 == INT_MAX)
      return;
   *x = SDL_max(SDL_min(*x, x2 - 50), x1 - mode->width + 50);
   *y = SDL_max(SDL_min(*y, y2 - 50), y1 + 50);
}

#ifndef BSPF_MACOS
/* How far a rate is from being a multiple of that of the game, which may also be
   rounded up (59.94 Hz) */
static double get_deviation(int rate, int game_rate)
{
   const double factor  = SDL_min((double)rate / game_rate, (double)rate / (game_rate - 1));
   const double nearest = (double)(int)(factor + 0.5);

   return (factor > nearest ? factor - nearest : nearest - factor) / factor;
}

/* A mode of the display that is better for the game than the current one */
static bool find_mode(int display, int game_rate, SDL_DisplayMode *best)
{
   int i;
   double deviation;
   SDL_DisplayMode wanted;
   bool found = false;

   if (SDL_GetCurrentDisplayMode(display, &wanted))
   {
      logger_error("ERROR: Display mode could not be retrieved");
      return false;
   }
   if (!wanted.refresh_rate)
      return false;
   deviation = get_deviation(wanted.refresh_rate, game_rate);

   /* Once or twice as fast, of the same size */
   for (i = 1; i <= 2; i++)
   {
      SDL_DisplayMode mode;

      wanted.refresh_rate = game_rate * i;
      if (!SDL_GetClosestDisplayMode(display, &wanted, &mode))
      {
         logger_error("ERROR: Closest display mode could not be retrieved");
         break;
      }
      if (mode.refresh_rate && get_deviation(mode.refresh_rate, game_rate) < deviation)
      {
         deviation = get_deviation(mode.refresh_rate, game_rate);
         *best     = mode;
         found     = true;
      }
   }
   return found;
}
#endif

static bool has_target_support(video_t *video)
{
   bool result;
   SDL_RendererInfo info;
   SDL_Texture *texture;

   if (SDL_GetRendererInfo(video->renderer, &info) || !(info.flags & SDL_RENDERER_TARGETTEXTURE) ||
         !(texture = SDL_CreateTexture(video->renderer, PIXEL_FORMAT, SDL_TEXTUREACCESS_TARGET,
               16, 16)))
      return false;
   result = !SDL_SetRenderTarget(video->renderer, texture);
   SDL_SetRenderTarget(video->renderer, NULL);
   SDL_DestroyTexture(texture);
   return result;
}

/* Only if there is none, or if the settings want another one */
static bool create_renderer(video_t *video)
{
   SDL_RendererInfo info;
   const char *name   = settings_get(video->settings, "video");
   const Uint32 flags = SDL_RENDERER_ACCELERATED |
      (settings_get_bool(video->settings, "vsync") && !settings_get_bool(video->settings, "turbo") ?
       SDL_RENDERER_PRESENTVSYNC : 0);

   if (!video->renderer || SDL_GetRendererInfo(video->renderer, &info) || strcmp(name, info.name) ||
         (info.flags & (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC)) != flags)
   {
      destroy_renderer(video);
      if (name[0])
         SDL_SetHint(SDL_HINT_RENDER_DRIVER, name);
      video->renderer = SDL_CreateRenderer(video->window, -1, flags);
      if (!video->renderer)
      {
         say_error("Unable to create SDL renderer");
         return false;
      }

      video->has_targets = has_target_support(video);
      if (!video->has_targets)
         logger_info("Render targets are not supported --- QIS not available");
      SDL_GetWindowSize(video->window, &video->window_width, &video->window_height);
      SDL_GetRendererOutputSize(video->renderer, &video->render_width, &video->render_height);
   }
   video_clear(video);

   /* It may be another one than that */
   if (!SDL_GetRendererInfo(video->renderer, &info))
      settings_set(video->settings, "video", info.name);
   return true;
}

bool video_set_mode(video_t *video, const video_mode_t *mode)
{
   int x, y;
   SDL_DisplayMode adapted;
   bool is_adapted   = false;
   const int display = SDL_min(video->num_displays - 1, mode->display);
#ifndef BSPF_MACOS
   const int rate    = mode->refresh_rate;
#endif

   if (!SDL_WasInit(SDL_INIT_VIDEO))
      return false;

   video->is_centered = settings_get_bool(video->settings, "center");
   if (video->is_centered)
      x = y = SDL_WINDOWPOS_CENTERED_DISPLAY(display);
   else
      find_position(video, mode, &x, &y);

#ifndef BSPF_MACOS
   if (mode->is_fullscreen && rate > 1 && settings_get_bool(video->settings, "tia.fs_refresh"))
   {
      const int current = video_refresh_rate(video);

      if (current % rate && current % (rate - 1))
         is_adapted = find_mode(display, rate, &adapted);
   }
#endif

   /* Another one would flash in fullscreen mode, so keep it if possible. */
   if (video->window)
   {
      int w, h;

      SDL_GetWindowSize(video->window, &w, &h);
      if (w != mode->width || h != mode->height || is_adapted ||
            SDL_GetWindowDisplayIndex(video->window) != display)
      {
         destroy_renderer(video);
         SDL_DestroyWindow(video->window);
         video->window = NULL;
      }
   }

   if (video->window)
   {
      SDL_SetWindowTitle(video->window, video->title);
      SDL_SetWindowPosition(video->window, x, y);
   }
   else
   {
      video->window = SDL_CreateWindow(video->title, x, y, mode->width, mode->height,
            SDL_WINDOW_ALLOW_HIGHDPI | (!mode->is_fullscreen ? 0 : is_adapted ?
               SDL_WINDOW_FULLSCREEN : SDL_WINDOW_FULLSCREEN_DESKTOP));
      if (!video->window)
      {
         say_error("Unable to open SDL window");
         return false;
      }
      set_icon(video);
   }

   if (is_adapted)
   {
      if (SDL_SetWindowDisplayMode(video->window, &adapted))
         logger_error("ERROR: Display refresh rate change failed");
      else
      {
         char text[120];

         sprintf(text, "Display refresh rate changed to %d Hz (%dx%d)", adapted.refresh_rate,
               adapted.w, adapted.h);
         logger_info(text);
      }
   }
   return create_renderer(video);
}

void video_set_title(video_t *video, const char *title)
{
   strlcpy(video->title, title, sizeof(video->title));
   if (video->window)
      SDL_SetWindowTitle(video->window, video->title);
}

bool video_is_fullscreen(const video_t *video)
{
#ifdef WINDOWED_SUPPORT
   return video->window && (SDL_GetWindowFlags(video->window) & SDL_WINDOW_FULLSCREEN_DESKTOP);
#else
   (void)video;
   return true;
#endif
}

bool video_is_positioned(const video_t *video)
{
   return !video->is_centered && video->window &&
      !(SDL_GetWindowFlags(video->window) & SDL_WINDOW_FULLSCREEN_DESKTOP);
}

void video_get_position(const video_t *video, int *x, int *y)
{
   SDL_GetWindowPosition(video->window, x, y);
}

int video_get_display(const video_t *video)
{
   return video->window ? SDL_GetWindowDisplayIndex(video->window) : -1;
}

int video_refresh_rate(const video_t *video)
{
   SDL_DisplayMode mode;

   if (!video->window)
      return 0;
   if (!SDL_GetCurrentDisplayMode(video_get_display(video), &mode))
      return mode.refresh_rate;
   logger_error("Could not retrieve current display mode");
   return 0;
}

void video_show_cursor(bool show)
{
   SDL_ShowCursor(show ? SDL_ENABLE : SDL_DISABLE);
}

void video_grab_mouse(bool grab)
{
   SDL_SetRelativeMouseMode(grab ? SDL_TRUE : SDL_FALSE);
}

void video_describe(const video_t *video, char *text, size_t size)
{
   SDL_RendererInfo info;
   char line[200];
   const char *driver = SDL_GetCurrentVideoDriver();

   sprintf(line, "Video system: %.100s\n", driver ? driver : "none");
   strlcpy(text, line, size);
   if (!video->renderer || SDL_GetRendererInfo(video->renderer, &info))
      return;

   sprintf(line, "  Renderer: %.100s\n", info.name);
   strlcat(text, line, size);
   if (info.max_texture_width > 0 && info.max_texture_height > 0)
   {
      sprintf(line, "  Max texture: %dx%d\n", info.max_texture_width, info.max_texture_height);
      strlcat(text, line, size);
   }
   sprintf(line, "  Flags: %cvsync, %caccel\n",
         info.flags & SDL_RENDERER_PRESENTVSYNC ? '+' : '-',
         info.flags & SDL_RENDERER_ACCELERATED ? '+' : '-');
   strlcat(text, line, size);
}

void video_clear(video_t *video)
{
   SDL_RenderClear(video->renderer);
}

void video_present(video_t *video)
{
   SDL_RenderPresent(video->renderer);
}

void video_read_pixels(const video_t *video, uint32_t *pixels, size_t pitch, const video_rect_t *rect)
{
   SDL_Rect r;

   r.x = rect->x;
   r.y = rect->y;
   r.w = rect->w;
   r.h = rect->h;
   SDL_RenderReadPixels(video->renderer, &r, PIXEL_FORMAT, pixels, (int)pitch);
}

/* ---------------------------------------------------------------------- */
/* Surfaces                                                               */
/* ---------------------------------------------------------------------- */

static void set_size(video_surface_t *surface, int width, int height)
{
   memset(&surface->src, 0, sizeof(surface->src));
   surface->src.w = width;
   surface->src.h = height;
   surface->dst   = surface->src;
}

void video_surface_init_stream(video_surface_t *surface, video_t *video, int width, int height,
      enum video_scaling scaling)
{
   memset(surface, 0, sizeof(*surface));
   surface->video        = video;
   surface->scaling      = scaling;
   surface->alpha        = 100;
   surface->image.width  = width;
   surface->image.height = height;
   set_size(surface, width, height);

   surface->next = video->surfaces;
   surface->link = &video->surfaces;
   if (surface->next)
      surface->next->link = &surface->next;
   video->surfaces = surface;
}

bool video_surface_init(video_surface_t *surface, video_t *video, int width, int height,
      enum video_scaling scaling)
{
   video_surface_init_stream(surface, video, width, height, scaling);
   return surface_init(&surface->image, width, height);
}

static void free_textures(video_surface_t *surface)
{
   int i;

   for (i = 0; i < 2; i++)
   {
      /* Those of another renderer are gone already */
      if (surface->renderer_number == surface->video->renderer_number)
      {
         if (surface->textures[i])
            SDL_DestroyTexture(surface->textures[i]);
         if (surface->scaled[i])
            SDL_DestroyTexture(surface->scaled[i]);
      }
      surface->textures[i] = NULL;
      surface->scaled[i]   = NULL;
   }
   surface->image.is_changed = true;
}

void video_surface_free(video_surface_t *surface)
{
   if (surface->video)
   {
      free_textures(surface);
      *surface->link = surface->next;
      if (surface->next)
         surface->next->link = surface->link;
   }
   surface->video = NULL;
   surface_free(&surface->image);
}

bool video_surface_resize(video_surface_t *surface, int width, int height)
{
   surface_free(&surface->image);
   set_size(surface, width, height);
   return surface_init(&surface->image, width, height);
}

void video_reload_surfaces(video_t *video)
{
   video_surface_t *surface;

   for (surface = video->surfaces; surface; surface = surface->next)
      free_textures(surface);
}

static SDL_Texture *create_texture(video_surface_t *surface, int access, int width, int height,
      bool is_smooth)
{
   SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, is_smooth ? "1" : "0");
   return SDL_CreateTexture(surface->video->renderer, PIXEL_FORMAT, access, width, height);
}

/* Drop those which don't fit any more. */
static void check_textures(video_surface_t *surface, int dst_width, int dst_height)
{
   int width                 = 0;
   int height                = 0;
   const video_t *video      = surface->video;
   enum video_scaling scaling = surface->scaling;

   /* It has to become larger for that */
   if (scaling == VIDEO_SHARP && (!video->has_targets || surface->src.w >= dst_width ||
            surface->src.h >= dst_height))
      scaling = VIDEO_SMOOTH;
   if (scaling == VIDEO_SHARP)
   {
      width  = dst_width / surface->src.w * surface->src.w;
      height = dst_height / surface->src.h * surface->src.h;
   }

   if (surface->renderer_number == video->renderer_number && surface->used_scaling == scaling &&
         surface->width == surface->src.w && surface->height == surface->src.h &&
         surface->scaled_width == width && surface->scaled_height == height)
      return;

   free_textures(surface);
   surface->renderer_number = video->renderer_number;
   surface->used_scaling    = scaling;
   surface->width           = surface->src.w;
   surface->height          = surface->src.h;
   surface->scaled_width    = width;
   surface->scaled_height   = height;
}

/* The next one, which isn't shown */
static SDL_Texture *get_next_texture(video_surface_t *surface)
{
   const int i = !surface->current;

   if (!surface->textures[i])
      surface->textures[i] = create_texture(surface, SDL_TEXTUREACCESS_STREAMING, surface->width,
            surface->height, surface->used_scaling == VIDEO_SMOOTH);
   return surface->textures[i];
}

/* Now it is */
static bool use_next_texture(video_surface_t *surface)
{
   const int i            = !surface->current;
   SDL_Renderer *renderer = surface->video->renderer;

   if (surface->used_scaling == VIDEO_SHARP)
   {
      if (!surface->scaled[i] && !(surface->scaled[i] = create_texture(surface,
                  SDL_TEXTUREACCESS_TARGET, surface->scaled_width, surface->scaled_height, true)))
         return false;
      SDL_SetRenderTarget(renderer, surface->scaled[i]);
      SDL_SetTextureBlendMode(surface->textures[i], SDL_BLENDMODE_NONE);
      SDL_RenderCopy(renderer, surface->textures[i], NULL, NULL);
      SDL_SetRenderTarget(renderer, NULL);
   }
   surface->current          = i;
   surface->image.is_changed = false;
   return true;
}

static bool upload(video_surface_t *surface)
{
   SDL_Texture *texture;
   const surface_t *image = &surface->image;

   if (!image->pixels || !(texture = get_next_texture(surface)))
      return false;
   SDL_UpdateTexture(texture, NULL, image->pixels + (size_t)surface->src.y * image->width +
         surface->src.x, image->width * (int)sizeof(uint32_t));
   return use_next_texture(surface);
}

/* False if it can't be shown. Where it is, if it is */
static bool prepare(video_surface_t *surface, SDL_Rect *dst)
{
   const video_t *video = surface->video;

   if (!video || !video->renderer || surface->is_hidden ||
         surface->src.w <= 0 || surface->src.h <= 0 ||
         surface->src.x + surface->src.w > surface->image.width ||
         surface->src.y + surface->src.h > surface->image.height)
      return false;
   dst->x = video_scale_x(video, surface->dst.x);
   dst->y = video_scale_y(video, surface->dst.y);
   dst->w = video_scale_x(video, surface->dst.w);
   dst->h = video_scale_y(video, surface->dst.h);
   check_textures(surface, dst->w, dst->h);
   return true;
}

uint32_t *video_surface_lock(video_surface_t *surface, int *pitch)
{
   int bytes;
   void *pixels;
   SDL_Rect dst;
   SDL_Texture *texture;

   if (!prepare(surface, &dst) || !(texture = get_next_texture(surface)) ||
         SDL_LockTexture(texture, NULL, &pixels, &bytes))
      return NULL;
   *pitch = bytes / (int)sizeof(uint32_t);
   return (uint32_t*)pixels;
}

void video_surface_unlock(video_surface_t *surface)
{
   SDL_UnlockTexture(surface->textures[!surface->current]);
   use_next_texture(surface);
}

bool video_surface_render(video_surface_t *surface)
{
   SDL_Rect dst;
   SDL_Texture *texture;

   if (!prepare(surface, &dst) || (surface->image.is_changed && !upload(surface)))
      return false;

   texture = surface->used_scaling == VIDEO_SHARP ? surface->scaled[surface->current] :
      surface->textures[surface->current];
   SDL_SetTextureBlendMode(texture, surface->is_blended ? SDL_BLENDMODE_BLEND :
         SDL_BLENDMODE_NONE);
   SDL_SetTextureAlphaMod(texture, (Uint8)(surface->is_blended ? surface->alpha * 255 / 100 : 255));
   return !SDL_RenderCopy(surface->video->renderer, texture, NULL, &dst);
}
