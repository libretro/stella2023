MODULE := src/cheat

MODULE_OBJS := \
	src/cheat/cheats.o \
	src/cheat/CheatCodeDialog.o

MODULE_DIRS += \
	src/cheat

# Include common rules 
include $(srcdir)/common.rules
