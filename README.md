# Wii Channel Creator

A desktop channel-asset builder and native Wii forwarder-channel creator.

## Repository layout

- `desktop/` — Python/Tkinter desktop application and channel-asset tools.
- `devInit.py` — cross-platform Python environment bootstrapper.
- `wii/` — native devkitPPC/libogc application with a GRRLIB interface.
- `scripts/` — Homebrew Channel icon generation and packaging tools.
- `tests/` — project, WAD and Wii UI regression tests.

## Desktop application

Python 3.10+ and Tkinter are required. FFmpeg is supplied by the `imageio-ffmpeg` Python wheel. From the repository root:

- macOS / Linux: `python3 devInit.py --launch`
- Windows: `py devInit.py --launch`

The desktop application generates `meta/banner.bin`, `meta/icon.bin`, `meta/sound.bin`, and the IMET/U8 `00000000.app` banner-content file. That `.app` contains the channel's banner, icon, sound and title metadata. It is the input to the Wii app, not a WAD and not the Wii app's output.

### Desktop wizard controls and feedback

- Click any completed step in the progress row to return to it; future steps stay locked until validation succeeds.
- `Alt+Left` / `Ctrl+Left` or `Escape` goes back. `Alt+Right` / `Ctrl+Right` advances after validation.
- File pickers show whether a selected file exists. The optional audio step has a **Clear** control.
- The channel-title field shows its 42-character limit. The output-folder field indicates whether the folder exists or will be created.
- During a build, the status line reports the current processing stage.

## Intended Wii workflow

1. Desktop: build the channel assets and generate `00000000.app`.
2. Transfer that `.app` to the Wii's SD/USB storage.
3. Wii app: select a Homebrew executable as the forwarder target.
4. Wii app: select the desktop-generated `.app` as the banner-content input.
5. Choose Wii or vWii and an output path ending in `.wad`.
6. Wii app: combine the banner content with the matching forwarder template and produce the WAD.

**Current limitation:** the Wii app validates the `.app` input and accepts a `.wad` output path, but WAD generation is not yet implemented. The repository does not currently contain the required Wii/vWii forwarder WAD templates or a completed retarget/signing implementation. The app reports this instead of copying `.app` to `.app` or writing a misleading WAD.

## Native Wii build

Install devkitPro's Wii toolchain, libogc, GRRLIB and its required Wii portlibs, then run:

```sh
make -C wii clean all
```

The release workflow builds `wii/boot.dol` and packages it for the Homebrew Channel.

## Testing

```sh
python3 -m py_compile devInit.py desktop/main.py desktop/project_tools.py desktop/channel_assets.py desktop/wad_tools.py desktop/banner_tools.py scripts/make_hbb_icon.py scripts/package_hbb.py
python3 -m unittest discover -s tests -v
```

CI verifies compilation and packaging. Wii graphics, HOME-menu interactions and WAD output still require emulator or physical-console verification.
