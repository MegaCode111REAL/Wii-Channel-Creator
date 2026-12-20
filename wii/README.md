# Wii Channel Creator — Wii homebrew app

This is the graphical Wii-side forwarder-channel creator. The current interface is an original WiiXplorer-inspired design built with GRRLIB and a small host layer for selected WiiXplorer GUI classes. It is not a complete migration to WiiXplorer's original GUI renderer.

## Select a Homebrew app

- Starts at the root of sd:/ so the complete device filesystem can be browsed.
- Press **1** or **−** to switch between sd:/ and usb1:/.
- If the SD root is empty at startup, the app tries the USB root.
- Folders containing boot.dol or boot.elf, together with meta.xml and icon.png, are recognised as Homebrew apps.
- Open an app folder to inspect its meta.xml details, then press **A** to use its executable as the forwarder target.

## Choose a banner file and output path

- After choosing the Homebrew target, browse the device filesystem and select a .app file.
- The app checks for IMET metadata and a U8 archive, reads the English IMET title when available, and uses that title to suggest an output filename.
- The default output path is <device root>/wads/<channel title>.wad.
- Select the output-path field to edit it with the on-screen Wii keyboard. The app creates missing parent folders before writing.
- The app detects an original Wii or Wii U vWii. Press **1** on the creation screen to switch the target manually.
- Press **A** to create the selected console's forwarder WAD.

**Custom banner integration:** the selected `.app` file is read and validated as IMET/U8 banner content. During WAD creation, the Wii app locates the template's banner-content entry, replaces it with the selected file, updates its content size and SHA-1 record, rebuilds the encrypted content section and updates the TMD metadata signature. The forwarder executable and other template content are preserved. The output filename is based on the selected banner's English IMET title when available.

The WAD uses modified channel metadata signatures. Whether a particular console/installer accepts the resulting package depends on that environment; the app does not install the WAD or modify NAND.

The WAD is not installed by this app. The app does not write to NAND. Use appropriate care and only install WADs you trust.

The WAD templates are extracted during CI from the checked-in Empty Slot Creator homebrew binary. Its GPL-3.0-or-later WAD retargeting and IOS AES/SHA-1 implementation are adapted with attribution in source/wad.c and source/crypto_wii.c.

## HOME menu

Press **HOME** to open the HOME overlay. It provides a close action, return to the Homebrew Channel or Wii Menu, standby/idle power actions, and controller/battery indicators.

The HOME artwork is included under data/wiixplorer/ and embedded into the executable at build time. The current GRRLIB renderer reproduces the original HomeMenu layout and button placement; it does not link WiiXplorer's complete libwiigui framework.

**Attribution:** WiiXplorer by Dimok and contributors. Original HomeMenu implementation: source/Prompts/HomeMenu.cpp; original artwork: data/images/. WiiXplorer's HomeMenu source is GPL-3.0-or-later. This adapted implementation and its imported assets are distributed under compatible GPL terms; retain this attribution when redistributing.

## Build

The release workflow extracts wii.wad and vwii.wad from apps-2/emptyslot/boot.dol, then embeds them as C arrays using devkitPro's bin2o. It builds GRRLIB and the application with the devkitPPC Wii toolchain.

For a local build, run the template extraction step first:

```sh
python scripts/extract_forwarder_templates.py --input apps-2/emptyslot/boot.dol --output wii/data
make -C wii clean all
```

Output: wii/boot.dol.

## Controls

- D-pad Up/Down: select entries
- A: open a folder / inspect an app / select the forwarder target / choose a .app / create the WAD
- B: go up one folder or return to the previous screen
- 1 or −: switch SD/USB in the browser; switch Wii/vWii on the creation screen with **1**
- +: toggle hidden files
- HOME: open the HOME menu overlay
