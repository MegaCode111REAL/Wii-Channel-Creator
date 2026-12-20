# Wii Channel Creator

A cross-platform desktop channel-asset builder and native Wii forwarder-channel creator.

## Repository layout

- `desktop/` — Python/Tkinter desktop application and project validation/export tools.
- `devInit.py` — cross-platform Python virtual-environment bootstrapper.
- `wii/` — native devkitPPC/libogc application with a GRRLIB interface.
- `scripts/` — Homebrew Channel icon generation and correctly rooted ZIP packaging.
- `tests/` — project-manifest and export tests.
- `release/` — Homebrew Channel package staging and release instructions.

## Desktop setup (macOS, Windows and Linux)

Python 3.10+ and Tkinter are required. FFmpeg is supplied by the `imageio-ffmpeg` Python wheel, so no system FFmpeg or FFprobe installation is needed. PyInstaller and the other Python dependencies are installed from `requirements.txt`.

From the repository root:

- macOS / Linux: `python3 devInit.py --launch`
- Windows: `py devInit.py --launch`

The bootstrapper detects `uv` and uses it automatically to create `.venv` and install the requirements. If `uv` is not installed, it falls back to Python's built-in `venv` and `pip`. The `imageio-ffmpeg` wheel provides a platform-specific FFmpeg executable inside the environment; the desktop app resolves that executable directly and does not depend on Homebrew, `/opt/homebrew`, or a system PATH entry. If Tkinter is missing, use a Python distribution that includes Tk support; Tkinter is not a pip package.

Useful setup options:

- `python3 devInit.py --check-only` — check the current Python and media tools without changing the environment.
- `python3 devInit.py --check-wii` — also check devkitPPC and GRRLIB.
- `python3 devInit.py --force-venv` — recreate the local environment.
- `python3 devInit.py --no-install` — create/check the environment without installing requirements.

If you already have `uv`, the normal setup command is still `python3 devInit.py --launch`; the script will use `uv` automatically. You do not need to run `brew install ffmpeg`.

The desktop app is a five-step channel builder: choose a banner video, choose an icon image/video, choose optional audio, name the channel, then build. It automatically samples up to 8 seconds of banner video at 1.5 fps, centre-crops to 4:3 and creates RGB5A3 TPL textures plus BRLYT/BRLAN animation data. Icon video uses up to two frames; still images create a static icon. Audio is trimmed to 3 seconds, converted to mono 32 kHz DSP-ADPCM/BNS, and wrapped as a Wii sound component. The app generates and validates `meta/banner.bin`, `meta/icon.bin`, `meta/sound.bin`, then builds the IMET/U8 `00000000.app` banner-content container. Source frames and a project manifest are kept beside the outputs.

**Important:** `00000000.app` is channel banner/content data, not a complete installable WAD. The advanced **Inspect WAD** tool checks the outer section table and alignment. **Assemble existing WAD sections** only packages user-supplied certificate-chain, ticket, TMD and encrypted-content sections; it does not create or alter signatures, tickets, TMDs, title keys or encrypted content.

Command-line project checks are also available:

```bash
python3 desktop/project_tools.py validate /path/to/project
python3 desktop/project_tools.py export /path/to/project --output /path/to/project.zip
python3 desktop/banner_tools.py --meta-dir /path/to/meta --title "My Channel" --output 00000000.app
python3 desktop/wad_tools.py inspect /path/to/channel.wad
python3 desktop/wad_tools.py assemble --cert cert.bin --ticket ticket.bin --tmd title.tmd --content 00000000.app --output output.wad
```

## Native Wii build

Install devkitPro's Wii toolchain, libogc, GRRLIB and GRRLIB's required Wii portlibs. See [wii/README.md](wii/README.md) for the exact dependency list and build commands. Run `make` inside `wii/`.

The native app provides a graphical SD/USB browser with folder navigation, scrolling, PNG image preview, Homebrew target selection, `.app` banner selection, an editable WAD output path, and forwarder WAD creation. The selected IMET/U8 banner app is injected into the forwarder template; the content table, encrypted content and metadata are rebuilt for the new banner size. The app also includes the animated Wii hand pointer. The release workflow extracts eight frames from the repository's Windows ANI cursor (using the CUR file as a fallback) and embeds them into the Wii executable.

## Downloading the macOS desktop app

The macOS Actions artifact contains both `WiiChannelCreator.app.zip` and `WiiChannelCreator-macOS.dmg` (inside GitHub's outer artifact ZIP). For the ZIP option, extract `WiiChannelCreator.app.zip`: it should produce one item named `WiiChannelCreator.app`. Move that app to Applications and open it. Do not open or move the inner `Contents` folder by itself. Alternatively, open the DMG and drag the app to Applications.

The app ZIP is created with macOS `ditto --keepParent` so the complete app bundle remains nested under `WiiChannelCreator.app/`. The workflow verifies that the ZIP contains `WiiChannelCreator.app/Contents/Info.plist`, and separately mounts and verifies the DMG and its executable.

## Homebrew Channel / Open Shop Channel package

A release archive has one app directory at its root, named `WiiChannelCreator/`, with `boot.dol`, `meta.xml`, and `icon.png` (128×48 PNG). The extracted SD layout is `SD:/apps/WiiChannelCreator/{boot.dol,meta.xml,icon.png}`. The release workflow compiles the DOL and creates this package structure.

## Important implementation boundaries

The desktop app generates the channel's banner, icon and sound components from ordinary media and wraps them into `00000000.app`. The Wii app can inject that banner-content file into its Wii/vWii forwarder template and rebuild the WAD content section. WAD generation is not the same as installation: the app does not install channels or write to NAND. Custom metadata signatures are generated for the modified package; compatibility depends on the target console's installed software and the WAD installer used.

The Wii browser currently identifies Homebrew app folders but does not launch their DOL files. Wii game images are not treated as DOL executables and are not launched directly.

## UI and licensing

The native interface is an original Wii-inspired design using the MIT-licensed GRRLIB graphics library. WiiXplorer is a design/navigation reference only; this repository does not redistribute its GPL source or NeoRame's artwork. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Testing

Run the Python checks with:

```bash
python3 -m py_compile devInit.py desktop/main.py desktop/project_tools.py scripts/make_hbb_icon.py scripts/package_hbb.py
python3 -m unittest discover -s tests -v
```

The Wii binary and real-console behaviour still require a successful devkitPro build and testing on Dolphin or physical Wii hardware.

## License

GPL-3.0-or-later. See `LICENSE`.
