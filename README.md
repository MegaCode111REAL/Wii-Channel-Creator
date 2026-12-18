# Wii Channel Creator

A desktop media-preparation tool and native Wii SD/USB project browser.

## Repository layout

- `desktop/` — Python/Tkinter desktop application and project validation/export tools.
- `devInit.py` — cross-platform Python virtual-environment bootstrapper.
- `wii/` — native devkitPPC/libogc application with a GRRLIB interface.
- `scripts/` — Homebrew Channel icon generation and correctly rooted ZIP packaging.
- `tests/` — project-manifest and export tests.
- `release/` — Homebrew Channel package staging and release instructions.

## Desktop setup (macOS, Windows and Linux)

Python 3.10+, Tkinter, FFmpeg and FFprobe are required. The application itself uses the Python standard library; PyInstaller is installed from `requirements.txt` for optional desktop packaging.

From the repository root:

- macOS / Linux: `python3 devInit.py --launch`
- Windows: `py devInit.py --launch`

The bootstrapper creates `.venv`, installs Python requirements into it, and checks Tkinter, FFmpeg and FFprobe. On macOS, Homebrew can install FFmpeg with `brew install ffmpeg`. If Tkinter is missing, install a Python distribution that includes Tk support; Tkinter is not a pip package.

Useful setup options:

- `python3 devInit.py --check-only` — check the current Python and media tools without changing the environment.
- `python3 devInit.py --check-wii` — also check devkitPPC and GRRLIB.
- `python3 devInit.py --force-venv` — recreate the local environment.
- `python3 devInit.py --no-install` — create/check the environment without pip installation.

The desktop app accepts separate optional banner video, icon video and audio inputs. It prepares PNG frame sequences and PCM WAV audio in a project folder. The **Validate** and **Export ZIP** controls check the project manifest and create a portable source-assets archive. **Build 00000000.app** validates supplied IMD5-wrapped banner/icon/sound files and packages them into an IMET + U8 channel banner container. **Inspect WAD** checks the outer section table and alignment. **Pack WAD** assembles user-supplied certificate-chain, ticket, TMD and encrypted-content sections into an aligned outer container, with an optional footer. It does not create or alter signatures, tickets, TMDs, title keys or encrypted content.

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

The native app currently provides a graphical SD/USB browser with a Wii Remote pointer, folder navigation, scrolling, PNG image preview, and recognition of project folders (`project.json`) and Homebrew app folders (`boot.dol`).

## Downloading the macOS desktop app

The macOS Actions artifact contains both `WiiChannelCreator.app.zip` and `WiiChannelCreator-macOS.dmg` (inside GitHub's outer artifact ZIP). For the ZIP option, extract `WiiChannelCreator.app.zip`: it should produce one item named `WiiChannelCreator.app`. Move that app to Applications and open it. Do not open or move the inner `Contents` folder by itself. Alternatively, open the DMG and drag the app to Applications.

The app ZIP is created with macOS `ditto --keepParent` so the complete app bundle remains nested under `WiiChannelCreator.app/`. The workflow verifies that the ZIP contains `WiiChannelCreator.app/Contents/Info.plist`, and separately mounts and verifies the DMG and its executable.

## Homebrew Channel / Open Shop Channel package

A release archive has one app directory at its root, named `WiiChannelCreator/`, with `boot.dol`, `meta.xml`, and `icon.png` (128×48 PNG). The extracted SD layout is `SD:/apps/WiiChannelCreator/{boot.dol,meta.xml,icon.png}`. The release workflow compiles the DOL and creates this package structure.

## Important implementation boundaries

Prepared PNG frames and WAV audio are source assets, not Wii channel files. Real channel banners require valid U8/IMET archives, TPL textures, BRLYT/BRLAN layout/animation data and the correct sound container. The desktop app still does **not** convert prepared PNG/WAV media directly into valid BRLYT/BRLAN layouts, TPL textures, or the required banner/icon animation files; those must be supplied as valid banner.bin and icon.bin inputs. The new 00000000.app builder only wraps user-supplied valid components with IMET/U8. Its WAD assembler only packages user-supplied sections; it does not create or verify signatures, tickets, TMDs or encrypted content, so installability is not established. The project does not install channels or write to NAND.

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
