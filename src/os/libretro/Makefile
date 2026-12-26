DEBUG := 0
SILENT := 0
HAVE_EXCEPTIONS = 1
HAVE_STRINGS_H = 1

LTO ?=
SPACE :=
SPACE := $(SPACE) $(SPACE)
BACKSLASH :=
BACKSLASH := \$(BACKSLASH)
filter_out1 = $(filter-out $(firstword $1),$1)
filter_out2 = $(call filter_out1,$(call filter_out1,$1))

ifeq ($(platform),)
   platform = unix
   ifeq ($(shell uname -s),)
      platform = win
   else ifneq ($(findstring MINGW,$(shell uname -s)),)
      platform = win
   else ifneq ($(findstring Darwin,$(shell uname -s)),)
      platform = osx
      arch = intel
      ifeq ($(shell uname -p),powerpc)
         arch = ppc
      endif
      ifeq ($(shell uname -p),arm)
         arch = arm
      endif
   else ifneq ($(findstring win,$(shell uname -s)),)
      platform = win
   endif
else ifneq (,$(findstring armv,$(platform)))
   ifeq (,$(findstring classic_,$(platform)))
      override platform += unix
   endif
else ifneq (,$(findstring rpi,$(platform)))
   override platform += unix
endif

ifneq ($(platform), osx)
   ifeq ($(findstring Haiku,$(shell uname -a)),)
      PTHREAD_FLAGS = -lpthread
   endif
endif

TARGET_NAME = stella2023

ifeq (,$(findstring msvc,$(platform)))
   CXXFLAGS += -std=c++17 -fno-rtti
   LIBS := -lm
else
   LIBS :=
endif

GIT_VERSION := " $(shell git rev-parse --short HEAD || echo unknown)"
ifneq ($(GIT_VERSION)," unknown")
   CXXFLAGS += -DGIT_VERSION=\"$(GIT_VERSION)\"
endif

GET_STATIC_ARG=$(if $(filter $(shell $(CXX) -print-file-name=$1.a),$1.a),,-static-$1)
# Unix
ifneq (,$(findstring unix,$(platform)))
   CXXFLAGS += $(LTO)
   LDFLAGS += $(LTO) $(PTHREAD_FLAGS) $(call GET_STATIC_ARG,libgcc) $(call GET_STATIC_ARG,libstdc++)
   TARGET := $(TARGET_NAME)_libretro.so
   fpic := -fPIC
   ifneq ($(findstring SunOS,$(shell uname -a)),)
      CXX = g++
      SHARED := -shared -z defs
   else
      SHARED := -shared -Wl,--version-script=link.T -Wl,-z,defs
   endif

   # ARM
   ifneq (,$(findstring armv,$(platform)))
      CXXFLAGS += -DARM
   # Raspberry Pi
   else ifneq (,$(findstring rpi,$(platform)))
      CXXFLAGS += -DARM
   endif

# OS X
else ifeq ($(platform), osx)
   CXXFLAGS += $(LTO) -stdlib=libc++
   LDFLAGS += $(LTO) $(PTHREAD_FLAGS) -stdlib=libc++
   TARGET := $(TARGET_NAME)_libretro.dylib
   fpic := -fPIC
   SHARED := -dynamiclib
   MINVERSION :=
   arch = intel
   ifeq ($(shell uname -p),powerpc)
      arch = ppc
   endif
   ifeq ($(arch),ppc)
      CXXFLAGS += -DBLARGG_BIG_ENDIAN=1 -D__ppc__
   endif
   OSXVER = $(shell sw_vers -productVersion | cut -d. -f 2)
   OSX_GT_MOJAVE = $(shell (( $(OSXVER) >= 14)) && echo "YES")
   ifneq ($(OSX_GT_MOJAVE),YES)
      #this breaks compiling on Mac OS Mojave
      MINVERSION = -mmacosx-version-min=10.7
   endif
   fpic += $(MINVERSION)

   ifeq ($(CROSS_COMPILE),1)
		TARGET_RULE   = -target $(LIBRETRO_APPLE_PLATFORM) -isysroot $(LIBRETRO_APPLE_ISYSROOT)
		CFLAGS   += $(TARGET_RULE)
		CPPFLAGS += $(TARGET_RULE)
		CXXFLAGS += $(TARGET_RULE)
		LDFLAGS  += $(TARGET_RULE)
   endif

   CFLAGS    += $(ARCHFLAGS)
   CXXFLAGS  += $(ARCHFLAGS)
   LDFLAGS   += $(ARCHFLAGS)

# iOS
else ifneq (,$(findstring ios,$(platform)))
   CXXFLAGS += $(LTO) -stdlib=libc++
   LDFLAGS += $(LTO) $(PTHREAD_FLAGS) -stdlib=libc++
   TARGET := $(TARGET_NAME)_libretro_ios.dylib
   fpic := -fPIC
   SHARED := -dynamiclib
   MINVERSION :=
   ifeq ($(IOSSDK),)
      IOSSDK := $(shell xcodebuild -version -sdk iphoneos Path)
   endif
   ifeq ($(platform),ios-arm64)
      CC  = cc -arch arm64 -isysroot $(IOSSDK)
      CXX = c++ -arch arm64 -isysroot $(IOSSDK)
   else
      CC  = cc -arch armv7 -isysroot $(IOSSDK)
      CXX = c++ -arch armv7 -isysroot $(IOSSDK)
   endif
   CXXFLAGS += -DIOS -DARM -fno-aligned-allocation
   ifeq ($(platform),$(filter $(platform),ios9 ios-arm64))
      MINVERSION = -miphoneos-version-min=8.0
   else
      MINVERSION = -miphoneos-version-min=5.0
   endif
   CFLAGS += $(MINVERSION)
   CXXFLAGS += $(MINVERSION)
   SHARED += $(MINVERSION)

