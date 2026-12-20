#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 RiftWii contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Create Wii Menu banner and icon assets from images/video frames and BNS audio.

The U8, LZ77, IMD5, TPL, BRLYT, BRLAN and DSP-ADPCM/BNS writers in this
module are adapted from RiftWii's GPL-3.0-or-later tools/make_channel.py:
https://github.com/KakarottoCake/Riftwii/tree/b01abc8f331edce5e256be25ec744192be29ebe2

The output contains standard Wii channel component formats. It does not
create a title ticket/TMD, sign or encrypt a WAD, or install a channel.
"""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path
from typing import Iterable

from PIL import Image, ImageOps

BANNER_LIMIT = 0x60000
ICON_LIMIT = 0x10000
SOUND_LIMIT = 0x10000
ADPCM_COEFS = [
    (0, 0), (2048, 0), (0, 2048), (1024, 1024),
    (4096, -2048), (3584, -1536), (3072, -1024), (4608, -2560),
]


class ChannelAssetError(ValueError):
    """Raised when source media cannot be encoded as a Wii channel asset."""


def pad4(data: bytes) -> bytes:
    return data + bytes((-len(data)) % 4)


def section(magic: bytes, body: bytes) -> bytes:
    body = pad4(body)
    return magic + struct.pack(">I", 8 + len(body)) + body


def name_field(name: str, size: int) -> bytes:
    raw = name.encode("ascii")
    if len(raw) >= size:
        raise ChannelAssetError(f"Name is too long for Wii layout: {name}")
    return raw + bytes(size - len(raw))


class Node:
    """One BRLYT pane or picture pane."""
    def __init__(
        self,
        name: str,
        texture: str | None = None,
        *,
        position: tuple[float, float] = (0, 0),
        size: tuple[float, float] = (0, 0),
        alpha: int = 255,
    ) -> None:
        self.name = name
        self.texture = texture
        self.position = position
        self.size = size
        self.alpha = alpha
        self.children: list[Node] = []


def make_tpl(image: Image.Image) -> bytes:
    """Encode one image as a 4x4-tiled RGB5A3 TPL texture."""
    image = image.convert("RGBA")
    width, height = image.size
    if width < 4 or height < 4 or width % 4 or height % 4:
        raise ChannelAssetError("TPL image dimensions must be positive multiples of four.")
    if width > 1024 or height > 1024:
        raise ChannelAssetError(f"TPL dimensions exceed the Wii limit: {width}x{height}")

    pixels = image.load()
    payload = bytearray()
    for tile_y in range(0, height, 4):
        for tile_x in range(0, width, 4):
            for y in range(tile_y, tile_y + 4):
                for x in range(tile_x, tile_x + 4):
                    red, green, blue, alpha = pixels[x, y]
                    if alpha >= 224:
                        value = (
                            0x8000 | ((red & 0xF8) << 7)
                            | ((green & 0xF8) << 2) | ((blue & 0xF8) >> 3)
                        )
                    else:
                        value = (
                            ((alpha & 0xE0) << 7) | ((red & 0xF0) << 4)
                            | (green & 0xF0) | ((blue & 0xF0) >> 4)
                        )
                    payload.extend(struct.pack(">H", value))

    header = (
        struct.pack(">III", 0x0020AF30, 1, 0x0C)
        + struct.pack(">II", 0x14, 0)
        + struct.pack(">HHIIIIIIfBBBB",
                      height, width, 5, 0x40, 0, 0, 1, 1, 0.0, 0, 0, 0, 0)
    )
    if len(header) > 0x40:
        raise ChannelAssetError("TPL image header exceeded its 0x40-byte texture offset.")
    return header + bytes(0x40 - len(header)) + bytes(payload)


def make_brlyt(root: Node, texture_names: Iterable[str], canvas: tuple[int, int]) -> bytes:
    """Create a simple picture-pane layout. The root's children are rendered over one another."""
    textures = sorted(set(texture_names))
    if not textures:
        raise ChannelAssetError("BRLYT requires at least one texture.")

    materials: list[bytes] = []
    panes: list[bytes] = []

    def pane_body(node: Node) -> bytes:
        return (
            struct.pack(">BBBB", 0x03, 4, node.alpha, 0)
            + name_field(node.name, 16)
            + bytes(8)
            + struct.pack(
                ">3f3f2f2f",
                node.position[0], node.position[1], 0,
                0, 0, 0,
                1, 1,
                node.size[0], node.size[1],
            )
        )

    def emit(node: Node) -> None:
        if node.texture is None:
            panes.append(section(
                b"pan1",
                struct.pack(">BBBB", 0x01, 4, node.alpha, 0)
                + name_field(node.name, 16) + bytes(8)
                + struct.pack(">3f3f2f2f", 0, 0, 0, 0, 0, 0, 1, 1,
                              node.size[0], node.size[1]),
            ))
        else:
            if node.texture not in textures:
                raise ChannelAssetError(f"BRLYT references unknown texture {node.texture}.")
            material_index = len(materials)
            material = name_field(node.name, 20)
            material += struct.pack(">4h", 0, 0, 0, 0)
            material += struct.pack(">4h", 255, 255, 255, 255) * 2
            material += b"\xff" * 16 + struct.pack(">I", 0x111)
            material += struct.pack(">HBB", textures.index(node.texture), 0, 0)
            material += struct.pack(">5f", 0, 0, 0, 1, 1) + bytes((1, 4, 0x1E, 0))
            materials.append(material)
            picture_body = pane_body(node)
            picture_body += struct.pack(">4B", 255, 255, 255, 255) * 4
            picture_body += struct.pack(">HBB", material_index, 1, 0)
            picture_body += struct.pack(">8f", 0, 0, 1, 0, 0, 1, 1, 1)
            panes.append(section(b"pic1", picture_body))
        if node.children:
            panes.append(section(b"pas1", b""))
            for child in node.children:
                emit(child)
            panes.append(section(b"pae1", b""))

    for child in root.children:
        emit(child)

    name_data = bytearray()
    texture_entries = bytearray()
    for name in textures:
        texture_entries.extend(struct.pack(">II", 8 * len(textures) + len(name_data), 0))
        name_data.extend(name.encode("ascii") + b"\0")
    txl = section(
        b"txl1",
        struct.pack(">HH", len(textures), 0) + bytes(texture_entries) + bytes(name_data),
    )

    material_table_size = 12 + 4 * len(materials)
    offsets, current = bytearray(), material_table_size
    for item in materials:
        offsets.extend(struct.pack(">I", current))
        current += len(item)
    mat = section(
        b"mat1",
        struct.pack(">HH", len(materials), 0) + bytes(offsets) + b"".join(materials),
    )
    lyt = section(b"lyt1", struct.pack(">B3xff", 1, float(canvas[0]), float(canvas[1])))
    root_pane = section(
        b"pan1",
        struct.pack(">BBBB", 0x01, 4, 255, 0)
        + name_field("RootPane", 16) + bytes(8)
        + struct.pack(">3f3f2f2f", 0, 0, 0, 0, 0, 0, 1, 1,
                      float(canvas[0]), float(canvas[1])),
    )
    group = section(b"grp1", name_field("RootGroup", 16) + struct.pack(">HH", 0, 0))
    parts = [lyt, txl, mat, root_pane, section(b"pas1", b"")] + panes + [
        section(b"pae1", b""), group
    ]
    body = b"".join(parts)
    return b"RLYT" + struct.pack(">HHIHH", 0xFEFF, 0x0008, 16 + len(body), 0x10, len(parts)) + body


