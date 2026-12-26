MODULE := src/os/unix

MODULE_OBJS := \
	src/os/unix/fs_unix.o \
	src/os/unix/serial_port_unix.o

MODULE_DIRS += \
	src/os/unix

# Include common rules
include $(srcdir)/common.rules
