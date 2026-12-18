# Native Wii application

The Wii application is a graphical SD/USB browser built with GRRLIB and libogc. It uses the Wii Remote IR pointer and D-pad, sorts folders before files, and marks folders containing `project.json` or `boot.dol`.

## Build dependencies

Install devkitPro's Wii toolchain and the Wii portlibs required by GRRLIB:

- `libfat-ogc`
- `ppc-libpng`
- `ppc-freetype`
- `ppc-libjpeg-turbo`

Build and install GRRLIB from its upstream source with:

```sh
make clean all install
```

The GRRLIB source repository is checked out by the GitHub Actions workflow into `third_party/GRRLIB`. See the upstream GRRLIB installation instructions for platform-specific setup. The Makefile links GRRLIB, PNGU, the pkg-config FreeType/PNG/JPEG libraries, libfat and libogc.

Build this application:

```sh
make
```

The output is `boot.dol`. To stage a Homebrew Channel package, the release workflow adds `meta.xml` and the 128×48 `icon.png`.

## Controls

- D-pad Up/Down: select entries
- A: open folder / preview PNG / select file
- B: go up one level (or switch SD/USB at the root)
- 1: switch between SD and USB
- +: toggle hidden files
- −: jump to the device's `apps` folder
- HOME: exit

## Current limitations

The app browses storage, previews PNG images, and opens detail screens for Homebrew app folders (reading their meta.xml) and prepared-media projects (reading project.json). It does not yet launch DOL/ELF files, preview audio/video, or generate channel assets/WADs. It does not install anything or write to NAND. Wii game images are not executable DOL files.

The GUI is an original Wii-inspired implementation using GRRLIB; it does not copy WiiXplorer source or artwork.
