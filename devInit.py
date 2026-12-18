#!/usr/bin/env python3
"""Set up the Wii Channel Creator desktop development environment.

Uses uv automatically when available, otherwise falls back to Python's venv
and pip. FFmpeg is supplied by the imageio-ffmpeg wheel, so Homebrew and
system-wide FFmpeg installation are not required.
"""
from __future__ import annotations

import argparse
import os
import platform
import shutil
import subprocess
import sys
import venv
from pathlib import Path

ROOT = Path(__file__).resolve().parent
VENV_DIR = ROOT / ".venv"
REQUIREMENTS = ROOT / "requirements.txt"
DESKTOP_APP = ROOT / "desktop" / "main.py"
UV = shutil.which("uv")


def run(command: list[str], *, check: bool = True) -> subprocess.CompletedProcess:
    print("+", subprocess.list2cmdline(command) if os.name == "nt" else " ".join(command))
    return subprocess.run(command, cwd=ROOT, check=check)


def venv_python() -> Path:
    return VENV_DIR / ("Scripts/python.exe" if os.name == "nt" else "bin/python")


def ensure_supported_python() -> None:
    if sys.version_info < (3, 10):
        raise SystemExit(
            f"Python 3.10 or newer is required; found {platform.python_version()}. "
            "Install a supported Python version and rerun devInit.py."
        )

    # Tkinter is part of the base Python installation, not a pip dependency.
    # Check it before creating a venv so a broken base interpreter does not
    # produce an environment that can never launch this Tk desktop app.
    tkinter_check = subprocess.run(
        [sys.executable, "-c", "import tkinter; import _tkinter"],
        cwd=ROOT,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        text=True,
    )
    if tkinter_check.returncode:
        print("\\nTkinter is not available in the selected Python interpreter.")
        if platform.system() == "Darwin" and sys.prefix.startswith("/opt/homebrew"):
            version = f"{sys.version_info.major}.{sys.version_info.minor}"
            print(
                "This Homebrew Python installs Tkinter separately. "
                f"Ask the Homebrew administrator to install the matching formula:\\n"
                f"  brew install python-tk@{version}"
            )
        else:
            print(
                "Install or select a Python distribution that includes Tcl/Tk support. "
                "On macOS, the official python.org installer includes Tcl/Tk."
            )
        detail = tkinter_check.stderr.strip().splitlines()
        if detail:
            print("Interpreter error: " + detail[-1])
        raise SystemExit(1)


def create_environment(force: bool = False) -> Path:
    interpreter = venv_python()
    if force and VENV_DIR.exists():
        print("Removing existing virtual environment...")
        shutil.rmtree(VENV_DIR)
    if not interpreter.exists():
        print(f"Creating virtual environment: {VENV_DIR}")
        if UV:
            run([UV, "venv", "--python", sys.executable, str(VENV_DIR)])
        else:
            venv.EnvBuilder(with_pip=True, clear=False).create(VENV_DIR)
    return interpreter


def install_dependencies(interpreter: Path) -> None:
    if not REQUIREMENTS.exists():
        print("No requirements.txt found; skipping dependency installation.")
        return
    print("Installing project requirements...")
    if UV:
        # --python targets this project venv; no system Python or Homebrew paths
        # are modified.
        run([UV, "pip", "install", "--python", str(interpreter), "-r", str(REQUIREMENTS)])
    else:
        run([str(interpreter), "-m", "pip", "install", "--upgrade", "pip"])
        run([str(interpreter), "-m", "pip", "install", "-r", str(REQUIREMENTS)])


def check_python_modules(interpreter: Path) -> bool:
    checks = {
        "tkinter": "import tkinter",
        "PyInstaller": "import PyInstaller",
        "imageio-ffmpeg": "import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())",
        "project_tools": "import sys; sys.path.insert(0, 'desktop'); import project_tools",
        "wad_tools": "import sys; sys.path.insert(0, 'desktop'); import wad_tools",
        "libWiiPy": "import libWiiPy; from libWiiPy.archive.u8 import U8Archive, IMETHeader",
        "banner_tools": "import sys; sys.path.insert(0, 'desktop'); import banner_tools",
    }
    ok = True
    for name, statement in checks.items():
        result = run([str(interpreter), "-c", statement], check=False)
        if result.returncode:
            ok = False
            print(f"  MISSING/BROKEN: {name}")
        else:
            print(f"  OK: {name}")
    return ok