def make_brlan(frames: int, tracks: dict[tuple[str, str], list[tuple[float, float, float]]]) -> bytes:
    """Create a looping BRLAN with RLVC alpha tracks."""
    entries_by_pane: dict[str, list[tuple[bytes, int, list[tuple[float, float, float]]]]] = {}
    for (pane, target), keys in tracks.items():
        if target != "alpha":
            raise ChannelAssetError(f"Unsupported BRLAN target: {target}")
        entries_by_pane.setdefault(pane, []).append((b"RLVC", 16, keys))

    entries = []
    for pane, groups in entries_by_pane.items():
        tags = []
        for magic in (b"RLPA", b"RLVC"):
            items = [(index, keys) for tag_magic, index, keys in groups if tag_magic == magic]
            if not items:
                continue
            blobs = []
            for index, keys in sorted(items):
                blob = struct.pack(">BBBBHHI", 0, index, 2, 0, len(keys), 0, 12)
                blob += b"".join(struct.pack(">3f", *key) for key in keys)
                blobs.append(blob)
            tag_head = 8 + 4 * len(blobs)
            offsets, current = bytearray(), tag_head
            for blob in blobs:
                offsets.extend(struct.pack(">I", current))
                current += len(blob)
            tags.append(magic + struct.pack(">B3x", len(blobs),) + bytes(offsets) + b"".join(blobs))
        entry_head = 24 + 4 * len(tags)
        offsets, current = bytearray(), entry_head
        for tag in tags:
            offsets.extend(struct.pack(">I", current))
            current += len(tag)
        entries.append(
            name_field(pane, 20)
            + struct.pack(">BBH", len(tags), 0, 0)
            + bytes(offsets)
            + b"".join(tags)
        )

    pai_head = 0x14 + 4 * len(entries)
    offsets, current = bytearray(), pai_head
    for entry in entries:
        offsets.extend(struct.pack(">I", current))
        current += len(entry)
    pai_body = (
        struct.pack(">HBBHHI", frames, 1, 0, 0, len(entries), 0x14)
        + bytes(offsets)
        + b"".join(entries)
    )
    pai = section(b"pai1", pai_body)
    return b"RLAN" + struct.pack(">HHIHH", 0xFEFF, 0x0008, 16 + len(pai), 0x10, 1) + pai