# tvOS
else ifeq ($(platform), tvos-arm64)
   CXXFLAGS += $(LTO) $(PTHREAD_FLAGS) -stdlib=libc++
   LDFLAGS += $(LTO) $(PTHREAD_FLAGS) -stdlib=libc++
   TARGET := $(TARGET_NAME)_libretro_tvos.dylib
   fpic := -fPIC
   SHARED := -dynamiclib
   ifeq ($(IOSSDK),)
      IOSSDK := $(shell xcodebuild -version -sdk appletvos Path)
   endif
   CXXFLAGS += -DIOS
   CXXFLAGS += -DARM

   CC  = cc -arch arm64 -isysroot $(IOSSDK)
   CXX = c++ -arch arm64 -isysroot $(IOSSDK)
   MINVERSION = -mappletvos-version-min=11.0
   CFLAGS += $(MINVERSION)
   CXXFLAGS += $(MINVERSION)
   SHARED += $(MINVERSION)

# Nintendo Switch (libnx)
else ifeq ($(platform), libnx)
   include $(DEVKITPRO)/libnx/switch_rules
   TARGET := $(TARGET_NAME)_libretro_$(platform).a
   DEFINES := -DSWITCH=1 -D__SWITCH__ -DARM
   CXXFLAGS += $(DEFINES) -fPIE -I$(LIBNX)/include/ -ffunction-sections -fdata-sections -ftls-model=local-exec -specs=$(LIBNX)/switch.specs
   CXXFLAGS += -march=armv8-a -mtune=cortex-a57 -mtp=soft -mcpu=cortex-a57+crc+fp+simd -ffast-math $(ASFLAGS)
   STATIC_LINKING = 1

# Classic Platforms ####################
# Platform affix = classic_<ISA>_<µARCH>
# Help at https://modmyclassic.com/comp

# (armv7 a7, hard point, neon based) ###
# NESC, SNESC, C64 mini
else ifeq ($(platform), classic_armv7_a7)
   TARGET := $(TARGET_NAME)_libretro.so
   fpic := -fPIC
   SHARED := -shared -Wl,--version-script=link.T -Wl,--no-undefined
   CXXFLAGS += -Ofast \
               -flto=4 -fwhole-program -fuse-linker-plugin \
               -fdata-sections -ffunction-sections -Wl,--gc-sections \
               -fno-stack-protector -fno-ident -fomit-frame-pointer \
               -falign-functions=1 -falign-jumps=1 -falign-loops=1 \
               -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-unroll-loops \
               -fmerge-all-constants -fno-math-errno \
              -marm -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard
   HAVE_NEON = 1
   ARCH = arm
   BUILTIN_GPU = neon
   USE_DYNAREC = 1
   ifeq ($(shell echo `$(CXX) -dumpversion` "< 4.9" | bc -l), 1)
      CXXFLAGS += -march=armv7-a
   else
      CXXFLAGS += -march=armv7ve
      # If gcc is 5.0 or later
      ifeq ($(shell echo `$(CXX) -dumpversion` ">= 5" | bc -l), 1)
         LDFLAGS += -static-libgcc -static-libstdc++
      endif
   endif


# Theos
else ifeq ($(platform), theos_ios)
   CXXFLAGS += $(LTO)
   LDFLAGS += $(LTO)
   DEPLOYMENT_IOSVERSION = 5.0
   TARGET = iphone:latest:$(DEPLOYMENT_IOSVERSION)
   ARCHS = armv7 armv7s
   TARGET_IPHONEOS_DEPLOYMENT_VERSION=$(DEPLOYMENT_IOSVERSION)
   THEOS_BUILD_DIR := objs
   include $(THEOS)/makefiles/common.mk
   LIBRARY_NAME = $(TARGET_NAME)_libretro_ios

# QNX
else ifeq ($(platform), qnx)
   TARGET := $(TARGET_NAME)_libretro_$(platform).so
   fpic := -fPIC
   SHARED := -shared -Wl,--version-script=link.T
   CXX = QCC -Vgcc_notarmv7le
   AR = QCC -Vgcc_ntoarmv7le
   CXXFLAGS += -D__BLACKBERRY_QNX__
   CXXFLAGS += -DARM
   HAVE_EXCEPTIONS = 1

# Vita
else ifeq ($(platform), vita)
   CXXFLAGS += $(LTO) $(PTHREAD_FLAGS)
   LDFLAGS += $(LTO) $(PTHREAD_FLAGS)
   TARGET := $(TARGET_NAME)_libretro_$(platform).so
   fpic := -fPIC
   CXX = arm-vita-eabi-g++$(EXE_EXT)
   AR = arm-vita-eabi-ar$(EXE_EXT)
   CXXFLAGS += -DVITA
   CXXFLAGS += -U__INT32_TYPE__ -U __UINT32_TYPE__ -D__INT32_TYPE__=int
   HAVE_EXCEPTIONS = 1

