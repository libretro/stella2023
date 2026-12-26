MODULE := src/common

MODULE_OBJS := \
	src/common/audio_queue.o \
	src/common/audio_settings.o \
	src/common/Base.o \
        src/common/Bezel.o \
	src/common/DevSettingsHandler.o \
	src/common/EventHandlerSDL2.o \
	src/common/FBBackendSDL2.o \
	src/common/FBSurfaceSDL2.o \
	src/common/FpsMeter.o \
	src/common/file_lend.o \
	src/common/FSNodeZIP.o \
	src/common/HighScoresManager.o \
	src/common/JoyMap.o \
	src/common/image_text.o \
	src/common/JPGLibrary.o \
	src/common/json_text.o \
	src/common/KeyMap.o \
	src/common/logger.o \
	src/common/main.o \
	src/common/mouse_control.o \
	src/common/palette.o \
	src/common/PaletteHandler.o \
	src/common/phosphor.o \
	src/common/picture.o \
	src/common/PhysicalJoystick.o \
	src/common/PJoystickHandler.o \
	src/common/PKeyboardHandler.o \
	src/common/PNGLibrary.o \
	src/common/RewindManager.o \
	src/common/SoundSDL2.o \
	src/common/StateManager.o \
	src/common/stella_db.o \
	src/common/ThreadDebugging.o \
	src/common/VideoModeHandler.o \
	src/common/ZipHandler.o \
	src/common/sdl_blitter/BilinearBlitter.o \
	src/common/sdl_blitter/QisBlitter.o \
	src/common/sdl_blitter/BlitterFactory.o

MODULE_DIRS += \
	src/common

# Include common rules
include $(srcdir)/common.rules
