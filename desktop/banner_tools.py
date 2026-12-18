#!/usr/bin/env python3
"""Build the outer 00000000.app channel-banner container.

This tool does not generate banner/icon animations or TPL textures. It validates
user-supplied meta/banner.bin, meta/icon.bin and meta/sound.bin components,
then creates the IMET + U8 wrapper used by a channel's first content file.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import struct
import sys
import tempfile
import wave
from pathlib import Path

from libWiiPy.archive.lz77 import decompress_lz77
from libWiiPy.archive.u8 import IMETHeader, U8Archive, pack_u8

U8_MAGIC = b"\x55\xAA\x38\x2D"
IMD5_MAGIC = b"IMD5"
IMD5_HEADER_SIZE = 0x20
CHANNEL_BUILD_TAG_SIZE = 0x40
COMPONENTS = ("banner.bin", "icon.bin", "sound.bin")
SOUND_MAGICS = (b"RIFF", b"BNS ", b"FORM")


class BannerBuildError(ValueError):
    """Raised when supplied channel banner components are invalid."""


def _make_imd5(payload: bytes) -> bytes:
    """Wrap a payload in a Wii IMD5 header."""
    return (
        IMD5_MAGIC
        + struct.pack(">I", len(payload))
        + bytes(8)
        + hashlib.md5(payload).digest()
        + payload
    )


def build_sound_bin(wav_path: Path, output: Path) -> Path:
    """Convert a PCM WAV into the IMD5-wrapped sound.bin used in channel banners."""
    wav_path = wav_path.expanduser().resolve()
    output = output.expanduser().resolve()
    if not wav_path.is_file():
        raise BannerBuildError(f"Audio file does not exist: {wav_path}")
    if output == wav_path:
        raise BannerBuildError("sound.bin output must not overwrite the source WAV.")

    try:
        with wave.open(str(wav_path), "rb") as audio:
            if audio.getcomptype() != "NONE":
                raise BannerBuildError("Wii WAV sound.bin requires uncompressed PCM audio.")
            if audio.getsampwidth() != 2:
                raise BannerBuildError("Wii WAV sound.bin requires 16-bit PCM audio.")
            if audio.getnchannels() not in (1, 2):
                raise BannerBuildError("Wii WAV sound.bin must be mono or stereo.")
            if audio.getframerate() < 8000 or audio.getframerate() > 48000:
                raise BannerBuildError("WAV sample rate must be between 8 kHz and 48 kHz.")
            if audio.getnframes() < 1:
                raise BannerBuildError("WAV audio contains no samples.")
    except (wave.Error, EOFError) as exc:
        raise BannerBuildError(f"Invalid WAV audio: {exc}") from exc

    payload = wav_path.read_bytes()
    if len(payload) < 12 or payload[:4] != b"RIFF" or payload[8:12] != b"WAVE":
        raise BannerBuildError("Input is not a RIFF/WAVE file.")
    output.parent.mkdir(parents=True, exist_ok=True)
    data = _make_imd5(payload)
    _read_imd5_from_bytes(data, "generated sound.bin")

    temp_output = output.with_name(output.name + ".tmp")
    try:
        temp_output.write_bytes(data)
        _read_imd5(temp_output, "generated sound.bin")
        temp_output.replace(output)
    except Exception:
        temp_output.unlink(missing_ok=True)
        raise
    return output


def _read_imd5_from_bytes(data: bytes, label: str) -> bytes:
    if len(data) < IMD5_HEADER_SIZE or data[:4] != IMD5_MAGIC:
        raise BannerBuildError(f"{label} must have a 32-byte IMD5 header.")
    declared_size = struct.unpack(">I", data[4:8])[0]
    if declared_size != len(data) - IMD5_HEADER_SIZE:
        raise BannerBuildError(f"{label} has an incorrect IMD5 payload size.")
    if data[8:16] != bytes(8):
        raise BannerBuildError(f"{label} IMD5 reserved bytes are not zero.")
    payload = data[IMD5_HEADER_SIZE:]
    if hashlib.md5(payload).digest() != data[16:32]:
        raise BannerBuildError(f"{label} IMD5 checksum does not match.")
    return payload


def _read_imd5(path: Path, label: str) -> tuple[bytes, bytes]:
    try:
        data = path.read_bytes()
    except OSError as exc:
        raise BannerBuildError(f"Cannot read {label}: {path}: {exc}") from exc

    if len(data) < IMD5_HEADER_SIZE or data[:4] != IMD5_MAGIC:
        raise BannerBuildError(f"{label} must have a 32-byte IMD5 header.")
    declared_size = struct.unpack(">I", data[4:8])[0]
    if declared_size != len(data) - IMD5_HEADER_SIZE:
        raise BannerBuildError(
            f"{label} IMD5 size mismatch: header says {declared_size}, "
            f"actual payload is {len(data) - IMD5_HEADER_SIZE} bytes."
        )
    if data[8:16] != bytes(8):
        raise BannerBuildError(f"{label} IMD5 reserved bytes are not zero.")
    payload = data[IMD5_HEADER_SIZE:]
    if hashlib.md5(payload).digest() != data[16:32]:
        raise BannerBuildError(f"{label} IMD5 checksum does not match its payload.")
    return data, payload


def _unwrap_lz77(payload: bytes, label: str) -> bytes:
    if payload.startswith(b"LZ77") or (payload and payload[0] == 0x10):
        try:
            return decompress_lz77(payload)
        except Exception as exc:
            raise BannerBuildError(f"{label} contains invalid Wii LZ77 data: {exc}") from exc
    return payload


def _validate_banner_archive(payload: bytes, label: str) -> None:
    inner = _unwrap_lz77(payload, label)
    if not inner.startswith(U8_MAGIC):
        raise BannerBuildError(
            f"{label} payload must be a U8 archive or a Wii LZ77-compressed U8 archive."
        )
    try:
        archive = U8Archive()
        archive.load(inner)
    except Exception as exc:
        raise BannerBuildError(f"{label} contains an invalid U8 archive: {exc}") from exc


def _validate_sound(payload: bytes) -> None:
    sound_data = _unwrap_lz77(payload, "sound.bin")
    if not sound_data.startswith(SOUND_MAGICS):
        raise BannerBuildError(
            "sound.bin payload must be RIFF/WAV, BNS, FORM/AIFF, or LZ77-compressed supported audio."
        )


def validate_banner_components(meta_dir: Path) -> dict[str, bytes]:
    """Read and validate the three required IMD5-wrapped Wii banner components."""
    meta_dir = meta_dir.expanduser().resolve()
    if not meta_dir.is_dir():
        raise BannerBuildError(f"Component directory does not exist: {meta_dir}")

    components: dict[str, bytes] = {}
    payloads: dict[str, bytes] = {}
    for name in COMPONENTS:
        path = meta_dir / name
        if not path.is_file():
            raise BannerBuildError(f"Missing required component: {path}")
        components[name], payloads[name] = _read_imd5(path, name)

    _validate_banner_archive(payloads["banner.bin"], "banner.bin")
    _validate_banner_archive(payloads["icon.bin"], "icon.bin")
    _validate_sound(payloads["sound.bin"])
    return components


def _verify_output(data: bytes, title: str, sizes: list[int]) -> None:
    if len(data) < 0x40 + 0x600 + 4:
        raise BannerBuildError("Generated channel banner is unexpectedly small.")
    if data[0x80:0x84] != b"IMET":
        raise BannerBuildError("Generated channel banner does not contain IMET at offset 0x80.")
    try:
        # libWiiPy 0.6.0's combined IMET+U8 loader leaves its stream at the U8
        # magic instead of after it. Parse the two documented regions separately.
        archive = U8Archive()
        archive.load(data[0x640:])
        imet = IMETHeader()
        imet.load(data[0x40:0x640])
    except Exception as exc:
        raise BannerBuildError(f"Generated channel banner failed U8/IMET verification: {exc}") from exc

    if imet.magic != "IMET":
        raise BannerBuildError("Generated channel banner is missing a parsed IMET header.")
    if imet.channel_names[1] != title:
        raise BannerBuildError("Generated IMET title did not round-trip correctly.")
    if imet.sizes != sizes:
        raise BannerBuildError("Generated IMET component sizes did not round-trip correctly.")
    file_names = set(archive.file_name_list)
    required_names = {"meta", *COMPONENTS}
    if not required_names.issubset(file_names):
        missing = sorted(required_names - file_names)
        raise BannerBuildError(
            "Generated U8 archive is missing entries: " + ", ".join(missing)
            + " (parsed: " + ", ".join(archive.file_name_list) + ")"
        )


def build_channel_banner_app(meta_dir: Path, output: Path, title: str) -> Path:
    """Build a channel 00000000.app from pre-existing, valid banner components."""
    title = title.strip()
    if not title:
        raise BannerBuildError("Channel title cannot be empty.")
    if len(title) > 42:
        raise BannerBuildError("Channel title cannot exceed 42 characters.")
    if any(ord(char) < 0x20 for char in title):
        raise BannerBuildError("Channel title cannot contain control characters.")

    components = validate_banner_components(meta_dir)
    # IMET stores component lengths in icon, banner, sound order.
    sizes = [len(components[name]) for name in ("icon.bin", "banner.bin", "sound.bin")]

    output = output.expanduser().resolve()
    if output in [(meta_dir.expanduser().resolve() / name).resolve() for name in COMPONENTS]:
        raise BannerBuildError("Output must not overwrite one of the input components.")
    output.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="wcc-banner-") as temp:
        root = Path(temp)
        meta = root / "meta"
        meta.mkdir()
        for name, data in components.items():
            (meta / name).write_bytes(data)

        # Build the standard U8 archive, then prepend the channel-specific
        # build tag and IMET header. libWiiPy 0.6.0 parses these structures,
        # but its U8Archive.dump() does not yet write them for us.
        u8_data = pack_u8(root)

        imet = IMETHeader()
        imet.create(
            sizes,
            [(IMETHeader.LocalizedTitles.TITLE_ENGLISH, title)],
        )
        # IMETHeader.dump() contributes its own 0x40-byte prefix. The extra
        # 0x40-byte channel build tag places the IMET magic at file offset 0x80.
        final_data = bytes(CHANNEL_BUILD_TAG_SIZE) + imet.dump() + u8_data
        _verify_output(final_data, title, sizes)

        temp_output = output.with_name(output.name + ".tmp")
        try:
            temp_output.write_bytes(final_data)
            # Verify the exact bytes written before replacing the destination.
            _verify_output(temp_output.read_bytes(), title, sizes)
            temp_output.replace(output)
        except Exception:
            temp_output.unlink(missing_ok=True)
            raise

    return output


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Build a Wii channel 00000000.app from valid banner components."
    )
    parser.add_argument("--meta-dir", type=Path, required=True,
                        help="Folder containing banner.bin, icon.bin and sound.bin.")
    parser.add_argument("--title", required=True,
                        help="English channel title (maximum 42 characters).")
    parser.add_argument("--output", type=Path, default=Path("00000000.app"),
                        help="Output file (default: 00000000.app).")
    args = parser.parse_args(argv)

    try:
        output = build_channel_banner_app(args.meta_dir, args.output, args.title)
        print(f"Created channel banner content: {output}")
        print("Verified IMET header, component checksums, and outer U8 structure.")
        print("Note: banner animation/layout/texture contents were supplied by you and are not edited here.")
        return 0
    except (OSError, BannerBuildError, ValueError) as exc:
        print(f"Banner build failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