# PS3
else ifneq (,$(filter $(platform), ps3 sncps3 psl1ght))
   TARGET := $(TARGET_NAME)_libretro_$(platform).a
   CXXFLAGS += -DBLARGG_BIG_ENDIAN=1 -D__ppc__
   STATIC_LINKING = 1
   HAVE_STRINGS_H = 0

   # sncps3
   ifneq (,$(findstring sncps3,$(platform)))
      TARGET := $(TARGET_NAME)_libretro_ps3.a
      CXX = $(CELL_SDK)/host-win32/sn/bin/ps3ppusnc.exe
      AR = $(CELL_SDK)/host-win32/sn/bin/ps3snarl.exe
   # PS3
   else ifneq (,$(findstring ps3,$(platform)))
      CXX = $(CELL_SDK)/host-win32/ppu/bin/ppu-lv2-g++.exe
      AR = $(CELL_SDK)/host-win32/ppu/bin/ppu-lv2-ar.exe
   # Lightweight PS3 Homebrew SDK
   else ifneq (,$(findstring psl1ght,$(platform)))
      CXX = $(PS3DEV)/ppu/bin/ppu-g++$(EXE_EXT)
      AR = $(PS3DEV)/ppu/bin/ppu-ar$(EXE_EXT)
      # newlib hides C99 functions that libstdc++ then leaves out of std
      CXXFLAGS += -std=gnu++17 -include $(CURDIR)/ps3_compat/c99_compat.h
   endif

# CTR (3DS)
else ifeq ($(platform), ctr)
   TARGET := $(TARGET_NAME)_libretro_$(platform).a
   CXX = $(DEVKITARM)/bin/arm-none-eabi-g++$(EXE_EXT)
   AR = $(DEVKITARM)/bin/arm-none-eabi-ar$(EXE_EXT)
   ENDIANNESS_DEFINES := -DLSB_FIRST
   CXXFLAGS += -DARM11 -D_3DS
   CXXFLAGS += -march=armv6k -mtune=mpcore -mfloat-abi=hard
   CXXFLAGS += -mword-relocations
   CXXFLAGS += -fomit-frame-pointer -fstrict-aliasing -ffast-math
   CXXFLAGS += -fno-rtti
   CXXFLAGS += -U__INT32_TYPE__ -U __UINT32_TYPE__ -D__INT32_TYPE__=int
   STATIC_LINKING = 1
   LOAD_FROM_MEMORY = 0

# Xbox 360
else ifeq ($(platform), xenon)
   CXXFLAGS += $(LTO)
   LDFLAGS += $(LTO)
   TARGET := $(TARGET_NAME)_libretro_xenon360.a
   CXX = xenon-g++$(EXE_EXT)
   AR = xenon-ar$(EXE_EXT)
   CXXFLAGS += -D__LIBXENON__ -m32 -D__ppc__
   LIBS := $(PTHREAD_FLAGS)
   STATIC_LINKING = 1

# Nintendo Game Cube / Wii / WiiU
else ifneq (,$(filter $(platform), ngc wii wiiu))
   TARGET := $(TARGET_NAME)_libretro_$(platform).a
   CXX = $(DEVKITPPC)/bin/powerpc-eabi-g++$(EXE_EXT)
   AR = $(DEVKITPPC)/bin/powerpc-eabi-ar$(EXE_EXT)
   CXXFLAGS += -mcpu=750 -meabi -mhard-float -DBLARGG_BIG_ENDIAN=1 -D__ppc__ -D__BIG_ENDIAN__ -DMSB_FIRST
   STATIC_LINKING = 1

   # Nintendo WiiU
   ifneq (,$(findstring wiiu,$(platform)))
      CXXFLAGS += -ffunction-sections -fdata-sections -D__wiiu__ -D__wut__
   # Nintendo Wii
   else ifneq (,$(findstring wii,$(platform)))
      CXXFLAGS += -DGEKKO -mrvl -U__INT32_TYPE__ -U __UINT32_TYPE__ -D__INT32_TYPE__=int
   # Nintendo Game Cube
   else ifneq (,$(findstring ngc,$(platform)))
      CXXFLAGS += -DGEKKO -mrvl -U__INT32_TYPE__ -U __UINT32_TYPE__ -D__INT32_TYPE__=int
   endif

# Emscripten
else ifeq ($(platform), emscripten)
   TARGET := $(TARGET_NAME)_libretro_$(platform).bc
   STATIC_LINKING = 1
   CXXFLAGS += $(PTHREAD_FLAGS) -std=c++17
   LDFLAGS += $(PTHREAD_FLAGS) -std=c++17

# Genode
else ifeq ($(platform), genode)
   TARGET  := $(TARGET_NAME)_libretro.lib.so
   PKG_CONFIG := genode-lib genode-stdcxx
   CXXFLAGS += -D__GENODE__
   CXXFLAGS += $(shell pkg-config --cflags $(PKG_CONFIG))

   LDFLAGS += -shared --version-script=link.T
   LDFLAGS += $(shell pkg-config --libs $(PKG_CONFIG))

   CXX = $(shell pkg-config genode-base --variable=cxx)
   LD  = $(shell pkg-config genode-base --variable=ld)
   AR  = $(shell pkg-config genode-base --variable=ar) -rcs

# Windows MSVC 2003 Xbox 1
else ifeq ($(platform), xbox1_msvc2003)
   CXXFLAGS += -D__WIN32__
   TARGET := $(TARGET_NAME)_libretro_xdk1.lib
   MSVCBINDIRPREFIX = $(XDK)/xbox/bin/vc71
   CXX  = "$(MSVCBINDIRPREFIX)/CL.exe"
   LD   = "$(MSVCBINDIRPREFIX)/lib.exe"

   export INCLUDE := $(XDK)/xbox/include
   export LIB := $(XDK)/xbox/lib
   PSS_STYLE :=2
   CXXFLAGS += -D_XBOX -D_XBOX1
   STATIC_LINKING=1
   HAS_GCC := 0