def make_u8(tree: dict) -> bytes:
    """Pack a depth-first U8 archive tree."""
    nodes: list[list[int]] = []
    names = bytearray(b"\0")
    blobs: list[bytes] = []

    def walk(directory: dict, parent: int) -> None:
        for name in sorted(directory, key=str.lower):
            value = directory[name]
            name_offset = len(names)
            names.extend(name.encode("ascii") + b"\0")
            if isinstance(value, dict):
                index = len(nodes)
                nodes.append([1, name_offset, parent, 0])
                walk(value, index)
                nodes[index][3] = len(nodes)
            else:
                nodes.append([0, name_offset, len(blobs), len(value)])
                blobs.append(value)

    nodes.append([1, 0, 0, 0])
    walk(tree, 0)
    nodes[0][3] = len(nodes)
    header_size = 12 * len(nodes) + len(names)
    # U8 archive data starts on a 0x40-byte boundary (not merely 0x20).
    data_offset = (0x20 + header_size + 0x3F) & ~0x3F
    node_data, data_region = bytearray(), bytearray()
    for kind, name_offset, aux, size in nodes:
        if kind == 0:
            absolute_offset = data_offset + len(data_region)
            node_data.extend(struct.pack(">III", name_offset, absolute_offset, size))
            data_region.extend(blobs[aux])
            data_region.extend(bytes((-len(data_region)) % 0x20))
        else:
            node_data.extend(struct.pack(">III", 0x01000000 | name_offset, aux, size))
    header = struct.pack(">IIII", 0x55AA382D, 0x20, header_size, data_offset) + bytes(16)
    body = header + bytes(node_data) + bytes(names)
    return bytes(body + bytes(data_offset - len(body)) + data_region)


def compress_lz77(data: bytes) -> bytes:
    """Nintendo LZ77 type 0x10 as used in Wii channel components."""
    output = bytearray(b"LZ77" + struct.pack("<I", (len(data) << 8) | 0x10))
    index: dict[bytes, list[int]] = {}
    cursor = 0
    while cursor < len(data):
        flag_position = len(output)
        output.append(0)
        flags = 0
        for bit in range(8):
            if cursor >= len(data):
                break
            best_length = best_distance = 0
            key = data[cursor:cursor + 3]
            if len(key) == 3:
                for previous in reversed(index.get(key, [])):
                    if cursor - previous > 4096:
                        break
                    length = 3
                    while (length < 18 and cursor + length < len(data)
                           and data[previous + length] == data[cursor + length]):
                        length += 1
                    if length > best_length:
                        best_length, best_distance = length, cursor - previous
                        if length == 18:
                            break
            consumed = best_length if best_length >= 3 else 1
            if best_length >= 3:
                flags |= 0x80 >> bit
                output.extend(struct.pack(">H", ((best_length - 3) << 12) | (best_distance - 1)))
            else:
                output.append(data[cursor])
            for position in range(cursor, cursor + consumed):
                if position + 3 <= len(data):
                    positions = index.setdefault(data[position:position + 3], [])
                    positions.append(position)
            cursor += consumed
        output[flag_position] = flags
    return bytes(output + bytes((-len(output)) % 4))


def make_imd5(payload: bytes) -> bytes:
    return (
        b"IMD5" + struct.pack(">I", len(payload)) + bytes(8)
        + hashlib.md5(payload).digest() + payload
    )


