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
from font_manager import configure_bundled_fonts, resource_path


BG = "#dceff8"
NAVY = "#075582"
BLUE = "#168fca"
PALE = "#eff8fc"
TEXT = "#23465b"
MUTED = "#638397"
WHITE = "#ffffff"
BORDER = "#b8d1df"
FOCUS = "#168fca"
SUCCESS = "#23845b"
DANGER = "#b04444"
FONT = "Avenir Next" if platform.system() == "Darwin" else "Segoe UI"
BOLD_FONT = FONT


def bold_font(size: int):
    """Use the bundled Wii bold face, or the platform bold fallback."""
    if BOLD_FONT != FONT:
        return (BOLD_FONT, size)
    return (FONT, size, "bold")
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




def _rounded_points(x1: float, y1: float, x2: float, y2: float, radius: float = 5) -> list[float]:
    """Coordinates for a smooth rounded rectangle on a Tk canvas."""
    r = min(radius, max(1, (x2 - x1) / 2), max(1, (y2 - y1) / 2))
    return [
        x1 + r, y1, x2 - r, y1, x2 - r * 0.35, y1 + r * 0.15,
        x2 - r * 0.15, y1 + r * 0.35, x2, y1 + r,
        x2, y2 - r, x2 - r * 0.15, y2 - r * 0.35,
        x2 - r * 0.35, y2 - r * 0.15, x2 - r, y2,
        x1 + r, y2, x1 + r * 0.35, y2 - r * 0.15,
        x1 + r * 0.15, y2 - r * 0.35, x1, y2 - r,
        x1, y1 + r, x1 + r * 0.15, y1 + r * 0.35,
        x1 + r * 0.35, y1 + r * 0.15,
    ]