# Windows MSVC 2010 Xbox 360
else ifeq ($(platform), xbox360_msvc2010)
   CXXFLAGS += -D__WIN32__
   TARGET := $(TARGET_NAME)_libretro_xdk360.lib
   MSVCBINDIRPREFIX = $(XEDK)/bin/win32
   CXX  = "$(MSVCBINDIRPREFIX)/cl.exe"
   LD   = "$(MSVCBINDIRPREFIX)/lib.exe"

   export INCLUDE := $(XEDK)/include/xbox
   export LIB := $(XEDK)/lib/xbox
   PSS_STYLE :=2
   CXXFLAGS += -D_XBOX -D_XBOX360
   STATIC_LINKING=1
   HAS_GCC := 0

# Windows MSVC 2017 all architectures
else ifneq (,$(findstring windows_msvc2017,$(platform)))
   CXXFLAGS += -D__WIN32__

   PlatformSuffix = $(subst windows_msvc2017_,,$(platform))
   ifneq (,$(findstring desktop,$(PlatformSuffix)))
      WinPartition = desktop
      MSVC2017CompileFlags = -DWINAPI_FAMILY=WINAPI_FAMILY_DESKTOP_APP
      LDFLAGS += -MANIFEST -LTCG:incremental -NXCOMPAT -DYNAMICBASE -DEBUG -OPT:REF -INCREMENTAL:NO -SUBSYSTEM:WINDOWS -MANIFESTUAC:"level='asInvoker' uiAccess='false'" -OPT:ICF -ERRORREPORT:PROMPT -NOLOGO -TLBID:1
      LIBS += kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib
   else ifneq (,$(findstring uwp,$(PlatformSuffix)))
      WinPartition = uwp
      MSVC2017CompileFlags = -DWINAPI_FAMILY=WINAPI_FAMILY_APP -D_WINDLL -D_UNICODE -DUNICODE -D__WRL_NO_DEFAULT_LIB__ -ZW:nostdlib -EHsc
      LDFLAGS += -APPCONTAINER -NXCOMPAT -DYNAMICBASE -MANIFEST:NO -LTCG -OPT:REF -SUBSYSTEM:CONSOLE -MANIFESTUAC:NO -OPT:ICF -ERRORREPORT:PROMPT -NOLOGO -TLBID:1 -DEBUG:FULL -WINMD:NO
      LIBS += WindowsApp.lib
   endif

   # Specific to this core
   MSVC2017CompileFlags += -D__WIN32__ /std:c++17

   CXX = cl.exe
   CXXFLAGS += $(MSVC2017CompileFlags)

   TargetArchMoniker = $(subst $(WinPartition)_,,$(PlatformSuffix))

   reg_query = $(call filter_out2,$(subst $2,,$(shell reg query "$2" -v "$1" 2>nul)))
   fix_path = $(subst $(SPACE),\ ,$(subst \,/,$1))

   ProgramFiles86w := $(shell cmd //c "echo %PROGRAMFILES(x86)%")
   ProgramFiles86 := $(shell cygpath "$(ProgramFiles86w)")

   WindowsSdkDir ?= $(call reg_query,InstallationFolder,HKEY_LOCAL_MACHINE\SOFTWARE\Wow6432Node\Microsoft\Microsoft SDKs\Windows\v10.0)
   WindowsSdkDir ?= $(call reg_query,InstallationFolder,HKEY_CURRENT_USER\SOFTWARE\Wow6432Node\Microsoft\Microsoft SDKs\Windows\v10.0)
   WindowsSdkDir ?= $(call reg_query,InstallationFolder,HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v10.0)
   WindowsSdkDir ?= $(call reg_query,InstallationFolder,HKEY_CURRENT_USER\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v10.0)
   WindowsSdkDir := $(WindowsSdkDir)

   WindowsSDKVersion ?= $(firstword $(foreach folder,$(subst $(subst \,/,$(WindowsSdkDir)Include/),,$(wildcard $(call fix_path,$(WindowsSdkDir)Include\*))),$(if $(wildcard $(call fix_path,$(WindowsSdkDir)Include/$(folder)/um/Windows.h)),$(folder),)))$(BACKSLASH)
   WindowsSDKVersion := $(WindowsSDKVersion)

   VsInstallBuildTools = $(ProgramFiles86)/Microsoft Visual Studio/2017/BuildTools
   VsInstallEnterprise = $(ProgramFiles86)/Microsoft Visual Studio/2017/Enterprise
   VsInstallProfessional = $(ProgramFiles86)/Microsoft Visual Studio/2017/Professional
   VsInstallCommunity = $(ProgramFiles86)/Microsoft Visual Studio/2017/Community
   VsInstallRoot ?= $(shell if [ -d "$(VsInstallBuildTools)" ]; then echo "$(VsInstallBuildTools)"; fi)

   ifeq ($(VsInstallRoot), )
      VsInstallRoot = $(shell if [ -d "$(VsInstallEnterprise)" ]; then echo "$(VsInstallEnterprise)"; fi)
   endif
   ifeq ($(VsInstallRoot), )
      VsInstallRoot = $(shell if [ -d "$(VsInstallProfessional)" ]; then echo "$(VsInstallProfessional)"; fi)
   endif
   ifeq ($(VsInstallRoot), )
      VsInstallRoot = $(shell if [ -d "$(VsInstallCommunity)" ]; then echo "$(VsInstallCommunity)"; fi)
   endif

   VsInstallRoot := $(VsInstallRoot)
   VcCompilerToolsVer := $(shell cat "$(VsInstallRoot)/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt" | grep -o '[0-9\.]*')
   VcCompilerToolsDir := $(VsInstallRoot)/VC/Tools/MSVC/$(VcCompilerToolsVer)

   WindowsSDKSharedIncludeDir := $(shell cygpath -w "$(WindowsSdkDir)\Include\$(WindowsSDKVersion)\shared")
   WindowsSDKUCRTIncludeDir := $(shell cygpath -w "$(WindowsSdkDir)\Include\$(WindowsSDKVersion)\ucrt")
   WindowsSDKUMIncludeDir := $(shell cygpath -w "$(WindowsSdkDir)\Include\$(WindowsSDKVersion)\um")
   WindowsSDKUCRTLibDir := $(shell cygpath -w "$(WindowsSdkDir)\Lib\$(WindowsSDKVersion)\ucrt\$(TargetArchMoniker)")
   WindowsSDKUMLibDir := $(shell cygpath -w "$(WindowsSdkDir)\Lib\$(WindowsSDKVersion)\um\$(TargetArchMoniker)")

   # For some reason the HostX86 compiler doesn't like compiling for x64
   # ("no such file" opening a shared library), and vice-versa.
   # Work around it for now by using the strictly x86 compiler for x86, and x64 for x64.
   # NOTE: What about ARM?
   ifneq (,$(findstring x64,$(TargetArchMoniker)))
      VCCompilerToolsBinDir := $(VcCompilerToolsDir)\bin\HostX64
   else
      VCCompilerToolsBinDir := $(VcCompilerToolsDir)\bin\HostX86
   endif

   PATH := $(shell IFS=$$'\n'; cygpath "$(VCCompilerToolsBinDir)/$(TargetArchMoniker)"):$(PATH)
   PATH := $(PATH):$(shell IFS=$$'\n'; cygpath "$(VsInstallRoot)/Common7/IDE")
   INCLUDE := $(shell IFS=$$'\n'; cygpath -w "$(VcCompilerToolsDir)/include")
   LIB := $(shell IFS=$$'\n'; cygpath -w "$(VcCompilerToolsDir)/lib/$(TargetArchMoniker)")
   ifneq (,$(findstring uwp,$(PlatformSuffix)))
      LIB := $(shell IFS=$$'\n'; cygpath -w "$(LIB)/store")
   endif

   export INCLUDE := $(INCLUDE);$(WindowsSDKSharedIncludeDir);$(WindowsSDKUCRTIncludeDir);$(WindowsSDKUMIncludeDir)
   export LIB := $(LIB);$(WindowsSDKUCRTLibDir);$(WindowsSDKUMLibDir)
   TARGET := $(TARGET_NAME)_libretro.dll
   PSS_STYLE :=2
   LDFLAGS += -DLL

# Windows MSVC 2010 x64
else ifeq ($(platform), windows_msvc2010_x64)
   CXXFLAGS += -D__WIN32__
   CXX = cl.exe

   PATH := $(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../../VC/bin/amd64"):$(PATH)
   PATH := $(PATH):$(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../IDE")
   LIB := $(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../../VC/lib/amd64")
   INCLUDE := $(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../../VC/include")

   WindowsSdkDir := $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.0A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')lib/x64
   WindowsSdkDir ?= $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.1A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')lib/x64

   WindowsSdkDirInc := $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.0A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')Include
   WindowsSdkDirInc ?= $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.1A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')Include

   INCFLAGS_PLATFORM = -I"$(WindowsSdkDirInc)"
   export INCLUDE := $(INCLUDE)
   export LIB := $(LIB);$(WindowsSdkDir)
   TARGET := $(TARGET_NAME)_libretro.dll
   PSS_STYLE :=2
   LDFLAGS += -DLL
   LIBS :=

# Windows MSVC 2010 x86
else ifeq ($(platform), windows_msvc2010_x86)
   CXXFLAGS += -D__WIN32__
   CXX = cl.exe

   PATH := $(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../../VC/bin"):$(PATH)
   PATH := $(PATH):$(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../IDE")
   LIB := $(shell IFS=$$'\n'; cygpath -w "$(VS100COMNTOOLS)../../VC/lib")
   INCLUDE := $(shell IFS=$$'\n'; cygpath "$(VS100COMNTOOLS)../../VC/include")

   WindowsSdkDir := $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.0A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')lib
   WindowsSdkDir ?= $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.1A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')lib

   WindowsSdkDirInc := $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.0A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')Include
   WindowsSdkDirInc ?= $(shell reg query "HKLM\SOFTWARE\Microsoft\Microsoft SDKs\Windows\v7.1A" -v "InstallationFolder" | grep -o '[A-Z]:\\.*')Include

   INCFLAGS_PLATFORM = -I"$(WindowsSdkDirInc)"
   export INCLUDE := $(INCLUDE)
   export LIB := $(LIB);$(WindowsSdkDir)
   TARGET := $(TARGET_NAME)_libretro.dll
   PSS_STYLE :=2
   LDFLAGS += -DLL
   LIBS :=

# Windows MSVC 2003 x86
else ifeq ($(platform), windows_msvc2003_x86)
   CXXFLAGS += -D__WIN32__
   CXX = cl.exe

   PATH := $(shell IFS=$$'\n'; cygpath "$(VS71COMNTOOLS)../../Vc7/bin"):$(PATH)
   PATH := $(PATH):$(shell IFS=$$'\n'; cygpath "$(VS71COMNTOOLS)../IDE")
   INCLUDE := $(shell IFS=$$'\n'; cygpath "$(VS71COMNTOOLS)../../Vc7/include")
   LIB := $(shell IFS=$$'\n'; cygpath -w "$(VS71COMNTOOLS)../../Vc7/lib")
   BIN := $(shell IFS=$$'\n'; cygpath "$(VS71COMNTOOLS)../../Vc7/bin")

   WindowsSdkDir := $(INETSDK)

   export INCLUDE := $(INCLUDE);$(INETSDK)/Include;src/drivers/libretro/msvc/msvc-2005
   export LIB := $(LIB);$(WindowsSdkDir);$(INETSDK)/Lib
   TARGET := $(TARGET_NAME)_libretro.dll
   PSS_STYLE :=2
   LDFLAGS += -DLL
   CXXFLAGS += -D_CRT_SECURE_NO_DEPRECATE

# Windows MSVC 2005 x86
else ifeq ($(platform), windows_msvc2005_x86)
   CXXFLAGS += -D__WIN32__
   CXX = cl.exe

   PATH := $(shell IFS=$$'\n'; cygpath "$(VS80COMNTOOLS)../../VC/bin"):$(PATH)
   PATH := $(PATH):$(shell IFS=$$'\n'; cygpath "$(VS80COMNTOOLS)../IDE")
   INCLUDE := $(shell IFS=$$'\n'; cygpath "$(VS80COMNTOOLS)../../VC/include")
   LIB := $(shell IFS=$$'\n'; cygpath -w "$(VS80COMNTOOLS)../../VC/lib")
   BIN := $(shell IFS=$$'\n'; cygpath "$(VS80COMNTOOLS)../../VC/bin")

   WindowsSdkDir := $(INETSDK)

   export INCLUDE := $(INCLUDE);$(INETSDK)/Include;libretro-common/include/compat/msvc
   export LIB := $(LIB);$(WindowsSdkDir);$(INETSDK)/Lib
   TARGET := $(TARGET_NAME)_libretro.dll
   PSS_STYLE :=2
   LDFLAGS += -DLL
   CXXFLAGS += -D_CRT_SECURE_NO_DEPRECATE

# Windows
else
   TARGET := $(TARGET_NAME)_libretro.dll
   CXX ?= g++
   SHARED := -shared -static-libgcc -static-libstdc++ -Wl,--version-script=link.T
   CXXFLAGS += -D__WIN32__
endif

CORE_DIR := ../..

ifeq ($(DEBUG), 1)
   ifneq (,$(findstring msvc,$(platform)))
      CXXFLAGS += -Od -Zi -D_DEBUG

      ifeq ($(STATIC_LINKING),1)
         CXXFLAGS += -MTd
      else
         CXXFLAGS += -MDd
      endif
   else
      CXXFLAGS += -O0 -g
   endif
else
   ifneq (,$(findstring msvc,$(platform)))
      CXXFLAGS += -O2 -DNDEBUG
   else
      CXXFLAGS += -O3 -DNDEBUG
   endif

   ifneq (,$(findstring msvc,$(platform)))
      ifeq ($(STATIC_LINKING),1)
         CXXFLAGS += -MT
      else
         CXXFLAGS += -MD
      endif
   endif

   SHARED += -s
endif

include Makefile.common

OBJECTS := $(SOURCES_CXX:.cxx=.o) $(SOURCES_C:.c=.o)

ifeq ($(platform), sncps3)
   WARNINGS_DEFINES =
   CODE_DEFINES =
else ifneq (,$(findstring msvc,$(platform)))
   WARNINGS_DEFINES =
   CODE_DEFINES =
else
   WARNINGS_DEFINES = -Wall -W -Wno-unused-parameter
   CODE_DEFINES =
endif

ifeq ($(STATIC_LINKING), 1)
   # A frontend that links the core statically brings its own copy
   CPPFLAGS += $(foreach f,_rjsonwriter_add_escaped rjson_check_context rjson_decode_string \
      rjson_free rjson_get_context_count rjson_get_context_depth \
      rjson_get_context_type rjson_get_double rjson_get_error rjson_get_int \
      rjson_get_source_column rjson_get_source_context_buf \
      rjson_get_source_context_len rjson_get_source_line rjson_get_string \
      rjson_escape_string_into rjson_get_lent_string \
      rjson_next rjson_open_buffer rjson_open_lent rjson_open_string \
      rjson_open_user rjson_parse rjson_parse_quick rjson_read_span \
      rjson_read_span_validated rjson_set_error rjson_set_max_depth \
      rjson_set_options rjson_string_equal rjsonwriter_add_double \
      rjsonwriter_add_spaces rjsonwriter_add_string \
      rjsonwriter_add_string_len rjsonwriter_add_tabs \
      rjsonwriter_count_memory_buffer rjsonwriter_erase_memory_buffer \
      rjsonwriter_flush rjsonwriter_free rjsonwriter_get_error \
      rjsonwriter_get_memory_buffer rjsonwriter_lend rjsonwriter_open_lent \
      rjsonwriter_open_memory rjsonwriter_open_user rjsonwriter_raw \
      rjsonwriter_raw_string_len rjsonwriter_rawf rjsonwriter_set_options \
      rjsonwriter_take_memory_buffer rstrtod rstrtod_len rstrtof rstrtof_len \
      json_equal json_find json_get_bool json_get_int json_get_string json_read \
      json_walk_next json_walk_start json_write_bool json_write_close \
      json_write_finish json_write_int json_write_name json_write_null \
      json_write_open json_write_start json_write_string json_write_value \
      MD5_Final MD5_Init MD5_Update md5_text serializer_data serializer_free \
      serializer_get_bool serializer_get_byte serializer_get_byte_array \
      serializer_get_double serializer_get_int serializer_get_int_array \
      serializer_get_long serializer_get_short serializer_get_short_array \
      serializer_get_string serializer_init serializer_init_read \
      serializer_init_write serializer_is_open serializer_ok serializer_open \
      serializer_peek_byte serializer_put_bool serializer_put_byte \
      serializer_put_byte_array serializer_put_double serializer_put_int \
      serializer_put_int_array serializer_put_long serializer_put_short \
      serializer_put_short_array serializer_put_string serializer_reserve \
      serializer_rewind serializer_set_position serializer_size \
      analog_connection_load analog_connection_save analog_readout_init \
      analog_readout_inpt analog_readout_load analog_readout_reset \
      analog_readout_save analog_readout_update analog_readout_vblank \
      delay_queue_iterator_next delay_queue_iterator_start delay_queue_load \
      delay_queue_push delay_queue_reset delay_queue_save \
      delay_queue_save_room draw_counter_decodes \
      frame_manager_detected_layout frame_manager_init frame_manager_load \
      frame_manager_load_vsync frame_manager_next_line frame_manager_reset \
      frame_manager_save frame_manager_save_vsync \
      frame_manager_set_jitter_sensitivity frame_manager_set_layout \
      frame_manager_set_vblank frame_manager_set_vcenter \
      frame_manager_set_vsize_adjust frame_manager_set_vsync \
      latched_input_inpt latched_input_vblank tia_audio_channel_phase0 \
      tia_audio_free tia_audio_init tia_audio_load tia_audio_phase1 \
      tia_audio_reset tia_audio_save tia_audio_set_queue \
      tia_ball_position tia_ball_set_enabl_old tia_ball_set_position \
      tia_clear_frame_buffer tia_clear_frame_manager tia_coll_cxblpf \
      tia_coll_cxm0fb tia_coll_cxm0p tia_coll_cxm1fb tia_coll_cxm1p \
      tia_coll_cxp0fb tia_coll_cxp1fb tia_coll_cxppmm \
      tia_drive_unused_pins_random tia_electron_beam_pos \
      tia_enable_auto_phosphor tia_enable_color_loss tia_enable_fixed_colors \
      tia_flush_line_cache tia_free tia_init tia_load tia_load_display \
      tia_missile_position tia_missile_set_position tia_on_halt tia_peek \
      tia_player_position tia_player_set_grp_old tia_player_set_position \
      tia_poke tia_position tia_render_to_frame_buffer tia_reset tia_save \
      tia_save_display tia_set_bk_color_delay tia_set_bl_inverted_phase_clock \
      tia_set_bl_swap_delay tia_set_fixed_color_palette tia_set_frame_manager \
      tia_set_jitter_recovery_factor tia_set_jitter_sensitivity \
      tia_set_ms_inverted_phase_clock tia_set_pf_bits_delay \
      tia_set_pf_color_delay tia_set_pf_score_glitch \
      tia_set_pl_inverted_phase_clock tia_set_pl_swap_delay \
      tia_take_audio_frame tia_toggle_bit tia_toggle_bits tia_toggle_collision \
      tia_toggle_collisions tia_toggle_jitter tia_update_analog_readout \
      tia_update_emulation \
      m6502_execute m6502_init m6502_load m6502_ps m6502_raise_fatal \
      m6502_reset m6502_save m6502_set_ps m6532_init m6532_load m6532_peek \
      m6532_poke m6532_reset m6532_save m6532_update m6532_update_emulation \
      system_clear_dirty_pages system_console_changed system_init \
      system_initialize system_install_riot system_install_tia \
      system_is_page_dirty system_load system_peek system_poke system_reset \
      system_save \
      thumbulator_free thumbulator_new thumbulator_run \
      thumbulator_set_chip_type thumbulator_set_console_timing \
      plus_rom_free plus_rom_init plus_rom_initialize plus_rom_is_probable \
      plus_rom_load plus_rom_peek_hotspot plus_rom_poke_hotspot plus_rom_reset plus_rom_save \
      bankswitch_from_extension bankswitch_from_name bankswitch_list bankswitch_rom_extension \
      controller_list controller_type_from_prop libretro_logger logger_log \
      logger_set_parameters rom_detect_bankswitch rom_detect_controller rom_detect_streamed \
      cart_enhanced_ops cart_enhanced_type cart_fa2_flash \
      cart_wd_segments cartridge_create_access_arrays \
      cartridge_init cartridge_initialize_ram \
      cartridge_initialize_start_bank cartridge_peek_ram cartridge_poke_ram \
      cart_4a50_map cart_4a50_ops cart_ar_ops cart_cm_ops cart_cty_ops \
      cart_e7_bank_ram cart_e7_ops cart_mvc_ops cart_mvc_set_path \
      cartridge_claim_pages cartridge_clock_rates cartridge_delete \
      cartridge_new cartridge_ops_for cartridge_page_init \
      cart_arm_bank cart_arm_bank_count cart_arm_call \
      cart_arm_console_changed cart_arm_free cart_arm_get_bank \
      cart_arm_image cart_arm_initial_state cart_arm_install cart_arm_load \
      cart_arm_load_carried cart_arm_mix cart_arm_patch cart_arm_ram \
      cart_arm_reset cart_arm_save cart_arm_save_carried cart_arm_set_image \
      cart_arm_start cart_arm_update_music cart_bus_ops cart_bus_waveform \
      cart_cdf_ops cart_cdf_waveform cart_dpcp_ops \
      amiga_mouse_ops atari_mouse_ops atarivox_ops booster_grip_ops compumate_ops \
      controller_analog_dead_zone controller_attached controller_auto_fire \
      controller_delete controller_digital_dead_zone controller_link_compumate \
      controller_load controller_load_motion controller_load_pins controller_new \
      controller_read_port controller_save controller_save_motion \
      controller_save_pins controller_set_analog controller_set_analog_dead_zone \
      controller_set_auto_fire controller_set_auto_fire_rate \
      controller_set_digital_dead_zone controller_set_mouse_sensitivity \
      controller_settings controller_write_port driving_ops driving_set_sensitivity \
      eeprom_erase eeprom_init eeprom_load eeprom_reset eeprom_save eeprom_update \
      genesis_ops joy_2b_plus_ops joystick_ops keyboard_ops \
      kidvid_ops lightgun_ops mindlink_ops paddles_ops paddles_set_center \
      paddles_set_dejitter_base paddles_set_dejitter_diff \
      paddles_set_digital_sensitivity paddles_set_linearity paddles_set_range \
      paddles_set_sensitivity pointing_set_sensitivity quadtari_ops savekey_close \
      savekey_erase_current savekey_is_page_used savekey_ops trak_ball_ops \
      machine_delete machine_load machine_new machine_plug machine_run \
      machine_run_scanline machine_save switches_init switches_update \
      tia_bind_controllers \
      audio_settings_buffer_size audio_settings_dpc_pitch \
      audio_settings_fragment_size audio_settings_headroom audio_settings_init \
      audio_settings_normalize audio_settings_preset \
      audio_settings_resampling_quality audio_settings_sample_rate \
      audio_settings_set audio_settings_set_preset audio_settings_volume \
      def_props def_props_count properties_clear properties_copy \
      properties_equal properties_free properties_init properties_read \
      properties_reset properties_set properties_set_default_blend \
      properties_set_find properties_set_free properties_set_init \
      properties_set_insert properties_write property_default \
      property_from_name property_name settings_free settings_get \
      settings_get_bool settings_get_double settings_get_int settings_init \
      settings_load settings_mode_get settings_mode_get_bool \
      settings_mode_get_int settings_put settings_save settings_set \
      settings_set_int cart_create console_apply_options \
      console_change_aspect_ratio console_change_auto_fire \
      console_change_auto_fire_rate console_change_collision \
      console_change_color_loss console_change_developer \
      console_change_fixed_colors console_change_format \
      console_change_interpolation console_change_jitter \
      console_change_jitter_recovery console_change_jitter_sense \
      console_change_left_controller console_change_object \
      console_change_paddle_center_x console_change_paddle_center_y \
      console_change_paddle_range console_change_phosphor \
      console_change_phosphor_blend console_change_phosphor_mode \
      console_change_right_controller console_change_speed \
      console_change_swap_paddles console_change_swap_ports \
      console_change_turbo console_change_vcenter console_change_vsize \
      console_check_7800 console_close_controllers console_delete \
      console_format_text console_frame_rate console_fry console_new \
      console_open_audio console_properties_changed console_refresh_rate \
      console_set_controllers console_set_format console_set_picture \
      controller_close display_format_name emulation_timing_init \
      emulation_timing_update settings_mode_set settings_set_double \
      tia_apply_settings,\
      -D$(f)=$(TARGET_NAME)_$(f))
endif

CXXFLAGS += $(CODE_DEFINES) $(WARNINGS_DEFINES) $(fpic)
CXXFLAGS += -D__LIB_RETRO__ -DSOUND_SUPPORT -MMD
CXXFLAGS += -DHAVE_STDINT_H

ifeq (,$(findstring msvc,$(platform)))
   ifeq ($(HAVE_STRINGS_H), 1)
      CXXFLAGS += -DHAVE_STRINGS_H
   endif
   CXXFLAGS += -fno-rtti -pedantic
   ifneq ($(HAVE_EXCEPTIONS), 1)
      CXXFLAGS += -fno-exceptions
   endif
endif

OBJOUT  = -o
LINKOUT = -o

ifneq (,$(findstring msvc,$(platform)))
   OBJOUT = -Fo
   LINKOUT = -out:
   ifeq ($(STATIC_LINKING),1)
      LD ?= lib.exe
      STATIC_LINKING=0
   else
      LD = link.exe
   endif
else ifneq ($(platform),genode)
   LD = $(CXX)
endif

INCFLAGS += $(INCFLAGS_PLATFORM)

# Every platform names its C++ driver, which builds C for the same target
C_LANG  = $(if $(findstring msvc,$(platform)),-TC,-x c)
C_FLAGS = $(filter-out -std=% /std:% -stdlib=% -fno-rtti,$(CXXFLAGS))

ifeq ($(platform), theos_ios)
   COMMON_FLAGS := -DIOS -DARM $(COMMON_DEFINES) $(INCFLAGS) -I$(THEOS_INCLUDE_PATH) -Wno-error
   $(LIBRARY_NAME)_CXXFLAGS += $(CXXFLAGS) $(COMMON_FLAGS)
   ${LIBRARY_NAME}_FILES = $(SOURCES_CXX) $(SOURCES_C)
   include $(THEOS_MAKE_PATH)/library.mk
else
default: info all

info:
	$(info CXXFLAGS: $(CXXFLAGS))
	$(info -------)

all: $(TARGET)

-include $(OBJECTS:.o=.d))

$(TARGET): $(OBJECTS)
ifeq ($(STATIC_LINKING), 1)
	$(AR) rcs $@ $(OBJECTS)
else
	+$(LD) $(fpic) $(SHARED) $(LINKOUT)$@ $(OBJECTS) $(LDFLAGS) $(LIBS)
endif

%.o: %.cxx
	@if [ $(SILENT) -ne 1 ]; then\
		$(if $@, $(shell echo echo CXX $<),);\
	fi
	$(CXX) $(INCFLAGS) $(CPPFLAGS) $(CXXFLAGS) -c $(OBJOUT)$@ $<

%.o: %.c
	@if [ $(SILENT) -ne 1 ]; then\
		$(if $@, $(shell echo echo CC $<),);\
	fi
	$(CXX) $(C_LANG) $(INCFLAGS) $(CPPFLAGS) $(C_FLAGS) -c $(OBJOUT)$@ $<

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) $(TARGET)
endif