def encode_dsp_adpcm(samples: list[int]) -> bytes:
    """Encode 16-bit PCM to Nintendo DSP-ADPCM (14 samples per frame)."""
    output = bytearray()
    history1 = history2 = 0
    for start in range(0, len(samples), 14):
        block = samples[start:start + 14]
        block += [0] * (14 - len(block))
        best = None
        for predictor, (coef1, coef2) in enumerate(ADPCM_COEFS):
            for scale in range(12):
                previous1, previous2 = history1, history2
                nibbles = []
                error = 0
                for sample in block:
                    prediction = (coef1 * previous1 + coef2 * previous2 + 1024) >> 11
                    quantized = int(round((sample - prediction) / (1 << scale)))
                    quantized = max(-8, min(7, quantized))
                    decoded = max(-32768, min(32767, prediction + (quantized << scale)))
                    error += (decoded - sample) ** 2
                    nibbles.append(quantized & 15)
                    previous2, previous1 = previous1, decoded
                if best is None or error < best[0]:
                    best = (error, predictor, scale, nibbles, previous1, previous2)
                if error == 0:
                    break
        if best is None:
            raise ChannelAssetError("DSP-ADPCM encoding failed.")
        _, predictor, scale, nibbles, history1, history2 = best
        output.append((predictor << 4) | scale)
        for index in range(0, 14, 2):
            output.append((nibbles[index] << 4) | nibbles[index + 1])
    return bytes(output)


def make_bns(sample_rate: int, samples: list[int]) -> bytes:
    """Build the BNS audio stream from the public BNS/DSP-ADPCM structure."""
    if not samples:
        raise ChannelAssetError("The banner video contains no audio samples.")
    if not 8000 <= sample_rate <= 48000:
        raise ChannelAssetError("BNS sample rate must be between 8 kHz and 48 kHz.")
    adpcm = encode_dsp_adpcm(samples)
    coefs = b"".join(struct.pack(">hh", *pair) for pair in ADPCM_COEFS)
    info = struct.pack(">BBBBHHIIII", 0, 0, 1, 0, sample_rate, 0, 0, len(samples), 0x18, 0)
    info += struct.pack(">I", 0x1C)
    info += struct.pack(">III", 0, 0x28, 0)
    info += coefs + struct.pack(">HHhhHhhH", 0, adpcm[0], 0, 0, 0, 0, 0, 0)
    info = b"INFO" + struct.pack(">I", 8 + len(info)) + info
    info += bytes((-len(info)) % 0x20)
    info = info[:4] + struct.pack(">I", len(info)) + info[8:]
    body = b"DATA" + struct.pack(">I", 8 + len(adpcm)) + adpcm
    body += bytes((-len(body)) % 0x20)
    total_size = 0x20 + len(info) + len(body)
    header = b"BNS " + struct.pack(
        ">IIHHIIII", 0xFEFF0100, total_size, 0x20, 2,
        0x20, len(info), 0x20 + len(info), len(body),
    )
    return header + info + body


def _resize_frame(image: Image.Image, canvas: tuple[int, int]) -> Image.Image:
    return ImageOps.fit(
        image.convert("RGBA"), canvas, method=Image.Resampling.LANCZOS,
        centering=(0.5, 0.5),
    )


def _animation_tracks(frame_names: list[str], loop_frames: int) -> dict:
    """Create one-hot pane-alpha tracks, switching the visible texture each sample."""
    if not frame_names:
        raise ChannelAssetError("No frames were supplied.")
    if loop_frames < len(frame_names):
        raise ChannelAssetError("The BRLAN loop is too short for the supplied frames.")
    interval = loop_frames / len(frame_names)
    tracks = {}
    for index, name in enumerate(frame_names):
        start = index * interval
        end = (index + 1) * interval
        initial = 255.0 if index == 0 else 0.0
        keys = [(0.0, initial, 0.0)]
        if start > 0:
            keys.extend([(max(0.0, start - 0.05), 0.0, 0.0), (start, 255.0, 0.0)])
        if end < loop_frames:
            keys.extend([(max(start, end - 0.05), 255.0, 0.0), (end, 0.0, 0.0)])
        else:
            keys.extend([(max(start, end - 0.05), 255.0, 0.0), (float(loop_frames), initial, 0.0)])
        tracks[(name, "alpha")] = keys
    return tracks


