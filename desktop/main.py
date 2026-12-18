#!/usr/bin/env python3
"""Step-by-step Wii channel banner creator."""
from __future__ import annotations

import json
import os
import platform
import re
import shutil
import subprocess
import threading
import tkinter as tk
from datetime import datetime, timezone
from pathlib import Path
from tkinter import filedialog, messagebox, simpledialog, ttk

from banner_tools import BannerBuildError, build_channel_banner_app
from channel_assets import (
    ChannelAssetError,
    build_animated_icon_bin,
    build_banner_bin,
    build_sound_bin_from_pcm,
    build_static_icon_bin,
)
from wad_tools import WadError, assemble_wad, format_report, inspect_wad


BG = "#dceff8"
NAVY = "#075582"
BLUE = "#168fca"
PALE = "#eff8fc"
TEXT = "#23465b"
MUTED = "#638397"
WHITE = "#ffffff"
BORDER = "#b5d7e8"
STEP_NAMES = ("Banner", "Icon", "Sound", "Channel", "Build")
AUDIO_SECONDS = 3
AUDIO_RATE = 32000


def find_tool(name: str) -> str | None:
    """Find the bundled FFmpeg first, then optionally use a system executable.

    imageio-ffmpeg ships a platform-specific FFmpeg binary inside its wheel,
    so ordinary desktop use does not depend on Homebrew or administrator access.
    """
    if name == "ffmpeg":
        try:
            import imageio_ffmpeg
            bundled = imageio_ffmpeg.get_ffmpeg_exe()
            if bundled and Path(bundled).is_file() and os.access(bundled, os.X_OK):
                return bundled
        except (ImportError, RuntimeError, OSError):
            pass
    return shutil.which(name)


def safe_folder_name(value: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9._ -]+", "", value).strip(" .")
    cleaned = re.sub(r"\s+", "-", cleaned)
    return (cleaned[:48] or "My-Wii-Channel")


