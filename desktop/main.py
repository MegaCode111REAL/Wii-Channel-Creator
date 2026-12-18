#!/usr/bin/env python3
"""Wii-inspired desktop media preparation utility."""
from __future__ import annotations
import json
import os
import platform
import shutil
import subprocess
import threading
import tkinter as tk
from datetime import datetime, timezone
from pathlib import Path
from tkinter import filedialog, messagebox, simpledialog, ttk
from project_tools import ProjectError, export_project, validate_project
from wad_tools import WadError, assemble_wad, format_report, inspect_wad
from banner_tools import BannerBuildError, build_channel_banner_app, build_sound_bin

def find_tool(name: str) -> str | None:
    """Find media tools even when a macOS GUI app has a reduced Finder PATH."""
    found = shutil.which(name)
    if found:
        return found
    if platform.system() == "Darwin":
        for folder in ("/opt/homebrew/bin", "/usr/local/bin", "/opt/local/bin"):
            candidate = Path(folder) / name
            if candidate.is_file() and os.access(candidate, os.X_OK):
                return str(candidate)
    return None


BG, BLUE, NAVY, TEXT, WHITE = "#eaf5fb", "#168acb", "#07558b", "#23445b", "#ffffff"

class Creator:
    def __init__(self, root: tk.Tk):
        self.root = root
        root.title("Wii Channel Creator")
        root.geometry("960x680")
        root.minsize(800, 600)
        root.configure(bg=BG, cursor="hand2")
        self.banner = tk.StringVar()
        self.icon = tk.StringVar()
        self.audio = tk.StringVar()
        self.output = tk.StringVar(value=str(Path.home() / "WiiChannelProjects"))
        self.status = tk.StringVar(value="Ready")
        self._style()
        self._ui()
        self._check()

    def _style(self):
        style = ttk.Style()
        try: style.theme_use("clam")
        except tk.TclError: pass
        style.configure("Wii.TButton", font=("Arial", 10, "bold"), foreground=NAVY,
                        background=WHITE, bordercolor="#9dcde7", padding=(14, 8))
        style.map("Wii.TButton", background=[("active", "#d7effc")])
        style.configure("Wii.Horizontal.TProgressbar", troughcolor="#d2e7f2", background=BLUE)

    def _ui(self):
        header = tk.Frame(self.root, bg=BG, padx=28, pady=18); header.pack(fill="x")
        tk.Label(header, text="Wii Channel Creator", bg=BG, fg=NAVY,
                 font=("Arial", 25, "bold")).pack(anchor="w")
        tk.Label(header, text="Prepare media assets for your own Wii channel",
                 bg=BG, fg=TEXT).pack(anchor="w", pady=(4, 0))
        tiles = tk.Canvas(self.root, bg=BG, height=120, highlightthickness=0)
        tiles.pack(fill="x", padx=28)
        for n, (label, detail, glyph) in enumerate([
            ("BANNER", "Video frames", "▶"), ("ICON", "Channel tile", "▣"),
            ("SOUND", "Audio track", "♫"), ("PROJECT", "Export folder", "✓")]):
            x = 8 + n * 225
            tiles.create_rectangle(x+3, 8, x+207, 106, fill="#c5dce8", outline="")
            tiles.create_rectangle(x, 4, x+203, 102, fill=WHITE, outline="#acd1e5", width=2)
            tiles.create_oval(x+12, 18, x+56, 62, fill="#d9f0fc", outline="#9acde7", width=2)
            tiles.create_text(x+34, 40, text=glyph, fill=BLUE, font=("Arial", 18, "bold"))
            tiles.create_text(x+68, 30, text=label, anchor="w", fill=NAVY, font=("Arial", 10, "bold"))
            tiles.create_text(x+68, 49, text=detail, anchor="w", fill=TEXT, font=("Arial", 8))
            tiles.create_line(x+14, 80, x+188, 80, fill="#dcebf3", width=2)
        panel = tk.Frame(self.root, bg=WHITE, highlightbackground="#b7d8e9",
                         highlightthickness=1, padx=22, pady=18)
        panel.pack(fill="both", expand=True, padx=28, pady=8)
        tk.Label(panel, text="MEDIA SOURCES", bg=WHITE, fg=NAVY,
                 font=("Arial", 10, "bold")).pack(anchor="w", pady=(0, 10))
        self._row(panel, "Banner video", self.banner, self._pick_banner)
        self._row(panel, "Icon video", self.icon, self._pick_icon)
        self._row(panel, "Channel audio", self.audio, self._pick_audio)
        tk.Frame(panel, bg="#d9eaf3", height=1).pack(fill="x", pady=14)
        tk.Label(panel, text="OUTPUT LOCATION", bg=WHITE, fg=NAVY,
                 font=("Arial", 10, "bold")).pack(anchor="w", pady=(0, 8))
        row = tk.Frame(panel, bg=WHITE); row.pack(fill="x")
        tk.Entry(row, textvariable=self.output, relief="solid", bd=1).pack(
            side="left", fill="x", expand=True, ipady=7, padx=(0, 8))
        ttk.Button(row, text="Browse…", style="Wii.TButton",
                   command=self._pick_output).pack(side="right")
        bottom = tk.Frame(self.root, bg=BG, padx=28, pady=14); bottom.pack(fill="x")
        self.progress = ttk.Progressbar(bottom, mode="indeterminate",
                                         style="Wii.Horizontal.TProgressbar")
        self.progress.pack(fill="x", pady=(0, 9))
        row = tk.Frame(bottom, bg=BG); row.pack(fill="x")
        tk.Label(row, textvariable=self.status, bg=BG, fg=TEXT).pack(side="left")
        ttk.Button(row, text="Build 00000000.app", style="Wii.TButton",
                   command=self._build_channel_banner_app).pack(side="right", padx=(8, 0))
        ttk.Button(row, text="Pack WAD", style="Wii.TButton",
                   command=self._assemble_wad).pack(side="right", padx=(8, 0))
        ttk.Button(row, text="Inspect WAD", style="Wii.TButton",
                   command=self._inspect_wad).pack(side="right", padx=(8, 0))
        ttk.Button(row, text="Export ZIP", style="Wii.TButton",
                   command=self._export_project).pack(side="right", padx=(8, 0))
        ttk.Button(row, text="Validate", style="Wii.TButton",
                   command=self._validate_project).pack(side="right", padx=(8, 0))
        ttk.Button(row, text="Prepare project", style="Wii.TButton",
                   command=self._prepare).pack(side="right")
        tk.Label(self.root, text="Media authoring · No signature creation or NAND changes",
                 bg=BG, fg="#52768b", font=("Arial", 8)).pack(pady=(0, 9))

    def _row(self, parent, label, variable, callback):
        row = tk.Frame(parent, bg=WHITE); row.pack(fill="x", pady=5)
        tk.Label(row, text=label, bg=WHITE, fg=TEXT, width=17, anchor="w").pack(side="left")
        tk.Entry(row, textvariable=variable, relief="solid", bd=1).pack(
            side="left", fill="x", expand=True, ipady=7, padx=(0, 8))
        ttk.Button(row, text="Choose…", style="Wii.TButton", command=callback).pack(side="right")

    def _choose(self, title, kinds):
        return filedialog.askopenfilename(title=title, filetypes=kinds)
    def _pick_banner(self):
        p = self._choose("Choose banner video", [("Video", "*.mp4 *.mov *.mkv *.avi *.webm *.m4v"), ("All files", "*.*")])
        if p: self.banner.set(p)
    def _pick_icon(self):
        p = self._choose("Choose icon video", [("Video", "*.mp4 *.mov *.mkv *.avi *.webm *.m4v"), ("All files", "*.*")])
        if p: self.icon.set(p)
    def _pick_audio(self):
        p = self._choose("Choose channel audio", [("Audio", "*.wav *.mp3 *.ogg *.flac *.m4a *.aac"), ("All files", "*.*")])
        if p: self.audio.set(p)
    def _pick_output(self):
        p = filedialog.askdirectory(title="Choose output folder")
        if p: self.output.set(p)

    def _check(self):
        missing = [x for x in ("ffmpeg", "ffprobe") if not find_tool(x)]
        self.status.set("Missing tools: " + ", ".join(missing) if missing else "FFmpeg detected · Ready")

    def _prepare(self):
        sources = [self.banner.get().strip(), self.icon.get().strip(), self.audio.get().strip()]
        if not any(sources):
            messagebox.showinfo("Wii Channel Creator", "Choose at least one media source."); return
        for path in sources:
            if path and not Path(path).is_file():
                messagebox.showerror("Wii Channel Creator", "File not found:\n" + path); return
        missing = [tool for tool in ("ffmpeg", "ffprobe") if not find_tool(tool)]
        if missing:
            messagebox.showerror("Wii Channel Creator", "Missing required tools: " + ", ".join(missing)); return
        self.progress.start(12); self.status.set("Preparing media…")
        threading.Thread(target=self._worker, args=(self.banner.get().strip(), self.icon.get().strip(), self.audio.get().strip(), self.output.get().strip()), daemon=True).start()

    @staticmethod
    def _run(args):
        result = subprocess.run(args, capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError((result.stderr or result.stdout or "FFmpeg failed")[-1800:])

    def _frames(self, source, target, width, height):
        target.mkdir(parents=True, exist_ok=True)
        self._run([find_tool("ffmpeg"), "-hide_banner", "-loglevel", "error", "-y", "-i", source,
                   "-vf", f"fps=15,scale={width}:{height}:force_original_aspect_ratio=decrease,"
                          f"pad={width}:{height}:(ow-iw)/2:(oh-ih)/2:color=black",
                   "-frames:v", "180", str(target / "frame_%04d.png")])
        frame_count = len(list(target.glob("frame_*.png")))
        if frame_count == 0:
            raise RuntimeError(f"No video frames were produced for {source}")
        return frame_count

    def _worker(self, banner, icon, audio, output):
        try:
            base = Path(output).expanduser()
            base.mkdir(parents=True, exist_ok=True)
            project = base / ("WiiChannelProject-" + datetime.now().strftime("%Y%m%d-%H%M%S"))
            project.mkdir()
            b, i, a = banner, icon, audio
            inputs = {}
            if b:
                inputs["banner_video"] = {
                    "source_name": Path(b).name,
                    "frames": self._frames(b, project / "banner_frames", 640, 480),
                    "size": [640, 480],
                }
            if i:
                inputs["icon_video"] = {
                    "source_name": Path(i).name,
                    "frames": self._frames(i, project / "icon_frames", 128, 96),
                    "size": [128, 96],
                }
            if a:
                self._run([
                    find_tool("ffmpeg"), "-hide_banner", "-loglevel", "error", "-y", "-i", a,
                    "-vn", "-ac", "1", "-ar", "32000", "-sample_fmt", "s16",
                    str(project / "sound.wav"),
                ])
                if not (project / "sound.wav").is_file() or (project / "sound.wav").stat().st_size == 0:
                    raise RuntimeError("FFmpeg did not produce a valid audio output.")
                meta_dir = project / "meta"
                meta_dir.mkdir(exist_ok=True)
                build_sound_bin(project / "sound.wav", meta_dir / "sound.bin")
                inputs["audio"] = {
                    "source_name": Path(a).name,
                    "prepared_file": "sound.wav",
                    "prepared_sound_bin": "meta/sound.bin",
                    "format": "WAV PCM 16-bit mono 32000 Hz with Wii IMD5 wrapper",
                }
            manifest = {
                "format": "wii-channel-creator-project",
                "schema_version": 1,
                "created_utc": datetime.now(timezone.utc).isoformat(),
                "project_name": project.name,
                "inputs": inputs,
                "prepared_assets": {
                    "banner_frames": "banner_frames/" if b else None,
                    "icon_frames": "icon_frames/" if i else None,
                    "sound": "sound.wav" if a else None,
                    "sound_bin": "meta/sound.bin" if a else None,
                },
                "status": "prepared-media-not-a-wii-channel",
                "notes": [
                    "PNG/WAV assets are not banner.bin, icon.bin or sound.bin.",
                    "A real channel needs valid U8/IMET, TPL, BRLYT/BRLAN and sound packaging.",
                    "No WAD was created; no console storage was modified.",
                ],
            }
            (project / "project.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
            (project / "README.txt").write_text(
                "Prepared source media only; not an installable Wii channel/WAD.\n",
                encoding="utf-8",
            )
            self.root.after(0, lambda: self._done(project))
        except Exception as exc:
            self.root.after(0, lambda message=str(exc): self._error(message))

    def _inspect_wad(self):
        filename = filedialog.askopenfilename(
            title="Inspect a Wii WAD",
            filetypes=[("Wii WAD files", "*.wad"), ("All files", "*.*")],
        )
        if not filename:
            return
        try:
            report = format_report(inspect_wad(Path(filename)))
            messagebox.showinfo("WAD inspection", report)
        except (WadError, OSError) as exc:
            messagebox.showerror("WAD inspection", str(exc))

    def _build_channel_banner_app(self):
        meta_folder = filedialog.askdirectory(
            title="Choose the meta folder containing banner.bin, icon.bin and sound.bin",
        )
        if not meta_folder:
            return
        title = simpledialog.askstring(
            "Channel title",
            "English channel title (maximum 42 characters):",
            initialvalue="My Channel",
            parent=self.root,
        )
        if title is None:
            return
        destination = filedialog.asksaveasfilename(
            title="Save channel banner content",
            initialfile="00000000.app",
            defaultextension=".app",
            filetypes=[("Wii channel banner content", "*.app"), ("All files", "*.*")],
        )
        if not destination:
            return
        try:
            output = build_channel_banner_app(Path(meta_folder), Path(destination), title)
            messagebox.showinfo(
                "Channel banner built",
                f"Created and verified the outer channel banner container:\\n{output}\\n\\n"
                "The supplied banner/icon animations and textures were not edited. "
                "This file alone is not an installable channel or WAD.",
            )
        except (BannerBuildError, OSError, ValueError) as exc:
            messagebox.showerror("Channel banner build failed", str(exc))

    def _assemble_wad(self):
        messagebox.showinfo(
            "WAD container assembly",
            "Choose existing certificate-chain, ticket, TMD and encrypted-content sections. "
            "This only assembles the outer WAD container; it does not create or modify signatures.",
        )
        sections = []
        prompts = [
            ("Certificate chain", [("Certificate files", "*.cert *.bin"), ("All files", "*.*")]),
            ("Ticket section", [("Ticket files", "*.tik *.bin"), ("All files", "*.*")]),
            ("Title metadata (TMD)", [("TMD files", "*.tmd *.bin"), ("All files", "*.*")]),
            ("Encrypted content section", [("Content files", "*.app *.bin"), ("All files", "*.*")]),
        ]
        for title, kinds in prompts:
            filename = filedialog.askopenfilename(title=f"Choose {title}", filetypes=kinds)
            if not filename:
                return
            sections.append(Path(filename))

        footer = None
        if messagebox.askyesno("Optional footer", "Does your WAD have a separate footer section to include?"):
            filename = filedialog.askopenfilename(
                title="Choose footer section",
                filetypes=[("Binary files", "*.bin *.app"), ("All files", "*.*")],
            )
            if not filename:
                return
            footer = Path(filename)

        destination = filedialog.asksaveasfilename(
            title="Save assembled WAD container",
            defaultextension=".wad",
            filetypes=[("Wii WAD files", "*.wad")],
        )
        if not destination:
            return
        try:
            output = assemble_wad(
                sections[0], sections[1], sections[2], sections[3],
                Path(destination), footer=footer,
            )
            messagebox.showinfo(
                "WAD container assembled",
                f"Created: {output}\n\n"
                "The WAD structure was checked, but signatures were neither created nor verified. "
                "This does not establish that the WAD is installable.",
            )
        except (WadError, OSError) as exc:
            messagebox.showerror("WAD assembly failed", str(exc))

    def _validate_project(self):
        folder = filedialog.askdirectory(title="Choose a prepared project")
        if not folder:
            return
        try:
            problems = validate_project(Path(folder))
            if problems:
                messagebox.showerror("Project validation", "\n".join(problems))
            else:
                messagebox.showinfo(
                    "Project validation",
                    "Project is valid. It contains prepared source media, not an installable Wii channel.",
                )
        except (ProjectError, OSError) as exc:
            messagebox.showerror("Project validation", str(exc))

    def _export_project(self):
        folder = filedialog.askdirectory(title="Choose a prepared project to export")
        if not folder:
            return
        destination = filedialog.asksaveasfilename(
            title="Export prepared project",
            defaultextension=".zip",
            filetypes=[("ZIP archive", "*.zip")],
        )
        if not destination:
            return
        try:
            output = export_project(Path(folder), Path(destination))
            messagebox.showinfo(
                "Project export",
                f"Exported source project:\n{output}\n\nThis ZIP is not an installable Wii channel or WAD.",
            )
        except (ProjectError, OSError) as exc:
            messagebox.showerror("Project export", str(exc))

    def _done(self, folder):
        self.progress.stop(); self.status.set("Prepared: " + folder.name)
        messagebox.showinfo("Wii Channel Creator",
            f"Media preparation complete.\n\n{folder}\n\nThese are source assets, not an installable WAD.")
        try:
            import os
            if os.name == "nt": os.startfile(folder)
            elif shutil.which("open"): subprocess.Popen(["open", str(folder)])
            elif shutil.which("xdg-open"): subprocess.Popen(["xdg-open", str(folder)])
        except Exception: pass
    def _error(self, message):
        self.progress.stop(); self.status.set("Preparation failed")
        messagebox.showerror("Wii Channel Creator", "Media preparation failed:\n\n" + message)

if __name__ == "__main__":
    root = tk.Tk(); Creator(root); root.mainloop()
