MODULE := src/emucore

MODULE_OBJS := \
	src/emucore/AtariVox.o \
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
	src/emucore/Booster.o \
	src/emucore/Cart.o \
	src/emucore/CartCreator.o \
	src/emucore/controller_type.o \
	src/emucore/CartEnhanced.o \
	src/emucore/CartView.o \
	src/emucore/CompuMate.o \
	src/emucore/Console.o \
	src/emucore/Control.o \
	src/emucore/rom_detect.o \
	src/emucore/Driving.o \
	src/emucore/EventHandler.o \
	src/emucore/EmulationTiming.o \
	src/emucore/EmulationWorker.o \
	src/emucore/FrameBuffer.o \
	src/emucore/FBSurface.o \
	src/emucore/FSNode.o \
	src/emucore/Genesis.o \
	src/emucore/GlobalKeyHandler.o \
	src/emucore/Joy2BPlus.o \
	src/emucore/Joystick.o \
	src/emucore/Keyboard.o \
	src/emucore/KidVid.o \
	src/emucore/Lightgun.o \
	src/emucore/MindLink.o \
	src/emucore/M6502View.o \
	src/emucore/m6502.o \
	src/emucore/m6532.o \
	src/emucore/system.o \
	src/emucore/M6532View.o \
	src/emucore/MT24LC256.o \
	src/emucore/md5_text.o \
	src/emucore/OSystem.o \
	src/emucore/OSystemStandalone.o \
	src/emucore/Paddles.o \
	src/emucore/plus_rom.o \
	src/emucore/PointingDevice.o \
	src/emucore/ProfilingRunner.o \
	src/emucore/Props.o \
	src/emucore/PropsSet.o \
	src/emucore/QuadTari.o \
	src/emucore/SaveKey.o \
	src/emucore/serializer.o \
	src/emucore/Settings.o \
	src/emucore/Switches.o \
	src/emucore/SystemView.o \
	src/emucore/TIASurface.o \
	src/emucore/thumbulator.o

MODULE_DIRS += \
	src/emucore

# Include common rules
include $(srcdir)/common.rules