def build_animated_asset(
    frame_paths: Iterable[Path],
    output: Path,
    *,
    asset_name: str,
    canvas: tuple[int, int],
    texture_size: tuple[int, int],
    max_bytes: int,
    max_frames: int,
) -> Path:
    """Generate an animated banner.bin or icon.bin from image frames."""
    paths = list(frame_paths)
    if not paths:
        raise ChannelAssetError("No frames were extracted from the media.")
    if len(paths) > max_frames:
        raise ChannelAssetError(
            f"This asset supports at most {max_frames} sampled frames; got {len(paths)}."
        )

    texture_files: dict[str, bytes] = {}
    texture_names: list[str] = []
    root = Node("root")
    frame_panes: list[str] = []
    for index, path in enumerate(paths):
        name = f"f{index:03d}.tpl"
        pane = f"F{index:03d}"
        try:
            with Image.open(path) as source:
                image = _resize_frame(source, texture_size)
                texture_files[name] = make_tpl(image)
        except (OSError, ValueError) as exc:
            raise ChannelAssetError(f"Could not read frame {path}: {exc}") from exc
        texture_names.append(name)
        frame_panes.append(pane)
        root.children.append(Node(
            pane, name, size=(float(canvas[0]), float(canvas[1])),
            alpha=255 if index == 0 else 0,
        ))

    # Six frames per source sample at the Wii Menu's 60 Hz animation clock;
    # 48 samples therefore form an 8-second loop.
    loop_frames = len(paths) * 10
    layout = make_brlyt(root, texture_names, canvas)
    loop = make_brlan(loop_frames, _animation_tracks(frame_panes, loop_frames))
    start_tracks = {(frame_panes[0], "alpha"): [(0.0, 0.0, 0.0), (30.0, 255.0, 0.0)]}
    start_animation = make_brlan(60, start_tracks)
    animations = (
        {f"{asset_name}_start.brlan": start_animation, f"{asset_name}_loop.brlan": loop}
        if asset_name == "banner"
        else {f"{asset_name}.brlan": loop}
    )
    tree = {
        "arc": {
            "anim": animations,
            "blyt": {f"{asset_name}.brlyt": layout},
            "timg": texture_files,
        }
    }
    payload = make_imd5(compress_lz77(make_u8(tree)))
    if len(payload) > max_bytes:
        raise ChannelAssetError(
            f"{asset_name}.bin would be {len(payload):,} bytes; limit is {max_bytes:,}. "
            "Shorten the source clip, reduce its frame rate, or use lower-resolution media."
        )
    output = output.expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(output.name + ".tmp")
    try:
        temp.write_bytes(payload)
        temp.replace(output)
    except Exception:
        temp.unlink(missing_ok=True)
        raise
    return output


def build_banner_bin(frame_paths: Iterable[Path], output: Path) -> Path:
    return build_animated_asset(
        frame_paths, output, asset_name="banner", canvas=(608, 456),
        texture_size=(128, 96), max_bytes=BANNER_LIMIT, max_frames=16,
    )


def build_animated_icon_bin(frame_paths: Iterable[Path], output: Path) -> Path:
    return build_animated_asset(
        frame_paths, output, asset_name="icon", canvas=(128, 96),
        texture_size=(128, 96), max_bytes=ICON_LIMIT, max_frames=2,
    )


def build_static_icon_bin(image_path: Path, output: Path) -> Path:
    try:
        with Image.open(image_path) as image:
            image = _resize_frame(image, (128, 96))
            with __import__("tempfile").TemporaryDirectory(prefix="wcc-icon-") as temp:
                frame = Path(temp) / "icon.png"
                image.save(frame, format="PNG")
                return build_animated_icon_bin([frame], output)
    except (OSError, ValueError) as exc:
        raise ChannelAssetError(f"Could not read static icon image: {exc}") from exc


def build_sound_bin_from_pcm(pcm_data: bytes, output: Path, sample_rate: int = 32000) -> Path:
    if len(pcm_data) < 2 or len(pcm_data) % 2:
        raise ChannelAssetError("The banner video's audio stream is empty or truncated.")
    samples = list(struct.unpack("<" + "h" * (len(pcm_data) // 2), pcm_data))
    payload = make_imd5(make_bns(sample_rate, samples))
    if len(payload) > SOUND_LIMIT:
        raise ChannelAssetError(
            f"sound.bin would be {len(payload):,} bytes; limit is {SOUND_LIMIT:,}. "
            "Shorten the banner video or reduce the audio sample rate."
        )
    output = output.expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    temp = output.with_name(output.name + ".tmp")
    try:
        temp.write_bytes(payload)
        temp.replace(output)
    except Exception:
        temp.unlink(missing_ok=True)
        raise
    return output


def verify_asset(path: Path, expected_magic: bytes | None = None) -> bytes:
    data = path.read_bytes()
    if len(data) < 0x20 or data[:4] != b"IMD5":
        raise ChannelAssetError(f"{path.name} is missing its IMD5 header.")
    size = struct.unpack(">I", data[4:8])[0]
    payload = data[0x20:]
    if size != len(payload) or data[8:16] != bytes(8):
        raise ChannelAssetError(f"{path.name} has invalid IMD5 size/reserved fields.")
    if hashlib.md5(payload).digest() != data[16:32]:
        raise ChannelAssetError(f"{path.name} has an invalid IMD5 checksum.")
    if expected_magic is not None and payload[:4] != expected_magic:
        raise ChannelAssetError(f"{path.name} does not contain the expected {expected_magic!r} data.")
    return payload
