MODULE := libretro-common/net

MODULE_OBJS := \
	libretro-common/net/net_http.o \
	libretro-common/net/net_compat.o \
	libretro-common/net/net_socket.o \
	libretro-common/encodings/encoding_base64.o

MODULE_DIRS += \
	libretro-common/net

# Include common rules
include $(srcdir)/common.rules
