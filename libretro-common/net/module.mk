MODULE := libretro-common/net

MODULE_OBJS := \
	libretro-common/net/net_http.o \
	libretro-common/net/net_compat.o \
	libretro-common/net/net_socket.o \
	libretro-common/string/stdstring.o \
	libretro-common/encodings/encoding_base64.o \
	libretro-common/encodings/encoding_utf.o \
	libretro-common/features/features_cpu.o \
	libretro-common/compat/compat_strl.o \
	libretro-common/time/rtime.o

MODULE_DIRS += \
	libretro-common/net \
	libretro-common/string \
	libretro-common/encodings \
	libretro-common/features \
	libretro-common/compat \
	libretro-common/time

# Include common rules
include $(srcdir)/common.rules
