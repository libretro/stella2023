MODULE := libretro-common/formats

MODULE_OBJS := \
	libretro-common/compat/compat_posix_string.o \
	libretro-common/compat/compat_strcasestr.o \
	libretro-common/compat/fopen_utf8.o \
	libretro-common/encodings/encoding_crc32.o \
	libretro-common/encodings/encoding_deflate.o \
	libretro-common/file/file_path.o \
	libretro-common/file/file_path_io.o \
	libretro-common/formats/image/image_cms.o \
	libretro-common/formats/jpeg/rjpeg.o \
	libretro-common/formats/png/rpng.o \
	libretro-common/formats/png/rpng_encode.o \
	libretro-common/formats/zip/rzip_archive.o \
	libretro-common/streams/file_stream.o \
	libretro-common/streams/interface_stream.o \
	libretro-common/streams/memory_stream.o \
	libretro-common/streams/trans_stream.o \
	libretro-common/streams/trans_stream_deflate.o \
	libretro-common/streams/trans_stream_pipe.o \
	libretro-common/vfs/vfs_implementation.o

MODULE_DIRS += \
	libretro-common/file \
	libretro-common/formats/image \
	libretro-common/formats/jpeg \
	libretro-common/formats/png \
	libretro-common/formats/zip \
	libretro-common/streams \
	libretro-common/vfs

# Include common rules
include $(srcdir)/common.rules
