# Wii Channel Creator — Wii homebrew app

This is the graphical Wii-side forwarder-channel creator. The interface is an original WiiXplorer-inspired browser built with GRRLIB; it does not copy WiiXplorer artwork or UI assets.

## Select a Homebrew app

- Starts in `sd:/apps/`.
- Press **1** to switch to `usb1:/apps/`; it falls back to `usb:/apps/` for libfat configurations that expose the first USB partition under that name.
- Folders containing `boot.dol` or `boot.elf` are recognised as Homebrew apps.
- Open an app folder, inspect its `meta.xml` details, then press **A** to continue to channel creation.

## Create a forwarder WAD

- The app detects an original Wii or Wii U vWii. Press **1** on the creation screen to switch the target manually.
- Press **A** to create the selected console's forwarder WAD.
- The title ID is generated deterministically from the selected app path, so recreating the same target replaces the same channel ID rather than creating a different ID each time.
- WADs are written to `sd:/wad/`, falling back to `usb:/wad/`.
- The WAD is not installed by this app. Use a trusted WAD manager to install it.

The WAD templates are extracted during CI from the checked-in Empty Slot Creator homebrew binary. Its GPL-3.0-or-later WAD retargeting and IOS AES/SHA-1 implementation are adapted with attribution in `source/wad.c` and `source/crypto_wii.c`.

## Current banner-asset boundary

The current WAD-generation stage retargets the embedded Wii/vWii forwarder templates and writes a WAD. It does **not yet replace the template's banner content with the desktop-generated `banner.bin`, `icon.bin`, and `sound.bin` files**. That is a separate integration stage; this build does not claim those custom assets are already in the WAD.

## HOME menu overlay

Press **HOME** to open the WiiXplorer HOME menu. The original WiiXplorer PNG artwork is included under `data/wiixplorer/` and embedded into the executable at build time. The graphics are drawn at native pixel dimensions, including the top/bottom panels, hover panels, standard action button, close button, Wii Remote, and battery artwork.

The GRRLIB renderer reproduces the original HomeMenu layout and button placement; it does not link WiiXplorer's complete libwiigui framework. The HOME menu provides close, Homebrew Channel/Wii Menu return, standby/idle shutdown, and four controller/battery indicators.

**Attribution:** WiiXplorer by Dimok and contributors. Original HomeMenu implementation: `source/Prompts/HomeMenu.cpp`; original artwork: `data/images/`. WiiXplorer's HomeMenu source is GPL-3.0-or-later. This adapted implementation and its imported assets are distributed under compatible GPL terms; retain this attribution when redistributing.

## Build

The release workflow extracts `wii.wad` and `vwii.wad` from `apps-2/emptyslot/boot.dol`, then embeds them as C arrays using devkitPro's `bin2o`. It builds GRRLIB and the application with the devkitPPC Wii toolchain.

For a local build, run the template extraction step first:

```sh
python scripts/extract_forwarder_templates.py --input apps-2/emptyslot/boot.dol --output wii/data
make -C wii clean all
```

Output: `wii/boot.dol`.

## Controls

- D-pad Up/Down: select entries
- A: open a folder / inspect app / select target / create WAD
- B: go up / return from details or creation
- 1: switch SD/USB in the browser; switch Wii/vWii on the creation screen
- +: toggle hidden files
- −: jump to the current device's `apps` folder
- HOME: exit
