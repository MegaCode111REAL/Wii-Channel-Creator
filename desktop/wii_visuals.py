#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate Wii-native channel visual assets from ordinary media.

The video becomes a small sequence of RGB5A3 TPL textures, referenced by a
BRLYT picture and an RLTP texture-pattern BRLAN animation. Audio is converted
to DSP-ADPCM BNS. Both are wrapped in IMD5; visual U8 archives use Wii LZ77.
"""
from __future__ import annotations

import hashlib
import math
import struct
import wave
from pathlib import Path
from typing import Iterable

from PIL import Image

IMD5_MAGIC = b"IMD5"
U8_MAGIC = b"\x55\xAA\x38\x2D"
TPL_MAGIC = 0x0020AF30
BANNER_MAX_BYTES = 0x60000
ICON_MAX_BYTES = 0x10000
ADPCM_COEFS = [
    (0, 0), (2048, 0), (0, 2048), (1024, 1024),
    (4096, -2048), (3584, -1536), (3072, -1024), (4608, -2560),
]


class WiiAssetError(ValueError):
    """Raised when an input cannot be converted into a valid Wii asset."""


def _pad(data: bytes, alignment: int) -> bytes:
    return data + bytes((-len(data)) % alignment)


def _section(magic: bytes, body: bytes) -> bytes:
    body = _pad(body, 4)
    return magic + struct.pack(">I", 8 + len(body)) + body


def make_imd5(payload: bytes) -> bytes:
    if len(payload) > 0xFFFFFFFF:
        raise WiiAssetError("IMD5 payload exceeds the 32-bit size field.")
    return (
        IMD5_MAGIC + struct.pack(">I", len(payload)) + bytes(8)
        + hashlib.md5(payload).digest() + payload
    )


def _name_field(name: str, size: int) -> bytes:
    raw = name.encode("ascii")
    if len(raw) >= size:
        raise WiiAssetError(f"BRLYT name is too long: {name}")
    return raw + bytes(size - len(raw))


def pack_u8(tree: dict) -> bytes:
    """Pack a depth-first U8 archive from nested dicts and bytes."""
    nodes: list[list[int]] = []
    names = bytearray(b"\0")
    blobs: list[bytes] = []

    def walk(folder: dict, parent_index: int) -> None:
        for name in sorted(folder, key=str.lower):
            value = folder[name]
            name_offset = len(names)
            names.extend(name.encode("ascii") + b"\0")
            if isinstance(value, dict):
                index = len(nodes)
                nodes.append([1, name_offset, parent_index, 0])
                walk(value, index)
                nodes[index][3] = len(nodes)
            elif isinstance(value, bytes):
                nodes.append([0, name_offset, len(blobs), len(value)])
                blobs.append(value)
            else:
                raise WiiAssetError(f"U8 entry {name!r} must be a directory or bytes.")
    nodes.append([1, 0, 0, 0])
    walk(tree, 0)
    nodes[0][3] = len(nodes)

    header_size = 12 * len(nodes) + len(names)
    data_offset = (0x20 + header_size + 0x1F) & ~0x1F
    node_table = bytearray()
    data_region = bytearray()
    for kind, name_offset, aux, size in nodes:
        if kind == 0:
            absolute_offset = data_offset + len(data_region)
            node_table.extend(struct.pack(">III", name_offset, absolute_offset, size))
            data_region.extend(blobs[aux])
            data_region.extend(bytes((-len(data_region)) % 0x20))
        else:
            node_table.extend(struct.pack(">III", 0x01000000 | name_offset, aux, size))
    header = struct.pack(">IIII", 0x55AA382D, 0x20, header_size, data_offset) + bytes(16)
    body = header + bytes(node_table) + bytes(names)
    if len(body) > data_offset:
        raise WiiAssetError("U8 header exceeds the computed data offset.")
    return bytes(body + bytes(data_offset - len(body)) + data_region)


def lz77_compress(data: bytes) -> bytes:
    """Encode Nintendo's 0x10 LZ77 stream used by Wii banner components."""
    if not data:
        return b"LZ77" + struct.pack("<I", 0x10)
    out = bytearray(b"LZ77" + struct.pack("<I", (len(data) << 8) | 0x10))
    index: dict[bytes, list[int]] = {}
    cursor = 0
    while cursor < len(data):
        flag_position = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if cursor >= len(data):
                break
            best_length = 0
            best_distance = 0
            key = data[cursor:cursor + 3]
            if len(key) == 3:
                candidates = index.get(key, [])
                for previous in reversed(candidates):
                    distance = cursor - previous
                    if distance > 4096:
                        break
                    length = 3
                    while (
                        length < 18 and cursor + length < len(data)
                        and data[previous + length] == data[cursor + length]
                    ):
                        length += 1
                    if length > best_length:
                        best_length = length
                        best_distance = distance
                        if length == 18:
                            break

            consumed = best_length if best_length >= 3 else 1
            if best_length >= 3:
                flags |= 0x80 >> bit
                out.extend(struct.pack(">H", ((best_length - 3) << 12) | (best_distance - 1)))
            else:
                out.append(data[cursor])

            for position in range(cursor, cursor + consumed):
                if position + 3 <= len(data):
                    k = data[position:position + 3]
                    bucket = index.setdefault(k, [])
                    bucket.append(position)
                    while bucket and position - bucket[0] > 4096:
                        bucket.pop(0)
            cursor += consumed
        out[flag_position] = flags
    return _pad(bytes(out), 4)


