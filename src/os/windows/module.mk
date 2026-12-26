MODULE := src/os/windows

MODULE_OBJS := \
	src/os/windows/fs_windows.o \
	src/os/windows/serial_port_windows.o \
	src/os/windows/stella_icon.o

MODULE_DIRS += \
	src/os/windows

# Include common rules
include $(srcdir)/common.rules
