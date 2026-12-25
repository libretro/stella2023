MODULE := libretro-common

MODULE_OBJS := \
	libretro-common/compat/compat_strl.o \
	libretro-common/encodings/encoding_utf.o \
	libretro-common/features/features_cpu.o \
	libretro-common/formats/json/rjson.o \
	libretro-common/queues/retro_spsc.o \
	libretro-common/rthreads/rthreads.o \
	libretro-common/rthreads/retro_eventcount.o \
	libretro-common/rthreads/tpool.o \
	libretro-common/string/rstrtod.o \
	libretro-common/string/stdstring.o \
	libretro-common/time/rtime.o \
	libretro-common/utils/md5.o

MODULE_DIRS += \
	libretro-common/compat \
	libretro-common/encodings \
	libretro-common/features \
	libretro-common/formats/json \
	libretro-common/queues \
	libretro-common/rthreads \
	libretro-common/string \
	libretro-common/time

# Include common rules
include $(srcdir)/common.rules
