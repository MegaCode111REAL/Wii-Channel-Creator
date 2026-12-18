# Wii Channel Creator

Wii-inspired desktop channel-media authoring tool and Wii homebrew project browser.

## Repository layout

- `desktop/` — Python/Tkinter media preparation application.
- `wii/` — native devkitPPC/libogc application source.
- `release/` — Homebrew Channel package staging layout and release instructions.

## Homebrew Channel / Open Shop Channel format

A release archive must contain one app directory at its root, named `WiiChannelCreator/`, with `boot.dol`, `meta.xml`, and `icon.png` (128×48 PNG). The extracted SD card layout is `SD:/apps/WiiChannelCreator/{boot.dol,meta.xml,icon.png}`. Do not zip the repository root or put an extra wrapper directory around `WiiChannelCreator/`. The release workflow builds the DOL and assembles this exact package.

## Desktop requirements

Python 3.10+, Tkinter, FFmpeg and FFprobe on PATH. Run `python desktop/main.py`. The desktop tool takes independent optional banner video, icon video and audio inputs, then prepares PNG frame sequences and WAV audio in a project folder.

## Wii build

Install devkitPro's Wii toolchain and libogc. Run `make` in `wii/`. The current Wii app is a storage/project browser baseline; it does not yet generate WADs or write to NAND.

## Important format boundary

PNG frame sequences and WAV audio are not Wii channel files. Real channels require correctly built U8/IMET, TPL, BRLYT/BRLAN and audio assets. WAD authoring is not enabled, and this tool never claims loose media is an installable channel.

## UI inspiration and licensing

WiiXplorer (Dimok and contributors) is the primary Wii UI/navigation reference; it is GPL-licensed and its graphics are credited to NeoRame. This repository currently implements its own Wii-inspired UI and does not redistribute WiiXplorer artwork or Nintendo assets. libwiigui is a candidate for native GUI integration; its license and notices must be preserved if code is incorporated.

References: https://github.com/niuus/wiixplorer · https://wiibrew.org/wiki/WiiXplorer · https://wiibrew.org/wiki/Homebrew_Channel · https://wiibrew.org/wiki/Homebrew_Browser

## License

GPL-3.0-or-later. See `LICENSE`.
