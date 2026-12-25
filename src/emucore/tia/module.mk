MODULE := src/emucore/tia

MODULE_OBJS := \
	src/emucore/tia/TIA.o \
	src/emucore/tia/Playfield.o \
	src/emucore/tia/Missile.o \
	src/emucore/tia/Player.o \
	src/emucore/tia/Ball.o \
	src/emucore/tia/Background.o \
	src/emucore/tia/delay_queue.o \
	src/emucore/tia/draw_counter_decodes.o \
	src/emucore/tia/tia_audio.o \
	src/emucore/tia/tia_input.o

MODULE_DIRS += \
	src/emucore/tia

# Include common rules
include $(srcdir)/common.rules
