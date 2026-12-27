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

#include <stdlib.h>
#include <string.h>

#include "core_options.h"

typedef struct option
{
   const char *key;
   const char *default_value;
   const char *category;
   const char *name;
   const char *short_name;       /* within its category, NULL if it is the same */
   const char *info;
   const char *values;           /* value:label|value, a value without one is shown itself */
} option_t;

static const option_t options[] = {
   { "stella_console", "auto", "system",
     "Console Format", NULL,
     "The TV standard of the console, with its timing and its colors. \"Auto\" "
     "finds out what the ROM is made for. Changing it restarts the game.",
     "auto:Auto|ntsc:NTSC|pal:PAL|secam:SECAM|ntsc50:NTSC (50 Hz)|"
     "pal60:PAL (60 Hz)|secam60:SECAM (60 Hz)" },
   { "stella_right_controller", "auto", "system",
     "Right Port Controller (Restart)", NULL,
     "What is plugged into the right port. \"Auto\" is what the ROM is made "
     "for. A SaveKey keeps the high scores of games that support it. Takes "
     "effect when the content is loaded again.",
     "auto:Auto|savekey:SaveKey" },
   { "stella_palette", "standard", "video",
     "Color Palette", NULL,
     "The colors of the picture. \"User\" is the file stella.pal in the system "
     "directory, \"Custom\" is calculated from the color signal of the console.",
     "standard:Standard|z26|user:User|custom:Custom" },
   { "stella_filter", "disabled", "video",
     "TV Effects", NULL,
     "Shows the picture like a TV does, with the cable that connects it.",
     "disabled|composite:Composite|s-video:S-Video|rgb:RGB|"
     "badly adjusted:Badly adjusted" },
   { "stella_phosphor", "auto", "video",
     "Phosphor Mode", NULL,
     "Keeps an afterglow of the last picture, so that objects that are only "
     "drawn in every other frame don't flicker. \"Auto\" is on for the ROMs "
     "that are known to need it. The last two look for flicker: one is on as "
     "long as there is some, the other stays on once there was.",
     "auto:Auto|off:Off|on:On|while flickering:While flickering|"
     "after flickering:After flickering" },
   { "stella_phosphor_blend", "60", "video",
     "Phosphor Blend (%)", NULL,
     "How much of the last picture stays. A ROM can have a value of its own, "
     "which the mode \"Auto\" uses.",
     "0|5|10|15|20|25|30|35|40|45|50|55|60|65|70|75|80|85|90|95|100" },
   { "stella_crop_hoverscan", "disabled", "video",
     "Crop Horizontal Overscan", NULL,
     "Removes the left edge of the picture, which is black in many games.",
     "disabled|enabled" },
   { "stella_crop_voverscan", "0", "video",
     "Crop Vertical Overscan", NULL,
     "Removes that many lines at the top and at the bottom of the picture.",
     "0|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24" },
   { "stella_ntsc_aspect", "par", "video",
     "NTSC Aspect Ratio (%)", NULL,
     "The width of a pixel at 60 Hz, relative to its height.",
     "par:Pixel aspect ratio|75|76|77|78|79|80|81|82|83|84|85|86|87|88|89|90|"
     "91|92|93|94|95|96|97|98|99|100|101|102|103|104|105|106|107|108|109|110|"
     "111|112|113|114|115|116|117|118|119|120|121|122|123|124|125" },
   { "stella_pal_aspect", "par", "video",
     "PAL Aspect Ratio (%)", NULL,
     "The width of a pixel at 50 Hz, relative to its height.",
     "par:Pixel aspect ratio|75|76|77|78|79|80|81|82|83|84|85|86|87|88|89|90|"
     "91|92|93|94|95|96|97|98|99|100|101|102|103|104|105|106|107|108|109|110|"
     "111|112|113|114|115|116|117|118|119|120|121|122|123|124|125" },
   { "stella_stereo", "auto", "audio",
     "Stereo Sound", NULL,
     "Puts the two voices of the console on the left and on the right. "
     "\"Auto\" is on for the ROMs that are made for it.",
     "auto:Auto|off:Off|on:On" },
   { "stella_paddle_joypad_sensitivity", "3", "input",
     "Paddle D-Pad Sensitivity", "D-Pad Sensitivity",
     "How fast the D-Pad turns a paddle, or moves a trackball or mouse.",
     "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20" },
   { "stella_paddle_analog_sensitivity", "20", "input",
     "Paddle Analog Sensitivity", "Analog Sensitivity",
     "How far the analog stick turns a paddle, or how fast it moves a "
     "trackball or mouse.",
     "0|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|"
     "27|28|29|30" },
   { "stella_paddle_analog_deadzone", "15", "input",
     "Paddle Analog Deadzone (%)", "Analog Deadzone (%)",
     "How far the analog stick has to move before anything happens.",
     "0|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|"
     "27|28|29|30" },
   { "stella_paddle_analog_absolute", "disabled", "input",
     "Paddle Analog Absolute", "Analog Absolute",
     "The position of the analog stick is that of the paddle. If this is off, "
     "the stick turns the paddle for as long as it is held.",
     "disabled|enabled" },
   { "stella_paddle_mouse_sensitivity", "20", "input",
     "Paddle Mouse Sensitivity", "Mouse Sensitivity",
     "How fast the mouse turns a paddle or a driving controller.",
     "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|27|"
     "28|29|30|31|32|33|34|35|36|37|38|39|40|41|42|43|44|45|46|47|48|49|50" },
   { "stella_lightgun_crosshair", "disabled", "input",
     "Light Gun Crosshair", NULL,
     "Shows where a light gun is aimed at.",
     "disabled|enabled" }
};

