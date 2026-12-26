MODULE := src/common

MODULE_OBJS := \
	src/common/app.o \
	src/common/app_host.o \
	src/common/audio_queue.o \
	src/common/audio_settings.o \
	src/common/bezel.o \
	src/common/display.o \
	src/common/dev_settings.o \
	src/common/adjustments.o \
	src/common/event_actions.o \
	src/common/event_handler.o \
	src/common/event_source_sdl.o \
	src/common/fps_meter.o \
	src/common/fs_node.o \
	src/common/high_scores.o \
	src/common/image_file.o \
	src/common/combo_map.o \
	src/common/file_lend.o \
	src/common/image_text.o \
	src/common/input_map.o \
	src/common/input_names.o \
	src/common/input_tuning.o \
	src/common/joystick_input.o \
	src/common/json_text.o \
	src/common/keyboard_input.o \
	src/common/logger.o \
	src/common/main.o \
	src/common/mouse_control.o \
	src/common/palette.o \
	src/common/platform_sdl.o \
	src/common/profiling.o \
	src/common/phosphor.o \
	src/common/picture.o \
	src/common/resampler.o \
	src/common/rewind.o \
	src/common/rom_file.o \
	src/common/snapshot.o \
	src/common/sound_sdl.o \
	src/common/state_manager.o \
	src/common/stella_db.o \
	src/common/surface.o \
	src/common/tia_view.o \
	src/common/ui_palette.o \
	src/common/video_sdl.o

MODULE_DIRS += \
	src/common

# Include common rules
include $(srcdir)/common.rules