class RoundedEntry(tk.Frame):
    """Entry field with a crisp blue outline and softly rounded 5 px corners."""
    def __init__(self, master, *, textvariable, font, **_ignored):
        super().__init__(master, bg=master.cget("bg"), bd=0, highlightthickness=0, height=44)
        self.pack_propagate(False)
        self.canvas = tk.Canvas(self, bg=master.cget("bg"), bd=0, highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.entry = tk.Entry(
            self.canvas, textvariable=textvariable, font=font,
            relief="flat", bd=0, highlightthickness=0,
            bg=WHITE, fg=TEXT, insertbackground=NAVY,
        )
        self.window = self.canvas.create_window(8, 22, anchor="w", window=self.entry)
        self.focused = False
        self.canvas.bind("<Configure>", self._redraw)
        self.entry.bind("<FocusIn>", self._focus_in, add="+")
        self.entry.bind("<FocusOut>", self._focus_out, add="+")

    def _focus_in(self, _event=None):
        self.focused = True
        self._redraw()

    def _focus_out(self, _event=None):
        self.focused = False
        self._redraw()

    def _redraw(self, event=None):
        width = max(1, event.width if event else self.canvas.winfo_width())
        height = max(1, event.height if event else self.canvas.winfo_height())
        self.canvas.delete("field-border")
        self.canvas.create_polygon(
            *_rounded_points(1, 1, width - 2, height - 2, 6),
            smooth=True, splinesteps=12, fill=WHITE,
            outline=FOCUS if self.focused else BORDER,
            width=2 if self.focused else 1, tags="field-border",
        )
        self.canvas.tag_lower("field-border")
        self.canvas.coords(self.window, 9, height / 2)
        self.canvas.itemconfigure(
            self.window, width=max(10, width - 18), height=max(20, height - 12),
        )


class RoundedCard(tk.Frame):
    """Quiet white workspace panel with a fine neutral outline."""
    def __init__(self, master):
        super().__init__(master, bg=master.cget("bg"), bd=0, highlightthickness=0)
        self.canvas = tk.Canvas(self, bg=master.cget("bg"), bd=0, highlightthickness=0)
        self.canvas.pack(fill="both", expand=True)
        self.content = tk.Frame(self.canvas, bg=WHITE, padx=34, pady=30)
        self.window = self.canvas.create_window(1, 1, anchor="nw", window=self.content)
        self.canvas.bind("<Configure>", self._redraw)

    def _redraw(self, event):
        width, height = max(1, event.width), max(1, event.height)
        self.canvas.delete("card-shape")
        self.canvas.create_polygon(
            *_rounded_points(1, 1, width - 2, height - 2, 8),
            smooth=True, splinesteps=16, fill=WHITE, outline=BORDER,
            width=1, tags="card-shape",
        )
        self.canvas.tag_lower("card-shape")
        self.canvas.coords(self.window, 1, 1)
        self.canvas.itemconfigure(
            self.window, width=max(1, width - 2), height=max(1, height - 2),
        )

def safe_folder_name(value: str) -> str:
    cleaned = re.sub(r"[^A-Za-z0-9._ -]+", "", value).strip(" .")
    cleaned = re.sub(r"\s+", "-", cleaned)
    return (cleaned[:48] or "My-Wii-Channel")


class Creator:
    def __init__(self, root: tk.Tk):
        self.root = root
        root.title("Wii Channel Creator")
        root.geometry("960x700")
        root.minsize(820, 640)
        root.configure(bg=BG)
        root.option_add("*Font", (FONT, 11))
        icon_path = resource_path("assets/app-icon.png")
        if icon_path.is_file():
            try:
                self._app_icon = tk.PhotoImage(file=str(icon_path))
                root.iconphoto(True, self._app_icon)
            except tk.TclError:
                self._app_icon = None
        self.banner = tk.StringVar()
        self.icon = tk.StringVar()
        self.audio = tk.StringVar()
        self.title = tk.StringVar(value="My Channel")
        self.output = tk.StringVar(value=str(Path.home() / "WiiChannelProjects"))
        self.status = tk.StringVar(value="Ready")
        self.status.trace_add("write", self._refresh_status_style)
        self.step = 0
        self.busy = False
        self.step_items = []

        self._style()
        self._build_shell()
        self.root.bind("<Alt-Left>", self._shortcut_back)
        self.root.bind("<Alt-Right>", self._shortcut_next)
        self.root.bind("<Control-Left>", self._shortcut_back)
        self.root.bind("<Control-Right>", self._shortcut_next)
        self.root.bind("<Escape>", self._shortcut_back)
        self._show_step()
        self._check_tools()

    def _style(self):
        style = ttk.Style()
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        style.configure(
            "Wii.TButton", font=bold_font(11), foreground=NAVY,
            background=WHITE, bordercolor=BLUE, lightcolor=BLUE, darkcolor=BLUE,
            borderwidth=1, relief="flat", padding=(16, 10),
        )
        style.map(
            "Wii.TButton",
            background=[("active", "#e5f5fc"), ("pressed", "#cceafa"), ("disabled", "#e8eef1")],
            foreground=[("disabled", "#8ca1ad")],
        )
        style.configure(
            "Primary.Wii.TButton", font=bold_font(12),
            foreground=WHITE, background=BLUE, bordercolor=BLUE,
            lightcolor=BLUE, darkcolor=BLUE, borderwidth=1, relief="flat",
            padding=(20, 12),
        )
        style.map(
            "Primary.Wii.TButton",
            background=[("active", "#087bb6"), ("pressed", "#066a9d")],
        )
        style.configure(
            "Wii.Horizontal.TProgressbar",
            troughcolor="#d7e7ef", background=BLUE, thickness=7,
        )

    def _build_shell(self):
        self.header = tk.Canvas(
            self.root, height=112, bg=NAVY, highlightthickness=0, bd=0,
        )
        self.header.pack(fill="x")
        self.header.create_text(
            28, 36, text="Wii Channel Creator", anchor="w",
            fill=WHITE, font=bold_font(26), tags="header-text",
        )
        self.header.create_text(
            29, 78, text="Create real Wii Menu banner content from your own media",
            anchor="w", fill="#d9f2ff", font=(FONT, 13), tags="header-text",
        )
        self.header_badge = self.header.create_text(
            932, 36, text="WII MENU  /  ASSET BUILDER",
            anchor="e", fill="#a9dff5", font=bold_font(9), tags="header-text",
        )
        self.header.bind(
            "<Configure>",
            lambda event: self.header.coords(self.header_badge, max(500, event.width - 28), 36),
            add="+",
        )
        self.header.create_line(28, 101, 196, 101, fill="#55c4ef", width=3)

        self.step_bar = tk.Frame(self.root, bg=BG, padx=28, pady=18)
        self.step_bar.pack(fill="x")

        self.card_shell = RoundedCard(self.root)
        self.card_shell.pack(fill="both", expand=True, padx=28, pady=(0, 12))
        self.card = self.card_shell.content

        self.progress = ttk.Progressbar(
            self.root, mode="indeterminate", style="Wii.Horizontal.TProgressbar",
        )
        self.progress.pack(fill="x", padx=28, pady=(0, 8))

        footer = tk.Frame(self.root, bg=BG, padx=28, pady=10)
        footer.pack(fill="x")
        self.status_label = tk.Label(
            footer, textvariable=self.status, bg=BG, fg=SUCCESS,
            font=(FONT, 10, "bold"),
        )
        self.status_label.pack(side="left")
        ttk.Button(
            footer, text="Advanced WAD tools…", style="Wii.TButton",
            command=self._open_tools,
        ).pack(side="right")

    def _refresh_status_style(self, *_args):
        message = self.status.get().lower()
        if any(word in message for word in ("failed", "unavailable", "error")):
            color = DANGER
        elif any(word in message for word in ("building", "preparing", "extracting", "encoding", "packaging", "writing")):
            color = BLUE
        elif any(word in message for word in ("ready", "complete", "created")):
            color = SUCCESS
        else:
            color = MUTED
        if hasattr(self, "status_label") and self.status_label.winfo_exists():
            self.status_label.configure(fg=color)

    def _draw_step_bar(self):
        for child in self.step_bar.winfo_children():
            child.destroy()
        self.step_items = []

        summary = tk.Frame(self.step_bar, bg=BG)
        summary.pack(fill="x", pady=(0, 10))
        tk.Label(
            summary, text=f"STEP {self.step + 1} OF {len(STEP_NAMES)}",
            bg=BG, fg=BLUE, font=bold_font(9),
        ).pack(side="left")
        tk.Label(
            summary, text=STEP_NAMES[self.step].upper(),
            bg=BG, fg=NAVY, font=bold_font(9),
        ).pack(side="right")

        track = tk.Frame(self.step_bar, bg=BG)
        track.pack(fill="x")
        for index, name in enumerate(STEP_NAMES):
            active = index == self.step
            complete = index < self.step
            reachable = index <= self.step and not self.busy
            item = tk.Frame(track, bg=BG, cursor="hand2" if reachable else "")
            item.pack(side="left", expand=True, fill="x")
            line = tk.Frame(item, bg=BLUE if complete or active else "#c5dce7", height=3)
            line.pack(fill="x", pady=(0, 9))
            dot_row = tk.Frame(item, bg=BG)
            dot_row.pack()
            dot = tk.Canvas(
                dot_row, width=26, height=26, bg=BG, highlightthickness=0,
                cursor="hand2" if reachable else "",
            )
            dot.pack()
            dot.create_oval(
                2, 2, 24, 24,
                fill=BLUE if active else (NAVY if complete else "#d3e3eb"),
                outline="",
            )
            dot.create_text(
                13, 13, text="✓" if complete else str(index + 1),
                fill=WHITE if active or complete else MUTED,
                font=bold_font(9),
            )
            label = tk.Label(
                item, text=name, bg=BG,
                fg=NAVY if active else (BLUE if complete else MUTED),
                font=bold_font(10) if active else (FONT, 10),
                cursor="hand2" if reachable else "",
            )
            label.pack(pady=(5, 0))
            self.step_items.append((item, dot, label))
            if reachable:
                for widget in (item, dot, label):
                    widget.bind(
                        "<Button-1>",
                        lambda _event, target=index: self._jump_to_step(target),
                    )

    def _jump_to_step(self, target: int):
        """Allow returning to completed steps without bypassing validation."""
        if self.busy or target < 0 or target > self.step:
            return
        if target != self.step:
            self.step = target
            self._show_step()

    def _shortcut_back(self, event=None):
        if event is not None and isinstance(event.widget, tk.Entry) and event.keysym in ("Left", "Right"):
            return None
        if self.busy:
            return "break"
        if self.step > 0:
            self._back()
        return "break"

    def _shortcut_next(self, event=None):
        if event is not None and isinstance(event.widget, tk.Entry) and event.keysym in ("Left", "Right"):
            return None
        if self.busy:
            return "break"
        if self.step < len(STEP_NAMES) - 1:
            self._next()
        return "break"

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
            font=bold_font(21),
        ).pack(anchor="w")
        tk.Label(
            self.card, text=subtitle, bg=WHITE, fg=TEXT,
            font=(FONT, 11), wraplength=740, justify="left",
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
            title_field = RoundedEntry(
                self.card, textvariable=self.title, font=(FONT, 13),
                relief="solid", bd=1,
            )
            title_field.pack(fill="x", ipady=8, pady=(0, 4))
            title_counter = tk.StringVar(value=f"{len(self.title.get().strip())}/42 characters")
            counter_label = tk.Label(
                self.card, textvariable=title_counter, bg=WHITE, fg=MUTED,
                font=(FONT, 9),
            )
            counter_label.pack(anchor="e", pady=(0, 12))
            def update_title_counter(_event=None):
                length = len(self.title.get().strip())
                title_counter.set(f"{length}/42 characters")
                counter_label.configure(fg=DANGER if length > 42 else MUTED)
            title_field.entry.bind("<KeyRelease>", update_title_counter)
            title_field.entry.bind("<FocusOut>", update_title_counter)
            title_field.entry.bind("<<Paste>>", update_title_counter)
            title_field.entry.bind("<<Cut>>", update_title_counter)
            self._field_label("Save finished project in")
            row = tk.Frame(self.card, bg=WHITE)
            row.pack(fill="x")
            output_field = RoundedEntry(
                row, textvariable=self.output, font=(FONT, 11),
                relief="solid", bd=1,
            )
            output_field.pack(side="left", fill="x", expand=True, ipady=8, padx=(0, 8))
            output_browse = ttk.Button(
                row, text="Browse…", style="Wii.TButton",
                command=self._pick_output,
            )
            output_browse.pack(side="right")
            output_status = tk.Label(
                self.card, text="", bg=WHITE, fg=MUTED, font=(FONT, 9),
            )
            output_status.pack(anchor="w", pady=(5, 0))
            def refresh_output_status(_event=None):
                value = self.output.get().strip()
                if not value:
                    output_status.configure(text="Choose where to save the project.", fg="#b04444")
                    return
                try:
                    folder = Path(value).expanduser()
                    if folder.exists() and not folder.is_dir():
                        output_status.configure(text="This path exists but is not a folder.", fg="#b04444")
                    elif folder.is_dir():
                        output_status.configure(text="✓ Existing output folder selected.", fg=SUCCESS)
                    else:
                        output_status.configure(text="New output folder will be created when you build.", fg=BLUE)
                except (OSError, ValueError):
                    output_status.configure(text="This folder path is invalid.", fg="#b04444")
            output_field.entry.bind("<KeyRelease>", refresh_output_status)
            output_field.entry.bind("<FocusOut>", refresh_output_status)
            output_field.entry.bind("<<Paste>>", refresh_output_status)
            output_field.entry.bind("<<Cut>>", refresh_output_status)
            def choose_output_and_refresh():
                self._pick_output()
                refresh_output_status()
            output_browse.configure(command=choose_output_and_refresh)
            refresh_output_status()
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
            font=(FONT, 11, "bold"),
        ).pack(anchor="w", pady=(0, 7))

    def _file_picker(self, label: str, variable: tk.StringVar, callback, detail: str):
        self._field_label(label)
        row = tk.Frame(self.card, bg=WHITE)
        row.pack(fill="x")
        path_field = RoundedEntry(
            row, textvariable=variable, font=(FONT, 11),
            relief="solid", bd=1,
        )
        path_field.pack(side="left", fill="x", expand=True, ipady=8, padx=(0, 8))
        browse_button = ttk.Button(
            row, text="Choose file…", style="Wii.TButton", command=callback,
        )
        browse_button.pack(side="right")
        tk.Label(
            self.card, text=detail, bg=WHITE, fg=MUTED,
            font=(FONT, 11),
        ).pack(anchor="w", pady=(6, 0))
        selection_status = tk.Label(
            self.card, text="", bg=WHITE, fg=MUTED, font=(FONT, 9),
        )
        selection_status.pack(anchor="w", pady=(4, 0))
        clear_audio_button = None
        if variable is self.audio:
            clear_audio_button = ttk.Button(
                row, text="Clear", style="Wii.TButton",
                command=lambda: None,
            )
            clear_audio_button.pack(side="right", padx=(6, 0))

        def refresh_selection(_event=None):
            value = variable.get().strip()
            if clear_audio_button is not None:
                clear_audio_button.configure(state="normal" if value else "disabled")
            if not value:
                if variable is self.audio:
                    selection_status.configure(
                        text="Optional · banner audio will be used when available.",
                        fg=MUTED,
                    )
                else:
                    selection_status.configure(text="No file selected yet.", fg=MUTED)
                return
            selected = Path(value).expanduser()
            if selected.is_file():
                selection_status.configure(
                    text=f"✓ Selected: {selected.name}", fg="#23845b",
                )
            else:
                selection_status.configure(
                    text=f"File not found: {selected.name}", fg="#b04444",
                )

        path_field.entry.bind("<KeyRelease>", refresh_selection)
        path_field.entry.bind("<FocusOut>", refresh_selection)
        path_field.entry.bind("<<Paste>>", refresh_selection)
        path_field.entry.bind("<<Cut>>", refresh_selection)
        original_callback = callback
        def choose_and_refresh():
            original_callback()
            refresh_selection()
        if clear_audio_button is not None:
            clear_audio_button.configure(
                command=lambda: (variable.set(""), refresh_selection())
            )
        # Keep only the browse button wired to the file dialog; the audio Clear
        # button must retain its own action.
        browse_button.configure(command=choose_and_refresh)
        refresh_selection()

    def _info(self, title: str, body: str):
        box = tk.Frame(
            self.card, bg=PALE, padx=18, pady=15,
            highlightbackground="#d6e8f0", highlightthickness=1,
        )
        box.pack(fill="x", pady=(26, 0))
        tk.Label(
            box, text=title, bg=PALE, fg=NAVY,
            font=(FONT, 11, "bold"),
        ).pack(anchor="w")
        tk.Label(
            box, text=body, bg=PALE, fg=TEXT, wraplength=690,
            justify="left", font=(FONT, 11),
        ).pack(anchor="w", pady=(5, 0))

    def _review(self):
        rows = [
            ("Banner video", self.banner.get().strip()),
            ("Icon", self.icon.get().strip()),
            ("Audio", self.audio.get().strip() or "Use banner audio, or silence if unavailable"),
            ("Channel title", self.title.get().strip()),
            ("Output folder", self.output.get().strip()),
        ]
        for index, (label, value) in enumerate(rows):
            row_bg = "#f4f9fc" if index % 2 == 0 else WHITE
            line = tk.Frame(self.card, bg=row_bg, padx=12, pady=9)
            line.pack(fill="x", pady=(0, 2))
            tk.Label(
                line, text=label.upper(), bg=row_bg, fg=MUTED, width=17,
                anchor="w", font=bold_font(9),
            ).pack(side="left")
            tk.Label(
                line, text=value, bg=row_bg, fg=TEXT, anchor="w",
                wraplength=550, justify="left", font=(FONT, 10),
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
        self.status.set("FFmpeg ready · Build tools available" if ffmpeg else "FFmpeg unavailable · Run devInit.py to install it")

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
        if not title or len(title) > 42 or any(ord(char) < 0x20 for char in title):
            messagebox.showerror("Channel title", "Enter a title between 1 and 42 characters, without control characters.")
            return
        if self.audio.get().strip() and not Path(self.audio.get().strip()).expanduser().is_file():
            messagebox.showerror("Audio file", "The selected audio file no longer exists. Choose another file or clear the optional audio field.")
            return
        if not self.output.get().strip():
            messagebox.showerror("Output folder", "Choose a project output folder.")
            return
        try:
            output_folder = Path(self.output.get().strip()).expanduser()
            if output_folder.exists() and not output_folder.is_dir():
                messagebox.showerror("Output folder", "The selected output path is a file, not a folder.")
                return
        except (OSError, ValueError):
            messagebox.showerror("Output folder", "The selected output folder path is invalid.")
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

    def _worker_status(self, message: str):
        self.root.after(0, lambda value=message: self.status.set(value))

    def _worker(self, banner: str, icon: str, audio: str, title: str, output: str):
        project = None
        try:
            self._worker_status("Preparing project folder…")
            base = Path(output).expanduser()
            base.mkdir(parents=True, exist_ok=True)
            stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
            project = base / f"{safe_folder_name(title)}-{stamp}"
            project.mkdir()
            meta = project / "meta"
            meta.mkdir()
            self._worker_status("Extracting banner frames…")
            banner_frames = self._extract_video_frames(banner, project / "banner_frames", banner=True)
            self._worker_status("Encoding Wii banner animation…")
            build_banner_bin(banner_frames, meta / "banner.bin")

            self._worker_status("Preparing channel icon…")
            icon_path = Path(icon)
            if icon_path.suffix.lower() in {".mp4", ".mov", ".mkv", ".avi", ".webm", ".m4v"}:
                icon_frames = self._extract_video_frames(icon, project / "icon_frames", banner=False)
                build_animated_icon_bin(icon_frames, meta / "icon.bin")
            else:
                build_static_icon_bin(icon_path, meta / "icon.bin")

            self._worker_status("Encoding channel sound…")
            chosen_audio = audio or banner
            pcm = self._extract_audio(chosen_audio, strict=bool(audio))
            build_sound_bin_from_pcm(pcm, meta / "sound.bin", sample_rate=AUDIO_RATE)

            self._worker_status("Packaging channel banner content…")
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
            self._worker_status("Writing project manifest and documentation…")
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
        if hasattr(self, "build_button") and self.build_button.winfo_exists():
            self.build_button.configure(state="normal")
        self.status.set("Build complete · " + project.name)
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
            font=bold_font(18),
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
    icon_path = resource_path("assets/app-icon.png")
    if not icon_path.is_file():
        icon_script = Path(__file__).resolve().parent.parent / "scripts" / "make_app_icons.py"
        if icon_script.is_file():
            try:
                subprocess.run([sys.executable, str(icon_script)], check=True, cwd=icon_script.parents[1], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except (OSError, subprocess.CalledProcessError):
                pass
    FONT, BOLD_FONT = configure_bundled_fonts(FONT)
    root = tk.Tk()
    Creator(root)
    root.mainloop()