class Creator:
    def __init__(self, root: tk.Tk):
        self.root = root
        root.title("Wii Channel Creator")
        root.geometry("900x660")
        root.minsize(760, 600)
        root.configure(bg=BG)

        self.banner = tk.StringVar()
        self.icon = tk.StringVar()
        self.audio = tk.StringVar()
        self.title = tk.StringVar(value="My Channel")
        self.output = tk.StringVar(value=str(Path.home() / "WiiChannelProjects"))
        self.status = tk.StringVar(value="Ready")
        self.step = 0
        self.busy = False

        self._style()
        self._build_shell()
        self._show_step()
        self._check_tools()

    def _style(self):
        style = ttk.Style()
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        style.configure(
            "Wii.TButton", font=("Arial", 10, "bold"), foreground=NAVY,
            background=WHITE, bordercolor=BORDER, padding=(14, 9),
        )
        style.map(
            "Wii.TButton",
            background=[("active", "#d7effc"), ("disabled", "#e8eef1")],
            foreground=[("disabled", "#8ca1ad")],
        )
        style.configure(
            "Primary.Wii.TButton", font=("Arial", 11, "bold"),
            foreground=WHITE, background=BLUE, bordercolor=BLUE, padding=(18, 10),
        )
        style.map("Primary.Wii.TButton", background=[("active", "#087bb6")])
        style.configure(
            "Wii.Horizontal.TProgressbar",
            troughcolor="#c9e2ef", background=BLUE, thickness=8,
        )

    def _build_shell(self):
        header = tk.Frame(self.root, bg=NAVY, padx=28, pady=17)
        header.pack(fill="x")
        tk.Label(
            header, text="Wii Channel Creator", bg=NAVY, fg=WHITE,
            font=("Arial", 24, "bold"),
        ).pack(anchor="w")
        tk.Label(
            header, text="Create real Wii Menu banner content from your own media",
            bg=NAVY, fg="#d9f2ff", font=("Arial", 10),
        ).pack(anchor="w", pady=(4, 0))

        self.step_bar = tk.Frame(self.root, bg=BG, padx=28, pady=18)
        self.step_bar.pack(fill="x")

        self.card = tk.Frame(
            self.root, bg=WHITE, padx=28, pady=25,
            highlightbackground=BORDER, highlightthickness=1,
        )
        self.card.pack(fill="both", expand=True, padx=28, pady=(0, 12))

        self.progress = ttk.Progressbar(
            self.root, mode="indeterminate", style="Wii.Horizontal.TProgressbar",
        )
        self.progress.pack(fill="x", padx=28, pady=(0, 8))

        footer = tk.Frame(self.root, bg=BG, padx=28, pady=10)
        footer.pack(fill="x")
        tk.Label(footer, textvariable=self.status, bg=BG, fg=MUTED).pack(side="left")
        ttk.Button(
            footer, text="Advanced WAD tools…", style="Wii.TButton",
            command=self._open_tools,
        ).pack(side="right")

    def _draw_step_bar(self):
        for child in self.step_bar.winfo_children():
            child.destroy()
        for index, name in enumerate(STEP_NAMES):
            active = index == self.step
            complete = index < self.step
            color = BLUE if active else ("#72b9d9" if complete else "#b7d5e4")
            item = tk.Frame(self.step_bar, bg=BG)
            item.pack(side="left", expand=True, fill="x")
            dot = tk.Canvas(item, width=28, height=28, bg=BG, highlightthickness=0)
            dot.pack()
            dot.create_oval(2, 2, 26, 26, fill=color, outline="")
            dot.create_text(14, 14, text=str(index + 1), fill=WHITE, font=("Arial", 10, "bold"))
            tk.Label(
                item, text=name, bg=BG, fg=NAVY if active else MUTED,
                font=("Arial", 9, "bold" if active else "normal"),
            ).pack(pady=(3, 0))

    def _show_step(self):
        self._draw_step_bar()
        for child in self.card.winfo_children():
            child.destroy()

        headings = [
            ("Choose your banner video", "This is the wide animated scene shown when the channel is selected."),
            ("Choose your channel icon", "The icon appears as the channel tile in the Wii Menu."),
            ("Choose the channel sound", "Audio is optional. If omitted, the banner video's audio is used; otherwise silence is generated."),
            ("Name your channel", "Choose the English title and where the finished channel files should be saved."),
            ("Review and build", "The app will generate banner.bin, icon.bin, sound.bin and 00000000.app."),
        ]
        heading, subtitle = headings[self.step]
        tk.Label(
            self.card, text=heading, bg=WHITE, fg=NAVY,
            font=("Arial", 21, "bold"),
        ).pack(anchor="w")
        tk.Label(
            self.card, text=subtitle, bg=WHITE, fg=TEXT,
            font=("Arial", 10), wraplength=740, justify="left",
        ).pack(anchor="w", pady=(7, 22))

        if self.step == 0:
            self._file_picker(
                "Banner video", self.banner, self._pick_banner,
                "MP4, MOV, MKV, AVI, WebM or M4V",
            )
            self._info(
                "Automatic processing",
                "The first 8 seconds are used. The video is sampled at 1.5 frames per second, "
                "centre-cropped to 4:3 and resized for the Wii Menu. No manual trimming or resizing is needed.",
            )
        elif self.step == 1:
            self._file_picker(
                "Icon image or video", self.icon, self._pick_icon,
                "PNG, JPG, BMP, GIF, MP4, MOV, MKV, AVI, WebM or M4V",
            )
            self._info(
                "Automatic processing",
                "Images become a static icon. Videos use up to two frames. The result is centre-cropped "
                "to 4:3 and converted to Wii TPL texture data.",
            )
        elif self.step == 2:
            self._file_picker(
                "Audio file (optional)", self.audio, self._pick_audio,
                "WAV, MP3, OGG, FLAC, M4A or AAC",
            )
            self._info(
                "Automatic processing",
                "The first 3 seconds are converted to mono 32 kHz audio and Wii DSP-ADPCM/BNS. "
                "If you leave this blank, audio is taken from the banner video when available.",
            )
        elif self.step == 3:
            self._field_label("Channel title")
            tk.Entry(
                self.card, textvariable=self.title, font=("Arial", 12),
                relief="solid", bd=1,
            ).pack(fill="x", ipady=8, pady=(0, 18))
            self._field_label("Save finished project in")
            row = tk.Frame(self.card, bg=WHITE)
            row.pack(fill="x")
            tk.Entry(
                row, textvariable=self.output, font=("Arial", 10),
                relief="solid", bd=1,
            ).pack(side="left", fill="x", expand=True, ipady=8, padx=(0, 8))
            ttk.Button(
                row, text="Browse…", style="Wii.TButton",
                command=self._pick_output,
            ).pack(side="right")
            self._info(
                "What gets created",
                "A project folder containing the three Wii channel components, the finished "
                "00000000.app banner content, source frames, and a project manifest.",
            )
        else:
            self._review()

        nav = tk.Frame(self.card, bg=WHITE)
        nav.pack(side="bottom", fill="x", pady=(24, 0))
        if self.step > 0:
            ttk.Button(
                nav, text="← Back", style="Wii.TButton",
                command=self._back,
            ).pack(side="left")
        if self.step < 4:
            ttk.Button(
                nav, text="Next →", style="Primary.Wii.TButton",
                command=self._next,
            ).pack(side="right")
        else:
            self.build_button = ttk.Button(
                nav, text="Build Wii Channel", style="Primary.Wii.TButton",
                command=self._build,
            )
            self.build_button.pack(side="right")

    def _field_label(self, value: str):
        tk.Label(
            self.card, text=value, bg=WHITE, fg=NAVY,
            font=("Arial", 10, "bold"),
        ).pack(anchor="w", pady=(0, 7))

    def _file_picker(self, label: str, variable: tk.StringVar, callback, detail: str):
        self._field_label(label)
        row = tk.Frame(self.card, bg=WHITE)
        row.pack(fill="x")
        tk.Entry(
            row, textvariable=variable, font=("Arial", 10),
            relief="solid", bd=1,
        ).pack(side="left", fill="x", expand=True, ipady=8, padx=(0, 8))
        ttk.Button(
            row, text="Choose file…", style="Wii.TButton", command=callback,
        ).pack(side="right")
        tk.Label(
            self.card, text=detail, bg=WHITE, fg=MUTED,
            font=("Arial", 9),
        ).pack(anchor="w", pady=(6, 0))

    def _info(self, title: str, body: str):
        box = tk.Frame(self.card, bg=PALE, padx=16, pady=13,
                       highlightbackground="#d1e7f2", highlightthickness=1)
        box.pack(fill="x", pady=(26, 0))
        tk.Label(
            box, text=title, bg=PALE, fg=NAVY,
            font=("Arial", 10, "bold"),
        ).pack(anchor="w")
        tk.Label(
            box, text=body, bg=PALE, fg=TEXT, wraplength=690,
            justify="left", font=("Arial", 9),
        ).pack(anchor="w", pady=(5, 0))

    def _review(self):
        rows = [
            ("Banner video", self.banner.get().strip()),
            ("Icon", self.icon.get().strip()),
            ("Audio", self.audio.get().strip() or "Use banner audio, or silence if unavailable"),
            ("Channel title", self.title.get().strip()),
            ("Output folder", self.output.get().strip()),
        ]
        for label, value in rows:
            line = tk.Frame(self.card, bg=WHITE)
            line.pack(fill="x", pady=6)
            tk.Label(
                line, text=label, bg=WHITE, fg=MUTED, width=16,
                anchor="w", font=("Arial", 9, "bold"),
            ).pack(side="left")
            tk.Label(
                line, text=value, bg=WHITE, fg=TEXT, anchor="w",
                wraplength=550, justify="left", font=("Arial", 9),
            ).pack(side="left", fill="x", expand=True)
        self._info(
            "Important Wii format note",
            "00000000.app is the channel's banner/content file, not a complete installable WAD. "
            "This app creates the banner, icon, sound and IMET/U8 container. It does not create "
            "or sign tickets, title metadata or encrypted WAD content, and it never writes to Wii NAND.",
        )

    def _pick_banner(self):
        path = filedialog.askopenfilename(
            title="Choose banner video",
            filetypes=[("Video files", "*.mp4 *.mov *.mkv *.avi *.webm *.m4v"), ("All files", "*.*")],
        )
        if path:
            self.banner.set(path)

    def _pick_icon(self):
        path = filedialog.askopenfilename(
            title="Choose channel icon image or video",
            filetypes=[
                ("Images and videos", "*.png *.jpg *.jpeg *.bmp *.gif *.mp4 *.mov *.mkv *.avi *.webm *.m4v"),
                ("Image files", "*.png *.jpg *.jpeg *.bmp *.gif"),
                ("Video files", "*.mp4 *.mov *.mkv *.avi *.webm *.m4v"),
                ("All files", "*.*"),
            ],
        )
        if path:
            self.icon.set(path)

    def _pick_audio(self):
        path = filedialog.askopenfilename(
            title="Choose channel audio",
            filetypes=[("Audio files", "*.wav *.mp3 *.ogg *.flac *.m4a *.aac"), ("All files", "*.*")],
        )
        if path:
            self.audio.set(path)

    def _pick_output(self):
        path = filedialog.askdirectory(title="Choose project output folder")
        if path:
            self.output.set(path)

    def _check_tools(self):
        ffmpeg = find_tool("ffmpeg")
        self.status.set("Bundled FFmpeg detected · Ready" if ffmpeg else "FFmpeg unavailable · Run devInit.py to install it")

    def _next(self):
        if self.step == 0 and not self._validate_file(self.banner.get(), "Choose a banner video first."):
            return
        if self.step == 1 and not self._validate_file(self.icon.get(), "Choose an icon image or video first."):
            return
        if self.step == 2 and self.audio.get().strip() and not self._validate_file(self.audio.get(), "The selected audio file was not found."):
            return
        if self.step == 3:
            title = self.title.get().strip()
            if not title:
                messagebox.showerror("Channel title", "Enter a channel title.")
                return
            if len(title) > 42 or any(ord(char) < 0x20 for char in title):
                messagebox.showerror("Channel title", "The Wii channel title must be 1–42 characters and contain no control characters.")
                return
            if not self.output.get().strip():
                messagebox.showerror("Output folder", "Choose an output folder.")
                return
        self.step = min(4, self.step + 1)
        self._show_step()

    def _back(self):
        self.step = max(0, self.step - 1)
        self._show_step()

    @staticmethod
    def _validate_file(value: str, error: str) -> bool:
        path = Path(value.strip()).expanduser()
        if not value.strip() or not path.is_file():
            messagebox.showerror("Missing file", error)
            return False
        return True

    @staticmethod
    def _run(args: list[str], *, binary: bool = False) -> bytes:
        result = subprocess.run(args, capture_output=True, text=not binary)
        if result.returncode:
            detail = result.stderr if isinstance(result.stderr, str) else result.stderr.decode("utf-8", "replace")
            raise RuntimeError((detail or "FFmpeg failed")[-1800:])
        return result.stdout if binary else b""

    def _extract_video_frames(self, source: str, folder: Path, *, banner: bool):
        folder.mkdir(parents=True, exist_ok=True)
        if banner:
            filters = "fps=1.5,scale=128:96:force_original_aspect_ratio=increase,crop=128:96"
            duration, maximum = "8", "12"
        else:
            filters = "fps=1,scale=128:96:force_original_aspect_ratio=increase,crop=128:96"
            duration, maximum = "2", "2"
        self._run([
            find_tool("ffmpeg"), "-hide_banner", "-loglevel", "error", "-y",
            "-i", source, "-t", duration, "-vf", filters, "-frames:v", maximum,
            str(folder / "frame_%02d.png"),
        ])
        frames = sorted(folder.glob("frame_*.png"))
        if not frames:
            raise RuntimeError(f"FFmpeg could not extract any frames from {Path(source).name}.")
        return frames

    def _extract_audio(self, source: str | None, *, strict: bool) -> bytes:
        if source:
            result = subprocess.run([
                find_tool("ffmpeg"), "-hide_banner", "-loglevel", "error",
                "-y", "-i", source, "-t", str(AUDIO_SECONDS), "-vn",
                "-ac", "1", "-ar", str(AUDIO_RATE), "-f", "s16le",
                "-acodec", "pcm_s16le", "pipe:1",
            ], capture_output=True)
            if result.returncode == 0 and result.stdout:
                return result.stdout
            if strict:
                message = result.stderr.decode("utf-8", "replace")[-1200:]
                raise RuntimeError("Could not convert the selected audio file:\n" + message)
        # A valid silent BNS stream keeps sound.bin present even when the
        # selected banner video has no audio track.
        return bytes(AUDIO_RATE * AUDIO_SECONDS * 2)

    def _build(self):
        if self.busy:
            return
        if not find_tool("ffmpeg"):
            messagebox.showerror("FFmpeg unavailable", "Run devInit.py to install the bundled FFmpeg dependency, then reopen Wii Channel Creator.")
            return
        if not self._validate_file(self.banner.get(), "Choose a banner video first."):
            return
        if not self._validate_file(self.icon.get(), "Choose an icon image or video first."):
            return
        title = self.title.get().strip()
        if not title or len(title) > 42:
            messagebox.showerror("Channel title", "Enter a title between 1 and 42 characters.")
            return
        self.busy = True
        self.build_button.configure(state="disabled")
        self.progress.start(12)
        self.status.set("Building Wii channel assets…")
        args = (
            self.banner.get().strip(), self.icon.get().strip(),
            self.audio.get().strip(), title, self.output.get().strip(),
        )
        threading.Thread(target=self._worker, args=args, daemon=True).start()

    def _worker(self, banner: str, icon: str, audio: str, title: str, output: str):
        project = None
        try:
            base = Path(output).expanduser()
            base.mkdir(parents=True, exist_ok=True)
            stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
            project = base / f"{safe_folder_name(title)}-{stamp}"
            project.mkdir()
            meta = project / "meta"
            meta.mkdir()
            banner_frames = self._extract_video_frames(banner, project / "banner_frames", banner=True)
            build_banner_bin(banner_frames, meta / "banner.bin")

            icon_path = Path(icon)
            if icon_path.suffix.lower() in {".mp4", ".mov", ".mkv", ".avi", ".webm", ".m4v"}:
                icon_frames = self._extract_video_frames(icon, project / "icon_frames", banner=False)
                build_animated_icon_bin(icon_frames, meta / "icon.bin")
            else:
                build_static_icon_bin(icon_path, meta / "icon.bin")

            chosen_audio = audio or banner
            pcm = self._extract_audio(chosen_audio, strict=bool(audio))
            build_sound_bin_from_pcm(pcm, meta / "sound.bin", sample_rate=AUDIO_RATE)

            app_path = build_channel_banner_app(meta, project / "00000000.app", title)
            manifest = {
                "format": "wii-channel-creator-project",
                "schema_version": 2,
                "created_utc": datetime.now(timezone.utc).isoformat(),
                "project_name": project.name,
                "channel_title": title,
                "inputs": {
                    "banner_video": Path(banner).name,
                    "icon_source": Path(icon).name,
                    "audio_source": Path(audio).name if audio else ("banner video audio or generated silence"),
                },
                "processing": {
                    "banner": "up to 8 seconds, 1.5 fps, centre-cropped 4:3, 128x96 RGB5A3 TPL",
                    "icon": "static image or up to 2 video frames, centre-cropped 4:3, 128x96 RGB5A3 TPL",
                    "sound": "up to 3 seconds, mono 32 kHz, DSP-ADPCM BNS",
                },
                "outputs": {
                    "banner": "meta/banner.bin",
                    "icon": "meta/icon.bin",
                    "sound": "meta/sound.bin",
                    "channel_banner_content": "00000000.app",
                },
                "status": "channel-banner-content-built-not-installable-wad",
            }
            (project / "project.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
            (project / "README.txt").write_text(
                "Wii Channel Creator output\n"
                "==========================\n\n"
                "meta/banner.bin, meta/icon.bin and meta/sound.bin are generated Wii channel components.\n"
                "00000000.app is the IMET/U8 channel banner content container.\n\n"
                "This is not a complete installable WAD. A WAD also requires valid title metadata,\n"
                "ticket, certificates and encrypted content. This app does not sign or install titles.\n",
                encoding="utf-8",
            )
            self.root.after(0, lambda: self._done(project, app_path))
        except Exception as exc:
            self.root.after(0, lambda message=str(exc): self._error(message))

    def _done(self, project: Path, app_path: Path):
        self.busy = False
        self.progress.stop()
        self.status.set("Built: " + project.name)
        messagebox.showinfo(
            "Wii channel content created",
            f"Successfully generated and verified:\n\n"
            f"banner.bin\nicon.bin\nsound.bin\n00000000.app\n\n"
            f"Saved in:\n{project}\n\n"
            "This is Wii channel banner content, not a complete installable WAD.",
        )
        try:
            if platform.system() == "Darwin":
                subprocess.Popen(["open", str(project)])
            elif os.name == "nt":
                os.startfile(project)
            elif shutil.which("xdg-open"):
                subprocess.Popen(["xdg-open", str(project)])
        except Exception:
            pass

    def _error(self, message: str):
        self.busy = False
        self.progress.stop()
        self.status.set("Build failed")
        if self.step == 4 and hasattr(self, "build_button"):
            self.build_button.configure(state="normal")
        messagebox.showerror("Wii channel build failed", message)

    def _open_tools(self):
        window = tk.Toplevel(self.root)
        window.title("Advanced WAD tools")
        window.geometry("470x310")
        window.configure(bg=BG)
        tk.Label(
            window, text="Advanced WAD tools", bg=BG, fg=NAVY,
            font=("Arial", 18, "bold"),
        ).pack(anchor="w", padx=22, pady=(20, 6))
        tk.Label(
            window,
            text="These tools inspect or assemble existing WAD sections. They do not create signatures or make a WAD installable.",
            bg=BG, fg=TEXT, wraplength=420, justify="left",
        ).pack(anchor="w", padx=22, pady=(0, 16))
        ttk.Button(
            window, text="Inspect a WAD…", style="Wii.TButton",
            command=self._inspect_wad,
        ).pack(fill="x", padx=22, pady=5)
        ttk.Button(
            window, text="Assemble existing WAD sections…", style="Wii.TButton",
            command=self._assemble_wad,
        ).pack(fill="x", padx=22, pady=5)
        ttk.Button(
            window, text="Close", style="Wii.TButton",
            command=window.destroy,
        ).pack(anchor="e", padx=22, pady=(12, 0))

    def _inspect_wad(self):
        filename = filedialog.askopenfilename(
            title="Inspect a Wii WAD",
            filetypes=[("Wii WAD files", "*.wad"), ("All files", "*.*")],
        )
        if not filename:
            return
        try:
            messagebox.showinfo("WAD inspection", format_report(inspect_wad(Path(filename))))
        except (WadError, OSError) as exc:
            messagebox.showerror("WAD inspection failed", str(exc))

    def _assemble_wad(self):
        messagebox.showwarning(
            "Existing signed sections required",
            "This only assembles sections you already have. It does not create or alter a ticket, "
            "TMD, title key, signatures or encrypted content. A structurally valid WAD is not "
            "necessarily installable.",
        )
        prompts = [
            ("Certificate chain", [("Certificate files", "*.cert *.bin"), ("All files", "*.*")]),
            ("Ticket section", [("Ticket files", "*.tik *.bin"), ("All files", "*.*")]),
            ("Title metadata (TMD)", [("TMD files", "*.tmd *.bin"), ("All files", "*.*")]),
            ("Encrypted content section", [("Content files", "*.app *.bin"), ("All files", "*.*")]),
        ]
        sections = []
        for label, kinds in prompts:
            filename = filedialog.askopenfilename(title=f"Choose {label}", filetypes=kinds)
            if not filename:
                return
            sections.append(Path(filename))
        destination = filedialog.asksaveasfilename(
            title="Save assembled WAD container", defaultextension=".wad",
            filetypes=[("Wii WAD files", "*.wad")],
        )
        if not destination:
            return
        try:
            result = assemble_wad(
                sections[0], sections[1], sections[2], sections[3], Path(destination),
            )
            messagebox.showinfo(
                "WAD container assembled",
                f"Created: {result}\n\nSignatures were neither created nor verified. "
                "This does not establish that the WAD is installable.",
            )
        except (WadError, OSError) as exc:
            messagebox.showerror("WAD assembly failed", str(exc))


if __name__ == "__main__":
    root = tk.Tk()
    Creator(root)
    root.mainloop()
