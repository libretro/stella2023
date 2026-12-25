MODULE := src/emucore/tia/frame-manager

MODULE_OBJS := \
	src/emucore/tia/frame-manager/frame_manager.o

MODULE_DIRS += \
	src/emucore/tia/frame-manager

# Include common rules
include $(srcdir)/common.rules
