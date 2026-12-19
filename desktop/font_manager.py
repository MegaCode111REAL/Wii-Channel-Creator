"""Register the bundled Wii bitmap OpenType fonts for the current process."""
from __future__ import annotations
import ctypes
import ctypes.util
import os
import platform
import sys
from pathlib import Path


def resource_path(relative: str) -> Path:
    base = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent.parent))
    return base / relative


def _register_macos(path: Path) -> bool:
    cf = ctypes.CDLL("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation")
    ct = ctypes.CDLL("/System/Library/Frameworks/CoreText.framework/CoreText")
    create_url = cf.CFURLCreateFromFileSystemRepresentation
    create_url.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_long, ctypes.c_bool]
    create_url.restype = ctypes.c_void_p
    cf.CFRelease.argtypes = [ctypes.c_void_p]
    register = ct.CTFontManagerRegisterFontsForURL
    register.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p]
    register.restype = ctypes.c_bool
    encoded = os.fsencode(path)
    url = create_url(None, encoded, len(encoded), False)
    if not url:
        return False
    try:
        return bool(register(url, 1, None))  # Process-only registration.
    finally:
        cf.CFRelease(url)


def _register_windows(path: Path) -> bool:
    gdi = ctypes.WinDLL("gdi32", use_last_error=True)
    user = ctypes.WinDLL("user32", use_last_error=True)
    add = gdi.AddFontResourceExW
    add.argtypes = [ctypes.c_wchar_p, ctypes.c_uint, ctypes.c_void_p]
    add.restype = ctypes.c_int
    result = add(str(path), 0x10, None)  # FR_PRIVATE: not installed system-wide.
    if result:
        user.SendMessageTimeoutW(0xFFFF, 0x001D, 0, 0, 0x0002, 1000, None)
    return bool(result)


def _register_linux(path: Path) -> bool:
    name = ctypes.util.find_library("fontconfig")
    if not name:
        return False
    fc = ctypes.CDLL(name)
    fc.FcConfigGetCurrent.restype = ctypes.c_void_p
    config = fc.FcConfigGetCurrent()
    if not config:
        return False
    add = fc.FcConfigAppFontAddFile
    add.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
    add.restype = ctypes.c_int
    build = fc.FcConfigBuildFonts
    build.argtypes = [ctypes.c_void_p]
    build.restype = ctypes.c_int
    if not add(config, os.fsencode(path)):
        return False
    build(config)
    return True


def configure_bundled_fonts(fallback_family: str) -> tuple[str, str]:
    """Register DB regular and EB bold without installing fonts globally."""
    regular = resource_path("assets/pac_nRodDb_62_IA4.otf")
    bold = resource_path("assets/pac_nRodEb_70_IA4.otf")
    register = {
        "Darwin": _register_macos,
        "Windows": _register_windows,
        "Linux": _register_linux,
    }.get(platform.system())
    if register is None:
        return fallback_family, fallback_family
    regular_family = fallback_family
    bold_family = fallback_family
    try:
        if regular.is_file() and register(regular):
            regular_family = "pac_nRodDb_62_IA4"
        if bold.is_file() and register(bold):
            bold_family = "pac_nRodEb_70_IA4"
    except (OSError, AttributeError, TypeError):
        return fallback_family, fallback_family
    if regular_family == fallback_family:
        return fallback_family, fallback_family
    if bold_family == fallback_family:
        bold_family = regular_family
    return regular_family, bold_family
