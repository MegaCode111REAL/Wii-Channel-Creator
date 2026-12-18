# Native Wii application

The Wii application is a GRRLIB SD/USB browser with a Wii Menu-inspired blue-and-white interface, folder navigation, scrolling, PNG image preview, project/Homebrew folder recognition and an animated Wii hand pointer.

## Animated pointer asset

The repository root contains the supplied Windows ANI and CUR cursor files. Before building locally, extract the ANI frames:

```sh
python3 scripts/extract_ani_cursor.py \
  --ani "Nintendo Wii Hand Animated Cursor--cursor--SweezyCursors.ani" \
  --fallback-cur "Nintendo Wii Hand Animated Cursor--pointer--SweezyCursors.cur" \
  --output wii/data
make -C wii clean all
```

The extractor samples eight frames from the ANI sequence, decodes the embedded CUR images with Pillow and creates transparent 48×48 PNG frames. The Makefile embeds those PNGs into the DOL. The Wii release workflow performs this extraction automatically before compiling.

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

The GRRLIB source repository is checked out by the GitHub Actions workflow into `third_party/GRRLIB`. See the upstream GRRLIB installation instructions for platform-specific setup.

Build this application with `make -C wii`. The output is `wii/boot.dol`. To stage a Homebrew Channel package, the release workflow adds `meta.xml` and the 128×48 `icon.png`.

## Controls

- D-pad Up/Down: select entries
- A: open folder / preview PNG / select file
- B: go up one level (or switch SD/USB at the root)
- 1: switch between SD and USB
- +: toggle hidden files
- −: jump to the device's `apps` folder
- HOME: exit

## Current limitations

The app browses storage, previews PNG images, and opens detail screens for Homebrew app folders (reading their `meta.xml`) and prepared-media projects (reading `project.json`). It does not yet launch DOL/ELF files, preview audio/video, or author WADs. It does not install anything or write to NAND. Wii game images are not executable DOL files.

The GUI is an original Wii-inspired implementation using GRRLIB. It does not copy WiiXplorer source or artwork.
