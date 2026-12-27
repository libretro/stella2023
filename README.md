# Stella 2023

A libretro core of Stella, an emulator of the Atari 2600 VCS, based on Stella 7
of the [Stella Team](https://stella-emu.github.io). It is written in C89 and
runs in RetroArch and other libretro frontends.

The standalone program with its debugger is developed at
[stella-emu/stella](https://github.com/stella-emu/stella). Please report
issues with the core here, and not there.

## Building

    make -C src/os/libretro

`src/os/libretro` also has a project for Visual Studio and the files for the
Android NDK.

## Tests

Those in `test/libretro` are single C files. The comment at the top of each one
tells how to build and run it.

## Generated files

* `src/emucore/def_props.c` has the properties of the known ROMs. Change
  `src/emucore/stella.pro`, and run `src/tools/create_props.pl`.
* `src/emucore/M6502.ins` has the instructions of the CPU. Change
  `src/emucore/M6502.m4`, and run `m4 M6502.m4 > M6502.ins` in its directory.
