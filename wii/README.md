# Wii Channel Creator — Wii homebrew app

The Wii-side application is intended to turn the desktop-generated channel banner-content file into a forwarder WAD. The desktop `00000000.app` is the INPUT; the Wii app's intended OUTPUT is a `.wad`. It must never copy an `.app` to another `.app` and call that a channel export.

## Intended workflow

1. Use the desktop app to generate `00000000.app` (IMET/U8 banner content containing the channel title, banner, icon and sound).
2. Put that `.app` on the Wii's SD card or USB device.
3. Browse to a Homebrew app folder and select its `boot.dol` or `boot.elf` as the forwarder target.
4. Select the desktop-generated `.app` as the banner-content input.
5. Choose Wii or vWii and an output path ending in `.wad`.
6. The Wii app must combine the selected banner content with the matching forwarder-channel template and write the final WAD.

## Current implementation status

- SD/USB browsing and Homebrew executable selection are implemented.
- The desktop-generated `.app` is validated for IMET metadata and a U8 archive.
- The English IMET title is read when available and used to suggest `<device>/wads/<title>.wad`.
- The output-path field accepts a `.wad` path.
- **WAD generation is not yet implemented.** The repository currently has no bundled Wii/vWii forwarder WAD templates, and the Wii-side retarget/signing implementation is not available. Pressing A reports this limitation and does not write a duplicate `.app` or a misleading `.wad`.
- The source `.app` remains unchanged.

A modified installable WAD requires the correct forwarder content and valid title metadata, ticket, certificates, encrypted content and signatures. Merely writing the outer WAD container does not establish installability.

## HOME menu

Press **HOME** to open the WiiXplorer-inspired HOME overlay. The top and bottom artwork files are 768×112 pixels and use WiiXplorer's original left-aligned x=0 placement, extending beyond the 640×480 viewport. The 88×344 Wii Remote artwork uses WiiXplorer's original bottom alignment and y offset (rendered at y=368 on a 480px screen). The normal Wii pointer is drawn above the overlay.

## Build

```sh
make -C wii clean all
```

Output: `wii/boot.dol`.

## Diagnostics and navigation

- The Wii app appends diagnostics to `sd:/wcc.log`, falling back to `usb1:/wcc.log` when the SD log cannot be opened. It records directory scans, selected entries, pointer IR availability, HOME texture load details, and shutdown.
- In the browser, moving the Wii pointer over a visible row highlights it; D-pad navigation updates that same highlight. Pressing **A** activates the highlighted row even when the pointer is elsewhere or outside the visible list.
- D-pad Up from the first entry wraps to the last entry; Down from the last wraps to the first.
- Hold **A** while pointing at the scrollbar thumb to drag it. Pressing **A** on the scrollbar track jumps the list to that position without opening a file.
- `wcc.log` includes `[WARN]` and `[ERROR]` entries for renderer validation failures, plus texture dimensions, tile dimensions, formats, and first draw coordinates. The shutdown line includes warning/error totals.
- The workflow stepper identifies target selection, banner selection, output path, and creation on each applicable browser/detail/export screen. File types and Homebrew/project folders have distinct icons.
- Press **2** in the main browser to open About; press **2** or **B** to return to browsing.
- Selecting a PNG opens an image preview; press **B** to close it.
- The output-path keyboard checks the `sd:/` / `usb1:/` prefix and `.wad` suffix while you type, and keeps the keyboard open until the format is valid. This validates the path format only; it does not imply that WAD export is implemented.
- Long filenames are truncated in the list, with the selected filename shown in the footer.

## Controls

- D-pad Up/Down: select entries
- A: open a folder / inspect an app / select the Homebrew target / choose banner `.app` / attempt WAD export (currently reports the implementation limitation)
- B: go up one folder or return to the previous screen
- 1: switch SD/USB in the browser; switch Wii/vWii on the WAD screen
- +: toggle hidden files
- 2: open/close About from the main browser
- HOME: open the HOME menu overlay
