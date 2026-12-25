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

#include <stdio.h>

#if defined(BSPF_UNIX) || defined(BSPF_MACOS)
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#include "Version.hxx"
#include "settings.h"

static const char *const text[] = {
   "\nStella version " STELLA_VERSION "\n\n",
   "Usage: stella [options ...] romfile\n",
   "       Run without any options or romfile to use the ROM launcher\n",
   "       Consult the manual for more in-depth information\n\n",
   "Valid options are:\n\n",
   "  -video        <type>         Type is one of the following:\n",
#ifdef BSPF_WINDOWS
   "                 direct3d        Direct3D acceleration\n",
#endif
   "                 opengl          OpenGL acceleration\n",
   "                 opengles2       OpenGLES 2 acceleration\n",
   "                 opengles        OpenGLES 1 acceleration\n",
   "                 software        Software mode (no acceleration)\n\n",
   "  -vsync        <1|0>          Enable 'synchronize to vertical blank interrupt'\n",
   "  -fullscreen   <1|0>          Enable fullscreen mode\n",
   "  -center       <1|0>          Centers game window in windowed modes\n",
   "  -windowedpos  <XxY>          Sets the window position in windowed emulator mode\n",
   "  -display      <number>       Sets the display for Stella's emulator\n\n",
   "  -palette        <standard|     Use the specified color palette\n",
   "                   z26|user|\n",
   "                   custom>\n",
   "  -pal.phase_ntsc  <number>      Phase shift for NTSC 'custom' palette\n",
   "  -pal.phase_pal   <number>      Phase shift for PAL 'custom' palette\n",
   "  -pal.red_scale   <-1.0 - 1.0>  Adjust red scale for 'custom' palette\n",
   "  -pal.red_shift   <-1.0 - 1.0>  Adjust red shift for 'custom' palette\n",
   "  -pal.green_scale <-1.0 - 1.0>  Adjust green scale for 'custom' palette\n",
   "  -pal.green_shift <-1.0 - 1.0>  Adjust green shift for 'custom' palette\n",
   "  -pal.blue_scale  <-1.0 - 1.0>  Adjust blue scale for 'custom' palette\n",
   "  -pal.blue_shift  <-1.0 - 1.0>  Adjust blue shift for 'custom' palette\n",
   "  -pal.hue         <-1.0 - 1.0>  Adjust hue for current palette\n",
   "  -pal.saturation  <-1.0 - 1.0>  Adjust saturation of current palette\n",
   "  -pal.contrast    <-1.0 - 1.0>  Adjust contrast of current palette\n",
   "  -pal.brightness  <-1.0 - 1.0>  Adjust brightness of current palette\n",
   "  -pal.gamma       <-1.0 - 1.0>  Adjust gamma of current palette\n\n",
   "  -detectpal60     <1|0>         Enable PAL-60 autodetection\n",
   "  -detectntsc50    <1|0>         Enable NTSC-50 autodetection\n\n",
   "  -speed           <number>      Run emulation at the given speed\n",
   "  -turbo           <1|0>         Enable 'Turbo' mode for maximum emulation speed\n",
   "  -uimessages      <1|0>         Show onscreen UI messages for different events\n",
   "  -pausedim        <1|0>         Enable emulation dimming in pause mode\n\n",
   "  -bezel.show        <1|0>       Show bezel around emulation window\n",
   "  -bezel.windowed    <1|0>       Show bezel in windowed modes\n",
   "  -bezel.win.auto    <1|0>       Automatically set bezel window position\n",
   "  -bezel.win.left    <0-40>      Set left bezel window position [%]\n",
   "  -bezel.win.right   <0-40>      Set right bezel window position [%]\n",
   "  -bezel.win.top     <0-40>      Set top bezel window position [%]\n",
   "  -bezel.win.bottom  <0-40>      Set bottom bezel window position [%]\n\n",
#ifdef SOUND_SUPPORT
   "  -audio.enabled            <1|0>      Enable audio\n",
   "  -audio.volume             <0-100>    Volume\n",
   "  -audio.device             <number>   ID of the audio device (0 = default)\n",
   "  -audio.preset             <1-5>      Audio preset (or 1 for custom)\n",
   "  -audio.sample_rate        <number>   Output sample rate (44100|48000|96000)\n",
   "  -audio.fragment_size      <number>   Fragment size (128|256|512|1024|\n",
   "                                        2048|4096)\n",
   "  -audio.resampling_quality <1-3>      Resampling quality\n",
   "  -audio.headroom           <0-20>     Additional half-frames to prebuffer\n",
   "  -audio.buffer_size        <0-20>     Max. number of additional half-\n",
   "                                        frames to buffer\n",
   "  -audio.stereo             <1|0>      Enable stereo mode for all ROMs\n\n",
#endif
   "  -tia.zoom        <zoom>       Use the specified zoom level (windowed mode)\n",
   "                                 for TIA image\n",
   "  -tia.vsizeadjust <-5..5>      Adjust the vertical display size [percent]\n",
   "  -tia.inter       <1|0>        Enable interpolated (smooth) scaling for TIA\n",
   "                                 image\n",
   "  -tia.fs_stretch  <1|0>        Stretch TIA image to fill fullscreen mode\n",
   "  -tia.fs_refresh  <1|0>        Try to adapt display refresh rate to game's FPS\n",
   "  -tia.fs_overscan <0-10>       Add overscan to TIA image in fullscreen mode\n",
   "  -tia.dbgcolors   <string>     Debug colors to use for each object (see manual\n",
   "                                 for description)\n",
   "  -tia.correct_aspect <1|0>     Enable aspect ratio correct scaling\n\n",
   "  -tv.filter    <0-5>           Set TV effects off (0) or to specified mode\n",
   "                                 (1-5)\n",
   "  -tv.phosphor  <byrom|always|> When to use phosphor mode\n",
   "                 autoon|auto\n",
   "  -tv.phosblend <0-100>         Set default blend level in phosphor mode\n",
   "  -tv.scanlines <0-100>         Set scanline intensity to percentage\n",
   "                                 (0 disables completely)\n",
   "  -tv.scanmask  <standard|      Use the specified scanline mask\n",
   "                 thin|pixel|\n",
   "                 mame>\n",
   "  -tv.sharpness   <-1.0 - 1.0>  Set TV effects custom sharpness\n",
   "  -tv.resolution  <-1.0 - 1.0>  Set TV effects custom resolution\n",
   "  -tv.artifacts   <-1.0 - 1.0>  Set TV effects custom artifacts\n",
   "  -tv.fringing    <-1.0 - 1.0>  Set TV effects custom fringing\n",
   "  -tv.bleed       <-1.0 - 1.0>  Set TV effects custom bleed\n\n",
   "  -cheat        <code>         Use the specified cheatcode (see manual for\n",
   "                                description)\n",
   "  -loglevel     <0|1|2>        Set level of logging during application run\n\n",
   "  -logtoconsole <1|0>          Log output to console/commandline\n",
   "  -joydeadzone  <0-29>         Sets digital 'dead zone' area for analog joysticks\n",
   "  -joyallow4    <1|0>          Allow all 4 directions on a joystick to be\n",
   "                                pressed simultaneously\n",
   "  -usemouse     <always|\n",
   "                 analog|\n",
   "                 never>        Use mouse as a controller as specified by ROM\n",
   "                                properties in given mode(see manual)\n",
   "  -grabmouse      <1|0>        Locks the mouse cursor in the TIA window\n",
   "  -cursor         <0,1,2,3>    Set cursor state in UI/emulation modes\n",
   "  -adeadzone      <0-29>       Sets analog 'dead zone' area for analog joysticks\n",
   "  -plinear        <25-100>     Sets paddle linearity\n",
   "  -dejitter.base  <0-10>       Strength of analog paddle value averaging\n",
   "  -dejitter.diff  <0-10>       Strength of analog paddle reaction to fast movements\n",
   "  -psense         <0-30>       Sensitivity of analog paddle movement\n",
   "  -dsense         <1-20>       Sensitivity of digital emulated paddle movement\n",
   "  -msense         <1-20>       Sensitivity of mouse emulated paddle movement\n",
   "  -tsense         <1-20>       Sensitivity of mouse emulated trackball movement\n",
   "  -dcsense        <1-20>       Sensitivity of digital emulated driving controller\n",
   "                                movement\n",
   "  -autofire     <1|0>          Enable fire button autofire\n",
   "  -autofirerate <0-30>         Set fire button's autofire rate (0 means off)\n",
   "  -saport       <lr|rl>        How to assign virtual ports to multiple\n",
   "                                Stelladaptor/2600-daptors\n",
   "  -modcombo     <1|0>          Enable modifier key combos\n",
   "                                (Control-Q for quit may not work when disabled!)\n",
   "  -fastscbios   <1|0>          Disable Supercharger BIOS progress loading bars\n",
   "  -threads      <1|0>          Whether to using multi-threading during\n",
   "                                emulation\n",
   "  -snapsavedir  <path>         The directory to save snapshot files to\n",
   "  -snaploaddir  <path>         The directory to load snapshot files from\n",
   "  -snapname     <int|rom>      Name snapshots according to internal database or\n",
   "                                ROM\n",
   "  -sssingle     <1|0>          Generate single snapshot instead of many\n",
   "  -ss1x         <1|0>          Generate TIA snapshot in 1x mode (ignore\n",
   "                                scaling/effects)\n",
   "  -ssinterval   <number>       Number of seconds between snapshots in\n",
   "                                continuous snapshot mode\n\n",
   "  -saveonexit   <none|current| Automatically save state(s) when exiting\n",
   "                 all>           emulation\n",
   "  -autoslot     <0|1>          Automatically change to next save slot when\n",
   "                                state saving\n\n",
   "  -rominfo      <rom>          Display detailed information for the given ROM\n",
   "  -listrominfo                 Display contents of stella.pro, one line per ROM\n",
   "                                entry\n\n",
   "  -exitlauncher <0|1>          On exiting a ROM, go back to the ROM launcher\n",
   "  -launcherpos  <XxY>          Sets the window position in windowed launcher\n",
   "                                mode\n",
   "  -launcherdisplay <number>    Sets the display for the ROM launcher\n",
   "  -launcherres  <WxH>          The resolution to use in ROM launcher mode\n",
   "  -launcherfont <small|        Use the specified font in the ROM launcher\n",
   "                 low_medium|\n",
   "                 medium|large|\n",
   "                 large12|large14|\n",
   "                 large16>\n",
   "  -romviewer    <float>        Show ROM info viewer at given zoom level in ROM\n",
   "                                launcher (use 0 for off)\n",
   "  -launchersubdirs    <0|1>    Show files from subdirectories too\n",
   "  -launcherextensions <0|1>    Display file extensions in launcher\n",
   "  -launcherbuttons    <0|1>    Display bottom buttons in launcher\n",
   "  -favorites          <0|1>    Enable virtual favorite directories in launcher\n",
   "  -altsorting         <0|1>    Alternative sorting in virtual folders\n",
   "  -maxrecentroms      <number> Number of ROMs tracked in 'Recently played'\n",
   "  -romdir             <dir>    Set the path where the ROM launcher will start\n",
   "  -followlauncher     <0|1>    Default ROM path follows launcher navigation\n",
   "  -userdir            <dir>    Set the path to save user files to\n",
   "  -saveuserdir        <0|1>    Update user path when navigating in browser\n",
   "  -bezel.dir          <dir>    Set the path to load bezels from\n",
   "  -lastrom            <name>   Last played ROM, automatically selected in\n",
   "                                launcher\n",
   "  -romloadcount <number>       Number of ROM to load next from multicard\n",
   "  -uipalette    <standard|     Set GUI theme\n",
   "                 classic|\n",
   "                 light|dark>\n",
   "  -uipalette2   <standard|     Set alternative GUI theme\n",
   "                 classic|\n",
   "                 light|dark>\n",
   "  -altuipalette <0|1>          Enable alternative GUI theme\n",
   "  -hidpi        <0|1>          Enable HiDPI mode\n",
   "  -dialogfont   <small|        Use the specified font in the dialogs\n",
   "                 low_medium|\n",
   "                 medium|large|\n",
   "                 large12|large14|\n",
   "                 large16>\n",
   "  -dialogpos    <0..4>         Display all dialogs at given positions\n",
   "  -confirmexit  <0|1>          Display a confirm dialog when exiting emulation\n",
   "  -autopause    <0|1>          Pause/continue emulation when focus is lost/gained\n",
   "  -listdelay    <delay>        Time to wait between keypresses in list widgets\n",
   "                                (300-1000)\n",
   "  -mwheel       <lines>        Number of lines the mouse wheel will scroll in\n",
   "                                UI\n",
   "  -mdouble      <speed>        Mouse double click speed in UI\n",
   "  -ctrldelay    <delay>        Delay before controller input is repeated in UI\n",
   "  -ctrlrate     <rate>         Rate per second of repeated controller input in\n",
   "                                UI\n",
   "  -basic_settings <0|1>        Display only a basic settings dialog\n",
   "  -avoxport     <name>         The name of the serial port where an AtariVox is\n",
   "                                connected\n",
   "  -holdreset                   Start the emulator with the Game Reset switch\n",
   "                                held down\n",
   "  -holdselect                  Start the emulator with the Game Select switch\n",
   "                                held down\n",
   "  -holdjoy0     <U,D,L,R,F>    Start the emulator with the left joystick\n",
   "                                direction/fire button held down\n",
   "  -holdjoy1     <U,D,L,R,F>    Start the emulator with the right joystick\n",
   "                                direction/fire button held down\n",
   "  -maxres       <WxH>          Used by developers to force the maximum size of\n",
   "                                the application window\n",
   "  -basedir  <path>             Override the base directory for all config files\n",
   "  -baseinappdir                Override the base directory for all config files\n",
   "                                by attempting to use the application directory\n",
   "  -plusroms.nick <nick>        Define a nickname for the PlusROMs backends.\n",
   "  -plusroms.id   <id>          Define a temporary ID for the PlusROMs backends.\n",
   "  -filterbstypes <0|1>         Filter bankswitch type list by ROM size.\n",
   "  -help                        Show the text you're now reading\n",
#ifdef DEBUGGER_SUPPORT
   "\n The following options are meant for developers\n",
   " Arguments are more fully explained in the manual\n\n",
   "   -dis.resolve   <1|0>        Attempt to resolve code sections in disassembler\n",
   "   -dis.gfxformat <2|16>       Set base to use for displaying (P)GFX sections\n",
   "                                in disassembler\n",
   "   -dis.showaddr  <1|0>        Show opcode addresses in disassembler\n",
   "   -dis.relocate  <1|0>        Relocate calls out of address range in\n",
   "                                disassembler\n\n",
   "   -dbg.pos       <XxY>          Sets the window position in windowed debugger mode\n",
   "   -dbg.display   <number>       Sets the display for the debugger\n",
   "   -dbg.res       <WxH>          The resolution to use in debugger mode\n",
   "   -dbg.fontsize  <small|medium| Font size to use in debugger window\n",
   "                  large>\n",
   "   -dbg.fontstyle <0-3>          Font style to use in debugger window (bold vs.\n",
   "                                  normal)\n",
   "   -dbg.ghostreadstrap <1|0>     Debugger traps on 'ghost' reads\n",
   "   -dbg.uhex      <0|1>          Lower-/uppercase HEX display\n",
   "   -dbg.logbreaks <0|1>          Log breaks and traps and continue emulation\n",
   "   -dbg.logtrace  <0|1>          Log emulation\n",
   "   -dbg.autosave  <0|1>          Automatically save breaks, traps etc.\n",
   "   -break         <address>      Set a breakpoint at 'address'\n",
   "   -debug                        Start in debugger mode\n\n",
   "   -bs          <arg>          Sets the 'Cartridge.Type' (bankswitch) property\n",
   "   -type        <arg>          Same as using -bs\n",
   "   -startbank   <bank>         Sets the ROM's startup bank\n",
   "   -channels    <arg>          Sets the 'Cartridge.Sound' property\n",
   "   -ld          <arg>          Sets the 'Console.LeftDifficulty' property\n",
   "   -rd          <arg>          Sets the 'Console.RightDifficulty' property\n",
   "   -tv          <arg>          Sets the 'Console.TelevisionType' property\n",
   "   -sp          <arg>          Sets the 'Console.SwapPorts' property\n",
   "   -lc          <arg>          Sets the 'Controller.Left' property\n",
   "   -rc          <arg>          Sets the 'Controller.Right' property\n",
   "   -bc          <arg>          Same as using both -lc and -rc\n",
   "   -cp          <arg>          Sets the 'Controller.SwapPaddles' property\n",
   "   -pxcenter    <arg>          Sets the 'Controller.PaddlesXCenter' property\n",
   "   -pycenter    <arg>          Sets the 'Controller.PaddlesYCenter' property\n",
   "   -format      <arg>          Sets the 'Display.Format' property\n",
   "   -vcenter     <arg>          Sets the 'Display.vcenter' property\n",
   "   -pp          <arg>          Sets the 'Display.Phosphor' property\n",
   "   -ppblend     <arg>          Sets the 'Display.PPBlend' property\n",
   "   -bezelname   <arg>          Sets the 'Bezel.Name' property\n\n",
#endif
   " Various development related parameters for player settings mode\n\n",
   "  -dev.settings     <1|0>          Select developer (1) or player (0) settings\n",
   "                                    mode\n\n",
   "  -plr.stats        <1|0>          Overlay console info during emulation\n",
   "  -plr.detectedinfo <1|0>          Enable initial detected settings info\n",
   "  -plr.console      <2600|7800>    Select console for B/W and Pause key\n",
   "                                    handling and RAM initialization\n",
   "  -plr.bankrandom   <1|0>          Randomize the startup bank on reset\n",
   "  -plr.ramrandom    <1|0>          Randomize the contents of RAM on reset\n",
   "  -plr.tiarandom    <1|0>          Randomize the TIA registers on reset\n",
   "  -plr.ramrandom    <1|0>          Randomize the contents of RAM on reset\n",
   "  -plr.debugcolors  <1|0>          Enable debug colors\n",
   "  -plr.colorloss    <1|0>          Enable PAL color-loss effect\n",
   "  -plr.tv.jitter    <1|0>          Enable TV jitter effect\n",
   "  -plr.tv.jitter_sense <1-10>      Set TV jitter effect sensitivity\n",
   "  -plr.tv.jitter_recovery <1-20>   Set recovery time for TV jitter effect\n",
   "  -plr.extaccess    <1|0>          Enable messages for external access\n\n",
   " The same parameters but for developer settings mode\n",
   "  -dev.stats        <1|0>          Overlay console info during emulation\n",
   "  -dev.detectedinfo <1|0>          Enable initial detected settings info\n",
   "  -dev.console      <2600|7800>    Select console for B/W and Pause key\n",
   "                                    handling and RAM initialization\n",
   "  -dev.bankrandom   <1|0>          Randomize the startup bank on reset\n",
   "  -dev.ramrandom    <1|0>          Randomize the contents of RAM on reset\n",
   "  -dev.cpurandom    <1|0>          Randomize the contents of CPU registers on\n",
   "                                    reset\n",
   "  -dev.tiarandom    <1|0>          Randomize the TIA registers on reset\n",
   "  -dev.debugcolors  <1|0>          Enable debug colors\n",
   "  -dev.colorloss    <1|0>          Enable PAL color-loss effect\n",
   "  -dev.tv.jitter    <1|0>          Enable TV jitter effect\n",
   "  -dev.tv.jitter_sense <1-10>      Set TV jitter effect sensitivity\n",
   "  -dev.tv.jitter_recovery <1-20>   Set recovery time for TV jitter effect\n",
   "  -dev.hsrandom     <1|0>          Randomize the hotspot peek values\n",
   "  -dev.tiadriven    <1|0>          Drive unqused TIA pins randomly on a\n",
   "                                    read/peek\n",
#ifdef DEBUGGER_SUPPORT
   "  -dev.rwportbreak       <1|0>     Debugger breaks on reads from write ports\n",
   "  -dev.wrportbreak       <1|0>     Debugger breaks on writes to read ports\n",
#endif
   "  -dev.thumb.trapfatal   <1|0>     Determines whether errors in ARM emulation\n",
   "                                    throw an exception\n",
#ifdef DEBUGGER_SUPPORT
   "  -dev.thumb.inccycles   <1|0>     Determines whether ARM emulation cycles\n",
   "                                    increase system cycles\n",
   "  -dev.thumb.cyclefactor <float>   Sets the ARM cycles correction multiplier\n",
   "  -dev.thumb.chiptype    <0|1>     Selects the ARM chip type\n",
   "  -dev.thumb.mammode     <0-3>     Selects the LPC's MAM mode\n",
#endif
   "  -dev.extaccess         <1|0>     Enable messages for external access\n",
   "  -dev.tia.type <standard|custom|  Selects a TIA type\n",
   "                 koolaidman|\n",
   "                 cosmicark|pesco|\n",
   "                 quickstep|matchie|\n",
   "                 indy500|heman|>\n",
   "  -dev.tia.plinvphase    <1|0>      Enable inverted HMOVE clock phase for players\n",
   "  -dev.tia.msinvphase    <1|0>      Enable inverted HMOVE clock phase for\n",
   "                                    missiles\n",
   "  -dev.tia.blinvphase    <1|0>      Enable inverted HMOVE clock phase for ball\n",
   "  -dev.tia.delaypfbits   <1|0>      Enable extra delay cycle for PF bits access\n",
   "  -dev.tia.delaypfcolor  <1|0>      Enable extra delay cycle for PF color\n",
   "  -dev.tia.pfscoreglitch <1|0>      Enable PF score mode color glitch\n",
   "  -dev.tia.delaybkcolor  <1|0>      Enable extra delay cycle for background color\n",
   "  -dev.tia.delayplswap   <1|0>      Enable extra delay cycle for VDELP0/1 swap\n",
   "  -dev.tia.delayblswap   <1|0>      Enable extra delay cycle for VDELBL swap\n\n"
};

/* On a terminal, stop whenever it is full. */
void settings_usage(void)
{
   unsigned i;
#if defined(BSPF_UNIX) || defined(BSPF_MACOS)
   int row    = 0;
   int height = 0;
   struct winsize size;

   if (isatty(STDOUT_FILENO) && ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0)
      height = size.ws_row;
#endif

   for (i = 0; i < sizeof(text) / sizeof(text[0]); i++)
   {
      const char *c;

      for (c = text[i]; *c; c++)
      {
         putchar(*c);
#if defined(BSPF_UNIX) || defined(BSPF_MACOS)
         if (*c == '\n' && height > 2 && ++row == height - 2)
         {
            row = 0;
            fputs("Press \"Enter\"", stdout);
            fflush(stdout);
            getchar();
            putchar('\n');
         }
#endif
      }
   }
   fflush(stdout);
}
