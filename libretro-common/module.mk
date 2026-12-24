MODULE := libretro-common

MODULE_OBJS := \
	libretro-common/queues/retro_spsc.o \
	libretro-common/rthreads/rthreads.o \
	libretro-common/rthreads/retro_eventcount.o \
	libretro-common/rthreads/tpool.o

MODULE_DIRS += \
	libretro-common/queues \
	libretro-common/rthreads

# Include common rules
include $(srcdir)/common.rules
