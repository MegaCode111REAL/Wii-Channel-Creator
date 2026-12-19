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

Press **HOME** to open a WiiXplorer-inspired in-app HOME menu. It includes:

- Close / return to the app
- Return to the Homebrew Channel loader or Wii System Menu
- Power off to standby or idle
- Live P1–P4 connection and battery indicators
- Wii Remote pointer and D-pad/A/B navigation

The menu is a GRRLIB-native port of the WiiXplorer HomeMenu concept and behavior, rather than a direct build of its libwiigui classes. WiiXplorer was created by Dimok and contributors and is licensed under GPL-3.0; see the project attribution in `source/main.c`. This project must retain GPL-3.0-compatible licensing for this derived menu work.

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
