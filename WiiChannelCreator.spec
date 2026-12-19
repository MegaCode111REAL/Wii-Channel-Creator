# PyInstaller onedir build; macOS gets a normal .app bundle.
import sys
from PyInstaller.utils.hooks import collect_all

ffmpeg_datas, ffmpeg_binaries, ffmpeg_hiddenimports = collect_all("imageio_ffmpeg")

a = Analysis(
    ["desktop/main.py"],
    pathex=["desktop"],
    binaries=ffmpeg_binaries,
    datas=ffmpeg_datas + [
        ("assets/pac_nRodDb_62_IA4.otf", "assets"),
        ("assets/pac_nRodEb_70_IA4.otf", "assets"),
        ("assets/app-icon.png", "assets"),
        ("assets/app-icon-square.svg", "assets"),
    ],
    hiddenimports=ffmpeg_hiddenimports + [
        "project_tools", "wad_tools", "banner_tools", "channel_assets",
        "libWiiPy.archive.u8", "libWiiPy.archive.lz77",
    ],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=[],
    noarchive=False,
)
pyz = PYZ(a.pure)
exe = EXE(
    pyz,
    a.scripts,
    [],
    exclude_binaries=True,
    name="WiiChannelCreator",
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=True,
    console=False,
    icon="assets/app-icon.ico" if sys.platform == "win32" else None,
)
coll = COLLECT(
    exe,
    a.binaries,
    a.datas,
    strip=False,
    upx=True,
    upx_exclude=[],
    name="WiiChannelCreator",
)
if sys.platform == "darwin":
    app = BUNDLE(
        coll,
        name="WiiChannelCreator.app",
        icon="assets/app-icon.icns",
        bundle_identifier="com.megacode111real.wiichannelcreator",
        info_plist={
            "CFBundleName": "Wii Channel Creator",
            "CFBundleDisplayName": "Wii Channel Creator",
            "CFBundleShortVersionString": "0.2.0",
            "NSPrincipalClass": "NSApplication",
        },
    )
