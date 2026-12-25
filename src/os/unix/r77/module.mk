MODULE := src/os/unix/r77

MODULE_OBJS := \
	src/os/unix/r77/OSystemR77.o \
	src/os/unix/r77/settings_r77.o

MODULE_DIRS += \
	src/os/unix/r77

# Include common rules
include $(srcdir)/common.rules
