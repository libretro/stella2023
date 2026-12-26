MODULE := src/common

MODULE_OBJS := \
	src/common/audio_queue.o \
	src/common/audio_settings.o \
	src/common/Base.o \
	src/common/bezel.o \
	src/common/display.o \
	src/common/DevSettingsHandler.o \
	src/common/adjustments.o \
	src/common/event_actions.o \
	src/common/event_handler.o \
	src/common/event_source_sdl.o \
	src/common/fps_meter.o \
	src/common/combo_map.o \
	src/common/file_lend.o \
	src/common/FSNodeZIP.o \
	src/common/HighScoresManager.o \
	src/common/image_text.o \
	src/common/input_map.o \
	src/common/input_names.o \
	src/common/input_tuning.o \
	src/common/joystick_input.o \
	src/common/JPGLibrary.o \
	src/common/json_text.o \
	src/common/keyboard_input.o \
	src/common/logger.o \
	src/common/main.o \
	src/common/mouse_control.o \
	src/common/palette.o \
	src/common/phosphor.o \
	src/common/picture.o \
	src/common/PNGLibrary.o \
	src/common/resampler.o \
	src/common/rewind.o \
	src/common/sound_sdl.o \
	src/common/state_manager.o \
	src/common/stella_db.o \
	src/common/surface.o \
	src/common/tia_view.o \
	src/common/ui_palette.o \
	src/common/video_sdl.o \
	src/common/ZipHandler.o

MODULE_DIRS += \
	src/common

# Include common rules
include $(srcdir)/common.rules