def check_external_tools(interpreter: Path) -> bool:
    """Verify that the app can resolve a working bundled or system FFmpeg."""
    print("\nChecking FFmpeg:")
    probe = (
        "import shutil; "
        "import imageio_ffmpeg; "
        "p=imageio_ffmpeg.get_ffmpeg_exe(); "
        "print(p); "
        "raise SystemExit(0 if p and shutil.which(p) or p else 1)"
    )
    result = run([str(interpreter), "-c", probe], check=False)
    if result.returncode == 0:
        print("  OK: FFmpeg executable is available from imageio-ffmpeg.")
        return True

    system_ffmpeg = shutil.which("ffmpeg")
    if system_ffmpeg:
        print(f"  OK: system FFmpeg fallback: {system_ffmpeg}")
        return True

    print("  MISSING: FFmpeg. Install project requirements with uv or pip.")
    print("  The imageio-ffmpeg package supplies its own executable; Homebrew is not required.")
    return False


def check_wii_toolchain() -> bool:
    """Check the separate devkitPro toolchain used to build the Wii executable."""
    print("\nChecking Wii development tools:")
    ok = True
    for tool in ("make", "powerpc-eabi-gcc"):
        path = shutil.which(tool)
        if path:
            print(f"  OK: {tool}: {path}")
        else:
            ok = False
            print(f"  MISSING: {tool}")

    devkitpro = os.environ.get("DEVKITPRO")
    devkitppc = os.environ.get("DEVKITPPC")
    if not devkitpro or not devkitppc:
        ok = False
        print("  MISSING: DEVKITPRO and/or DEVKITPPC environment variables")
    else:
        print(f"  OK: DEVKITPRO={devkitpro}")
        print(f"  OK: DEVKITPPC={devkitppc}")

    if devkitpro:
        root = Path(devkitpro)
        include_candidates = [
            root / "portlibs" / "wii" / "include" / "grrlib.h",
            root / "libogc" / "include" / "grrlib.h",
        ]
        library_candidates = [
            root / "portlibs" / "wii" / "lib" / "libgrrlib.a",
            root / "libogc" / "lib" / "wii" / "libgrrlib.a",
        ]
        if any(path.is_file() for path in include_candidates):
            print("  OK: GRRLIB headers")
        else:
            ok = False
            print("  MISSING: GRRLIB headers (install GRRLIB into Wii portlibs)")
        if any(path.is_file() for path in library_candidates):
            print("  OK: GRRLIB library")
        else:
            ok = False
            print("  MISSING: libgrrlib.a (build/install GRRLIB)")
    if not ok:
        print("  See wii/README.md for the Wii toolchain and GRRLIB setup.")
    return ok


def launch(interpreter: Path) -> None:
    if not DESKTOP_APP.is_file():
        raise SystemExit(f"Desktop application not found: {DESKTOP_APP}")
    print("Launching Wii Channel Creator...")
    run([str(interpreter), str(DESKTOP_APP)], check=False)


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Set up and verify the Wii Channel Creator development environment."
    )
    parser.add_argument(
        "--force-venv", action="store_true",
        help="Recreate .venv from scratch (installed packages will be removed).",
    )
    parser.add_argument(
        "--no-install", action="store_true",
        help="Create/check the venv without installing requirements.",
    )
    parser.add_argument(
        "--launch", action="store_true",
        help="Launch the desktop application after setup.",
    )
    parser.add_argument(
        "--check-only", action="store_true",
        help="Only check the current machine; do not create or modify a venv.",
    )
    parser.add_argument(
        "--check-wii", action="store_true",
        help="Also verify devkitPPC, make, and the GRRLIB development library.",
    )
    args = parser.parse_args()

    print("Wii Channel Creator · Development setup")
    print(f"Platform: {platform.system()} {platform.machine()}")
    print(f"Python:   {platform.python_version()}")
    print(f"uv:       {UV or 'not found (will use venv + pip)'}")
    ensure_supported_python()

    if args.check_only:
        print("\nChecking current Python Tkinter:")
        tkinter_ok = run([sys.executable, "-c", "import tkinter"], check=False).returncode == 0
        print("  " + ("OK: tkinter" if tkinter_ok else "MISSING/BROKEN: tkinter"))
        tools_ok = check_external_tools(Path(sys.executable))
        wii_ok = check_wii_toolchain() if args.check_wii else True
        return 0 if tkinter_ok and tools_ok and wii_ok else 1

    interpreter = create_environment(args.force_venv)
    if not args.no_install:
        install_dependencies(interpreter)

    print("\nChecking virtual environment modules:")
    modules_ok = check_python_modules(interpreter)
    tools_ok = check_external_tools(interpreter)
    wii_ok = check_wii_toolchain() if args.check_wii else True

    print("\nEnvironment interpreter:")
    print(interpreter)
    print("\nTo activate manually:")
    print(r".venv\\Scripts\\activate" if os.name == "nt" else "source .venv/bin/activate")

    if args.launch:
        if not modules_ok or not tools_ok:
            print("Cannot launch: required Python modules or bundled FFmpeg are unavailable.")
            return 1
        launch(interpreter)

    if not modules_ok or not tools_ok or not wii_ok:
        print("\nSetup is incomplete. Resolve the missing components above and rerun.")
        return 1
    print("\nDevelopment environment is ready.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
