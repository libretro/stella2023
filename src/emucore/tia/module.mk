MODULE := src/emucore/tia

MODULE_OBJS := \
	src/emucore/tia/TIAView.o \
	src/emucore/tia/tia.o \
	src/emucore/tia/delay_queue.o \
	src/emucore/tia/draw_counter_decodes.o \
	src/emucore/tia/tia_audio.o \
	src/emucore/tia/tia_input.o

MODULE_DIRS += \
	src/emucore/tia

# Include common rules
include $(srcdir)/common.rules
