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

#ifndef VIDEO_SDL_H
#define VIDEO_SDL_H

#include <boolean.h>
#include <retro_common_api.h>

#include "settings.h"
#include "surface.h"

RETRO_BEGIN_DECLS

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;

#define VIDEO_MAX_DISPLAYS  16
#define VIDEO_MAX_RENDERERS 16

/* Colors as in the memory of a surface */
#define video_rgb(r, g, b) \
   (0xff000000 | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
#define video_alpha(pixel) ((uint8_t)((pixel) >> 24))

typedef struct video_rect
{
   int x;
   int y;
   int w;
   int h;
} video_rect_t;

typedef struct video_display
{
   int width;
   int height;
   /* Without the parts of the desktop that are always seen, and the frame */
   int window_width;
   int window_height;
} video_display_t;

typedef struct video_renderer
{
   char name[32];             /* the one of SDL, which the settings have */
   char label[32];
} video_renderer_t;

typedef struct video_mode
{
   int width;                 /* of the window or the display */
   int height;
   bool is_fullscreen;
   int display;
   int x;                     /* of the window, unless it is centered */
   int y;
   int refresh_rate;          /* of the game, or 0 */
} video_mode_t;

/**
  The window, and what draws to it.
*/
typedef struct video
{
   settings_t *settings;      /* lent */
   struct SDL_Window *window;
   struct SDL_Renderer *renderer;
   /* Every renderer has another number; its textures only exist as long as it
      does. */
   unsigned renderer_number;
   bool has_targets;          /* it can draw to textures */
   bool is_centered;
   char title[256];

   /* Both may differ because of the resolution of the display. */
   int window_width;
   int window_height;
   int render_width;
   int render_height;

   video_display_t displays[VIDEO_MAX_DISPLAYS];
   int num_displays;
   video_renderer_t renderers[VIDEO_MAX_RENDERERS];
   int num_renderers;

   struct video_surface *surfaces;     /* all that there are */
} video_t;

/* From coordinates of the window to those of the renderer */
#define video_scale_x(video, x) ((x) * (video)->render_width / (video)->window_width)
#define video_scale_y(video, y) ((y) * (video)->render_height / (video)->window_height)

/* False if there is no video at all; there is no window yet. */
bool video_init(video_t *video, settings_t *settings);
void video_free(video_t *video);

/* Opens a window or changes the one there is. False if that isn't possible. */
bool video_set_mode(video_t *video, const video_mode_t *mode);
void video_set_title(video_t *video, const char *title);
bool video_is_fullscreen(const video_t *video);
/* Neither centered nor fullscreen */
bool video_is_positioned(const video_t *video);
void video_get_position(const video_t *video, int *x, int *y);
/* The display that has the window; negative if there is none */
int video_get_display(const video_t *video);
int video_refresh_rate(const video_t *video);
void video_show_cursor(bool show);
void video_grab_mouse(bool grab);
/* Several lines */
void video_describe(const video_t *video, char *text, size_t size);

void video_clear(video_t *video);
/* Everything that was drawn is seen now */
void video_present(video_t *video);
/* What is seen; 'pitch' is in bytes */
void video_read_pixels(const video_t *video, uint32_t *pixels, size_t pitch, const video_rect_t *rect);

enum video_scaling
{
   VIDEO_NEAREST,
   VIDEO_SHARP,               /* by a whole number first, then smooth */
   VIDEO_SMOOTH
};

/**
  A surface that is shown, or a part of it. It gets to the GPU only if it has
  changed.
*/
typedef struct video_surface
{
   surface_t image;
   video_t *video;            /* lent; NULL if it is gone */
   struct video_surface *next;
   struct video_surface **link;        /* what leads to this one */
   video_rect_t src;          /* of the image */
   video_rect_t dst;          /* of the window */
   enum video_scaling scaling;
   bool is_hidden;
   bool is_blended;
   unsigned alpha;            /* in percent, if it is blended */

   /* The one shown last, and the one before it, which the GPU may still use.
      Those of 'scaled' are for VIDEO_SHARP only. */
   struct SDL_Texture *textures[2];
   struct SDL_Texture *scaled[2];
   int current;
   /* What they were made for */
   unsigned renderer_number;
   enum video_scaling used_scaling;
   int width;
   int height;
   int scaled_width;
   int scaled_height;
} video_surface_t;

/* False if there is no memory. It may not be moved. */
bool video_surface_init(video_surface_t *surface, video_t *video, int width, int height,
      enum video_scaling scaling);
/* One that has no pixels of its own: they are written to what is lent for each
   picture, all of 'src' in lines that are 'pitch' pixels apart. NULL if that
   isn't possible now. */
void video_surface_init_stream(video_surface_t *surface, video_t *video, int width, int height,
      enum video_scaling scaling);
uint32_t *video_surface_lock(video_surface_t *surface, int *pitch);
void video_surface_unlock(video_surface_t *surface);
/* Also for one that is empty, or was never made */
void video_surface_free(video_surface_t *surface);
/* It is empty then, and shown as large as it is. */
bool video_surface_resize(video_surface_t *surface, int width, int height);
/* Makes new textures for all of them */
void video_reload_surfaces(video_t *video);
/* False if nothing was drawn */
bool video_surface_render(video_surface_t *surface);

RETRO_END_DECLS

#endif /* VIDEO_SDL_H */