#define NUM_OPTIONS (sizeof(options) / sizeof(options[0]))
/* The texts of an option for a frontend that only knows names and values */
#define VARIABLE_SIZE 512

static struct retro_core_option_v2_category categories[] = {
   { "system", "System", "The console and what is plugged into it." },
   { "video", "Video", "Colors, TV effects and the size of the picture." },
   { "audio", "Audio", "The sound." },
   { "input", "Input", "Paddles, light guns and everything that is moved like them." },
   { NULL, NULL, NULL }
};

/* The next one of 'values', which are taken apart, or NULL. Without a label,
   'label' is NULL. */
static char *next_value(char **values, char **label)
{
   char *end;
   char *value = *values;

   *label = NULL;
   if (!value)
      return NULL;
   if ((end = strchr(value, '|')))
      *end++ = '\0';
   *values = end;
   if ((*label = strchr(value, ':')))
      *(*label)++ = '\0';
   return value;
}

static void set_definitions(retro_environment_t environment)
{
   size_t i;
   size_t size = 0;
   char *text, *texts;
   struct retro_core_options_v2 all;
   struct retro_core_option_v2_definition *definitions;

   for (i = 0; i < NUM_OPTIONS; i++)
      size += strlen(options[i].values) + 1;

   /* The last one stays empty, and so does the last value of each */
   definitions = (struct retro_core_option_v2_definition*)
      calloc(NUM_OPTIONS + 1, sizeof(*definitions));
   texts       = (char*)malloc(size);
   if (definitions && texts)
   {
      for (i = 0, text = texts; i < NUM_OPTIONS; i++)
      {
         char *value, *label, *next;
         const option_t *option                         = &options[i];
         struct retro_core_option_v2_definition *output = &definitions[i];
         struct retro_core_option_value *values         = output->values;

         output->key              = option->key;
         output->desc             = option->name;
         output->desc_categorized = option->short_name;
         output->info             = option->info;
         output->category_key     = option->category;
         output->default_value    = option->default_value;

         size = strlen(option->values) + 1;
         memcpy(text, option->values, size);
         next = text;
         while ((value = next_value(&next, &label)))
         {
            values->value = value;
            values->label = label;
            values++;
         }
         text += size;
      }

      all.categories  = categories;
      all.definitions = definitions;
      environment(RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2, &all);
   }
   free(texts);
   free(definitions);
}

/* "Name; default|value|value" */
static void write_variable(const option_t *option, char *out)
{
   char *value, *label;
   char values[VARIABLE_SIZE];
   char *next = values;

   strcpy(values, option->values);
   strcpy(out, option->name);
   strcat(out, "; ");
   strcat(out, option->default_value);
   while ((value = next_value(&next, &label)))
      if (strcmp(value, option->default_value) != 0)
      {
         strcat(out, "|");
         strcat(out, value);
      }
}

static void set_variables(retro_environment_t environment)
{
   size_t i;
   struct retro_variable variables[NUM_OPTIONS + 1];
   char *texts = (char*)malloc(NUM_OPTIONS * VARIABLE_SIZE);

   if (!texts)
      return;
   for (i = 0; i < NUM_OPTIONS; i++)
   {
      variables[i].key   = options[i].key;
      variables[i].value = texts + i * VARIABLE_SIZE;
      write_variable(&options[i], texts + i * VARIABLE_SIZE);
   }
   variables[i].key   = NULL;
   variables[i].value = NULL;
   environment(RETRO_ENVIRONMENT_SET_VARIABLES, variables);
   free(texts);
}

void core_options_set(retro_environment_t environment)
{
   unsigned version = 0;

   if (environment(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION, &version) && version >= 2)
      set_definitions(environment);
   else
      set_variables(environment);
}
