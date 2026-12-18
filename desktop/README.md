# Desktop channel creator

Run from the repository root with `python3 devInit.py --launch`, or from this folder with `python main.py`.

Requires Python 3.10+, Tkinter and the Python packages in the repository's `requirements.txt`. `imageio-ffmpeg` supplies its own FFmpeg executable; Homebrew and a system FFmpeg installation are not required. The root `devInit.py` script uses `uv` automatically when available.

The desktop app is a five-step wizard:

1. Choose a banner video. The first 8 seconds are sampled at 1.5 fps, centre-cropped to 4:3 and encoded as Wii RGB5A3 TPL textures with BRLYT/BRLAN animation.
2. Choose a still icon image or a short video. Still images create a static icon; video uses up to two frames.
3. Choose optional audio. The first 3 seconds are converted to mono 32 kHz DSP-ADPCM/BNS. If no audio is selected, the banner video's audio is used when available; otherwise a silent sound component is generated.
4. Set the channel title and output folder.
5. Build the Wii channel assets and the IMET/U8 `00000000.app` banner-content file.

Each output project contains `meta/banner.bin`, `meta/icon.bin`, `meta/sound.bin`, `00000000.app`, the extracted source frames and `project.json`.

`00000000.app` is not a complete installable WAD. The app does not create title tickets, TMDs, certificates, signatures or encrypted content, and it does not install anything or write to Wii NAND. Advanced WAD tools only inspect or assemble existing sections.
