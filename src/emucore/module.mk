MODULE := src/emucore

MODULE_OBJS := \
	src/emucore/bankswitch.o \
	src/emucore/cart_4a50.o \
	src/emucore/cart_ar.o \
	src/emucore/cart_arm.o \
	src/emucore/cart_bus.o \
	src/emucore/cart_cdf.o \
	src/emucore/cart_cm.o \
	src/emucore/cart_cty.o \
	src/emucore/cart_dpcp.o \
	src/emucore/cart_e7.o \
	src/emucore/cart_enhanced.o \
	src/emucore/cart_mvc.o \
	src/emucore/cartridge.o \
	src/emucore/Cart.o \
	src/emucore/controller.o \
	src/emucore/controller_type.o \
	src/emucore/ctrl_driving.o \
	src/emucore/ctrl_joystick.o \
	src/emucore/ctrl_keyboard.o \
	src/emucore/ctrl_kidvid.o \
	src/emucore/ctrl_lightgun.o \
	src/emucore/ctrl_paddles.o \
	src/emucore/ctrl_pointing.o \
	src/emucore/ctrl_quadtari.o \
	src/emucore/ctrl_savekey.o \
	src/emucore/def_props.o \
	src/emucore/eeprom.o \
	src/emucore/console.o \
	src/emucore/ConsoleHost.o \
	src/emucore/Control.o \
	src/emucore/rom_detect.o \
	src/emucore/EventHandler.o \
	src/emucore/cart_create.o \
	src/emucore/emulation_timing.o \
	src/emucore/emulation_worker.o \
	src/emucore/FrameBuffer.o \
	src/emucore/FBSurface.o \
	src/emucore/FSNode.o \
	src/emucore/GlobalKeyHandler.o \
	src/emucore/machine.o \
	src/emucore/m6502.o \
	src/emucore/m6532.o \
	src/emucore/switches.o \
	src/emucore/system.o \
	src/emucore/md5_text.o \
	src/emucore/OSystem.o \
	src/emucore/OSystemStandalone.o \
	src/emucore/plus_rom.o \
	src/emucore/ProfilingRunner.o \
	src/emucore/properties.o \
	src/emucore/PropsSet.o \
	src/emucore/serializer.o \
	src/emucore/settings.o \
	src/emucore/settings_usage.o \
	src/emucore/TIASurface.o \
	src/emucore/thumbulator.o

MODULE_DIRS += \
	src/emucore

# Include common rules
include $(srcdir)/common.rules