def make_tpl(image: Image.Image) -> bytes:
    """Encode a single 4x4-tiled RGB5A3 TPL image."""
    image = image.convert("RGBA")
    width, height = image.size
    if width < 1 or height < 1 or width > 1024 or height > 1024:
        raise WiiAssetError(f"Unsupported TPL dimensions: {width}x{height}")
    if width % 4 or height % 4:
        padded = Image.new("RGBA", ((width + 3) & ~3, (height + 3) & ~3), (0, 0, 0, 255))
        padded.alpha_composite(image, (0, 0))
        image = padded
        width, height = image.size

    pixels = image.load()
    texture_data = bytearray()
    for tile_y in range(0, height, 4):
        for tile_x in range(0, width, 4):
            for y in range(4):
                for x in range(4):
                    red, green, blue, alpha = pixels[tile_x + x, tile_y + y]
                    if alpha >= 224:
                        value = (
                            0x8000 | ((red >> 3) << 10)
                            | ((green >> 3) << 5) | (blue >> 3)
                        )
                    else:
                        value = (
                            ((alpha * 7 // 255) << 12)
                            | ((red >> 4) << 8)
                            | ((green >> 4) << 4) | (blue >> 4)
                        )
                    texture_data.extend(struct.pack(">H", value))

    # TPL file header, one texture entry, and its image descriptor.
    tpl_header = struct.pack(">III", TPL_MAGIC, 1, 0x0C)
    image_table = struct.pack(">II", 0x14, 0)
    image_header = struct.pack(
        ">HHIIIIIIfBBBB",
        height, width, 5, 0x40, 0, 0, 1, 1, 0.0, 0, 0, 0, 0,
    )
    header_prefix = tpl_header + image_table + image_header
    if len(header_prefix) > 0x40:
        raise WiiAssetError("Internal TPL header exceeded its 0x40-byte data offset.")
    return header_prefix + bytes(0x40 - len(header_prefix)) + bytes(texture_data)


def _material(name: str, texture_index: int) -> bytes:
    result = _name_field(name, 20)
    result += struct.pack(">4h", 0, 0, 0, 0)
    result += struct.pack(">4h", 255, 255, 255, 255) * 2
    result += b"\xff" * 16 + struct.pack(">I", 0x111)
    result += struct.pack(">HBB", texture_index, 0, 0)
    result += struct.pack(">5f", 0, 0, 0, 1, 1) + bytes((1, 4, 0x1E, 0))
    return result


def make_static_brlyt(texture_names: list[str], width: int, height: int) -> bytes:
    """Make a simple centred layout with one full-canvas picture pane."""
    if not texture_names:
        raise WiiAssetError("At least one texture is required for a BRLYT.")
    names = sorted(texture_names)
    name_table = bytearray()
    texture_entries = bytearray()
    for name in names:
        texture_entries.extend(struct.pack(">II", 8 * len(names) + len(name_table), 0))
        name_table.extend(name.encode("ascii") + b"\0")
    txl = _section(b"txl1", struct.pack(">HH", len(names), 0) + texture_entries + name_table)

    material_name = "Material"
    material = _material(material_name, 0)
    mat_offset = 12
    mat = _section(b"mat1", struct.pack(">HHI", 1, 0, mat_offset) + material)

    lyt = _section(b"lyt1", struct.pack(">B3xff", 1, float(width), float(height)))
    root_pane = _section(
        b"pan1",
        struct.pack(">BBBB", 0x01, 4, 255, 0)
        + _name_field("RootPane", 16) + bytes(8)
        + struct.pack(">3f3f2f2f", 0, 0, 0, 0, 0, 0, 1, 1, float(width), float(height)),
    )
    picture_body = (
        struct.pack(">BBBB", 0x03, 4, 255, 0)
        + _name_field("Picture_00", 16) + bytes(8)
        + struct.pack(">3f3f2f2f", 0, 0, 0, 0, 0, 0, 1, 1, float(width), float(height))
        + struct.pack(">4B", 255, 255, 255, 255) * 4
        + struct.pack(">HBB", 0, 1, 0)
        + struct.pack(">8f", 0, 0, 1, 0, 0, 1, 1, 1)
    )
    picture = _section(b"pic1", picture_body)
    pane_start = _section(b"pas1", b"")
    pane_end = _section(b"pae1", b"")
    group = _section(b"grp1", _name_field("RootGroup", 16) + struct.pack(">HH", 0, 0))
    sections = [lyt, txl, mat, root_pane, pane_start, picture, pane_end, group]
    data = b"".join(sections)
    return b"RLYT" + struct.pack(">HHIHH", 0xFEFF, 8, 16 + len(data), 0x10, len(sections)) + data


def make_pattern_brlan(texture_count: int, pane_name: str = "Material",
                       frames_per_texture: int = 6) -> bytes:
    """Create a looping RLTP texture-pattern animation for a single material."""
    if texture_count < 1 or texture_count > 255:
        raise WiiAssetError("A banner must contain between 1 and 255 texture frames.")
    if frames_per_texture < 1:
        raise WiiAssetError("frames_per_texture must be positive.")
    total_frames = texture_count * frames_per_texture
    keys = b"".join(
        struct.pack(">fHH", float(index * frames_per_texture), index, 0)
        for index in range(texture_count)
    )
    track = struct.pack(">BBBBHHI", 0, 0, 1, 0, texture_count, 0, 12) + keys
    tag_offset = 12
    tag = b"RLTP" + struct.pack(">B3x", 1) + struct.pack(">I", tag_offset + 0) + track
    entry_offset = 24 + 4
    entry = (
        _name_field(pane_name, 20)
        + struct.pack(">BBH", 1, 1, 0)
        + struct.pack(">I", entry_offset)
        + tag
    )
    pai_body = (
        struct.pack(">HBBHHI", total_frames, 1, 0, 0, 1, 0x14)
        + struct.pack(">I", 0x14)
        + entry
    )
    pai = _section(b"pai1", pai_body)
    return b"RLAN" + struct.pack(">HHIHH", 0xFEFF, 8, 16 + len(pai), 0x10, 1) + pai


def _build_visual_bin(u8_tree: dict, output: Path, size_limit: int) -> Path:
    raw_u8 = pack_u8(u8_tree)
    payload = lz77_compress(raw_u8)
    data = make_imd5(payload)
    if len(data) > size_limit:
        raise WiiAssetError(
            f"Generated visual asset is {len(data):,} bytes; Wii limit is {size_limit:,}. "
            "Use a shorter clip or lower-resolution source."
        )
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(output.name + ".tmp")
    try:
        temp.write_bytes(data)
        temp.replace(output)
    except Exception:
        temp.unlink(missing_ok=True)
        raise
    return output


def build_banner_bin(frame_paths: Iterable[Path], output: Path) -> Path:
    """Build an animated banner.bin using one TPL image per sampled video frame."""
    frames = list(frame_paths)
    if not frames:
        raise WiiAssetError("No banner video frames were extracted.")
    if len(frames) > 255:
        raise WiiAssetError("At most 255 video frames can be stored in one banner.")
    texture_files: dict[str, bytes] = {}
    for index, frame_path in enumerate(frames):
        path = Path(frame_path)
        if not path.is_file():
            raise WiiAssetError(f"Missing extracted frame: {path}")
        try:
            with Image.open(path) as image:
                texture_files[f"frame{index:03d}.tpl"] = make_tpl(image.convert("RGBA"))
        except OSError as exc:
            raise WiiAssetError(f"Cannot decode banner frame {path}: {exc}") from exc

    texture_names = sorted(texture_files)
    layout = make_static_brlyt(texture_names, 608, 456)
    animation = make_pattern_brlan(len(texture_names), "Material", frames_per_texture=6)
    tree = {
        "arc": {
            "anim": {"banner_loop.brlan": animation},
            "blyt": {"banner.brlyt": layout},
            "timg": texture_files,
        }
    }
    return _build_visual_bin(tree, output, BANNER_MAX_BYTES)


def _find_app_icon(app_source: Path) -> Path:
    app_source = app_source.expanduser().resolve()
    if app_source.is_dir():
        candidate = app_source / "icon.png"
    elif app_source.is_file() and app_source.suffix.lower() == ".dol":
        candidate = app_source.parent / "icon.png"
    elif app_source.is_file() and app_source.name.lower() == "icon.png":
        candidate = app_source
    else:
        raise WiiAssetError("Choose a Homebrew app folder, its .dol file, or that app's icon.png.")
    if not candidate.is_file():
        raise WiiAssetError(f"No icon.png was found alongside the selected Homebrew app: {candidate}")
    return candidate


def build_static_icon_bin(app_source: Path, output: Path) -> Path:
    """Create a static Wii icon.bin from a selected Homebrew app's icon.png."""
    icon_path = _find_app_icon(app_source)
    try:
        with Image.open(icon_path) as source:
            source = source.convert("RGBA")
            source.thumbnail((128, 96), Image.Resampling.LANCZOS)
            canvas = Image.new("RGBA", (128, 96), (7, 85, 139, 255))
            canvas.alpha_composite(source, ((128 - source.width) // 2, (96 - source.height) // 2))
            tpl = make_tpl(canvas)
    except OSError as exc:
        raise WiiAssetError(f"Cannot decode app icon {icon_path}: {exc}") from exc

    layout = make_static_brlyt(["icon.tpl"], 128, 96)
    # A one-frame looping pattern keeps the icon archive compatible with the
    # common banner/icon directory layout while leaving its image static.
    animation = make_pattern_brlan(1, "Material", frames_per_texture=1)
    tree = {
        "arc": {
            "anim": {"icon.brlan": animation},
            "blyt": {"icon.brlyt": layout},
            "timg": {"icon.tpl": tpl},
        }
    }
    return _build_visual_bin(tree, output, ICON_MAX_BYTES)


def _adpcm_encode(samples: list[int]) -> bytes:
    """Encode mono PCM16 into Nintendo DSP-ADPCM, 14 samples per 8-byte frame."""
    encoded = bytearray()
    hist1 = 0
    hist2 = 0
    for start in range(0, len(samples), 14):
        block = samples[start:start + 14]
        block += [0] * (14 - len(block))
        best = None
        for predictor, (coef1, coef2) in enumerate(ADPCM_COEFS):
            for scale in range(12):
                prev1, prev2 = hist1, hist2
                nibbles: list[int] = []
                error = 0
                for sample in block:
                    prediction = (coef1 * prev1 + coef2 * prev2 + 1024) >> 11
                    quantized = int(round((sample - prediction) / (1 << scale)))
                    quantized = max(-8, min(7, quantized))
                    decoded = max(-32768, min(32767, prediction + (quantized << scale)))
                    error += (decoded - sample) ** 2
                    nibbles.append(quantized & 15)
                    prev2, prev1 = prev1, decoded
                if best is None or error < best[0]:
                    best = (error, predictor, scale, nibbles, prev1, prev2)
                if error == 0:
                    break
        assert best is not None
        _, predictor, scale, nibbles, hist1, hist2 = best
        encoded.append((predictor << 4) | scale)
        for index in range(0, 14, 2):
            encoded.append((nibbles[index] << 4) | nibbles[index + 1])
    return bytes(encoded)


def _make_bns(samples: list[int], sample_rate: int = 32000) -> bytes:
    if not samples:
        raise WiiAssetError("The source video contains no audio samples.")
    if not 8000 <= sample_rate <= 48000:
        raise WiiAssetError("BNS sample rate must be between 8 kHz and 48 kHz.")
    adpcm = _adpcm_encode(samples)
    coefs = b"".join(struct.pack(">hh", *pair) for pair in ADPCM_COEFS)
    info = struct.pack(">BBBBHHIIII", 0, 0, 1, 0, sample_rate, 0, 0, len(samples), 0x18, 0)
    info += struct.pack(">I", 0x1C)
    info += struct.pack(">III", 0, 0x28, 0)
    # Initial predictor history is zero; the first frame's predictor byte is stored.
    first_header = adpcm[0] if adpcm else 0
    info += coefs + struct.pack(">HHhhHhhH", 0, first_header, 0, 0, 0, 0, 0, 0)
    info = b"INFO" + struct.pack(">I", 8 + len(info)) + info
    info = _pad(info, 0x20)
    info = info[:4] + struct.pack(">I", len(info)) + info[8:]
    data_section = b"DATA" + struct.pack(">I", 8 + len(adpcm)) + adpcm
    data_section = _pad(data_section, 0x20)
    total_size = 0x20 + len(info) + len(data_section)
    header = (
        b"BNS " + struct.pack(
            ">IIHHIIII", 0xFEFF0100, total_size, 0x20, 2,
            0x20, len(info), 0x20 + len(info), len(data_section),
        )
    )
    return header + info + data_section


def build_sound_bin(wav_path: Path, output: Path) -> Path:
    """Convert a video-extracted PCM16 WAV to IMD5-wrapped DSP-ADPCM BNS."""
    wav_path = wav_path.expanduser().resolve()
    try:
        with wave.open(str(wav_path), "rb") as audio:
            if audio.getcomptype() != "NONE" or audio.getsampwidth() != 2:
                raise WiiAssetError("Audio must be uncompressed 16-bit PCM WAV.")
            if audio.getnchannels() != 1:
                raise WiiAssetError("Extract the video audio as mono before BNS conversion.")
            rate = audio.getframerate()
            if not 8000 <= rate <= 48000:
                raise WiiAssetError("WAV sample rate must be between 8 kHz and 48 kHz.")
            if audio.getnframes() <= 0:
                raise WiiAssetError("WAV audio has no samples.")
            raw = audio.readframes(audio.getnframes())
    except (OSError, wave.Error, EOFError) as exc:
        raise WiiAssetError(f"Cannot read source WAV: {exc}") from exc
    samples = list(struct.unpack("<" + "h" * (len(raw) // 2), raw))
    bns = _make_bns(samples, rate)
    output = output.expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(output.name + ".tmp")
    try:
        temp.write_bytes(make_imd5(bns))
        temp.replace(output)
    except Exception:
        temp.unlink(missing_ok=True)
        raise
    return output


def verify_imd5(path: Path) -> bytes:
    data = Path(path).read_bytes()
    if len(data) < 0x20 or data[:4] != IMD5_MAGIC:
        raise WiiAssetError(f"Missing IMD5 header: {path}")
    size = struct.unpack(">I", data[4:8])[0]
    payload = data[0x20:]
    if size != len(payload) or data[8:16] != bytes(8):
        raise WiiAssetError(f"Invalid IMD5 size/reserved fields: {path}")
    if hashlib.md5(payload).digest() != data[16:32]:
        raise WiiAssetError(f"Invalid IMD5 checksum: {path}")
    return payload
