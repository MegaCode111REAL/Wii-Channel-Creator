# Native Wii forwarder-channel creator

The Wii application is a graphical GRRLIB interface for choosing a Homebrew forwarder target. It is designed as an original WiiXplorer-inspired file-browser interface, without copying WiiXplorer artwork or source code.

## Forwarder target selection

- Starts in `sd:/apps/`.
- Press **1** to switch between the SD app folder and USB app folder.
- USB lookup checks `usb1:/apps/` first and falls back to `usb:/apps/` for libfat setups that expose the first USB partition under that device name.
- Folders containing `boot.dol` or `boot.elf` are recognised as Homebrew applications.
- Open an application folder to view its `meta.xml` details, then press **A** to select its executable as the forwarder target.
- The selected executable path is retained in the running application.

The Windows ANI/CUR cursor supplied for the project is a **desktop-app cursor**. It is not bundled into or used by the Wii application; the Wii interface uses the Wii Remote's IR pointer.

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
- A: open a folder / open app details / select the forwarder target
- B: go up one level; at the apps root, switch storage device
- 1: switch between SD and USB app folders
- +: toggle hidden files
- −: jump to the current device's `apps` folder
- HOME: exit

## Current implementation boundary

The graphical app browser and forwarder executable selection are implemented. The selected path is currently held in memory only. The next required stage is integrating the actual Wii/vWii WAD authoring pipeline and reading the desktop-generated `banner.bin`, `icon.bin`, and `sound.bin` files. **This build does not yet write a WAD, install a channel, or write to Wii NAND.**