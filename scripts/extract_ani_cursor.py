#!/usr/bin/env python3
"""Extract animated Windows ANI cursor frames into PNGs for the Wii build.

ANI is a RIFF container whose frame resources are ordinary CUR files. Pillow
decodes each CUR frame; this script samples the ANI sequence and normalises
frames to a transparent 48x48 canvas for the Wii Remote pointer.
"""
from __future__ import annotations

import argparse
import io
import struct
from pathlib import Path
from PIL import Image


FRAME_COUNT = 8
CANVAS = (48, 48)


class CursorError(ValueError):
    pass


def chunks(data: bytes, start: int, end: int):
    """Yield RIFF chunks, respecting word alignment and container bounds."""
    offset = start
    while offset + 8 <= end:
        kind = data[offset:offset + 4]
        size = struct.unpack_from("<I", data, offset + 4)[0]
        payload_start = offset + 8
        payload_end = payload_start + size
        if payload_end > end:
            raise CursorError(f"RIFF chunk {kind!r} extends beyond its parent.")
        yield kind, data[payload_start:payload_end]
        offset = payload_end + (size & 1)


def decode_cur(data: bytes) -> Image.Image:
    """Decode the largest embedded PNG image in a CUR resource.

    Windows CUR resources may store DIB bitmaps or PNG streams. These supplied
    cursor resources use PNG streams, so read the CUR directory and open the
    PNG payload directly instead of passing the whole CUR to Pillow.
    """
    if len(data) < 6 or data[:4] != bytes((0, 0, 2, 0)):
        raise CursorError("ANI frame resource is not a Windows CUR image.")
    count = struct.unpack_from("<H", data, 4)[0]
    if count < 1 or 6 + count * 16 > len(data):
        raise CursorError("CUR directory is truncated.")

    candidates = []
    png_signature = bytes((137, 80, 78, 71, 13, 10, 26, 10))
    for index in range(count):
        entry = 6 + index * 16
        width = data[entry] or 256
        height = data[entry + 1] or 256
        size, offset = struct.unpack_from("<II", data, entry + 8)
        end = offset + size
        if size and offset >= 6 + count * 16 and end <= len(data):
            payload = data[offset:end]
            if payload.startswith(png_signature):
                candidates.append((width * height, payload))

    if candidates:
        _, png_data = max(candidates, key=lambda item: item[0])
        try:
            with Image.open(io.BytesIO(png_data)) as source:
                return source.convert("RGBA").copy()
        except OSError as exc:
            raise CursorError(f"Could not decode PNG image in CUR resource: {exc}") from exc

    # Keep compatibility with older CUR files containing DIB bitmap resources.
    try:
        with Image.open(io.BytesIO(data)) as source:
            if source.format != "CUR":
                raise CursorError("CUR contains no supported image resource.")
            return source.convert("RGBA").copy()
    except (OSError, ValueError) as exc:
        raise CursorError(f"Could not decode embedded CUR frame: {exc}") from exc


def read_ani(path: Path) -> tuple[list[Image.Image], list[int]]:
    data = path.read_bytes()
    if len(data) < 12 or data[:4] != b"RIFF" or data[8:12] != b"ACON":
        raise CursorError("The supplied .ani file is not a RIFF/ACON animated cursor.")
    riff_end = min(len(data), 8 + struct.unpack_from("<I", data, 4)[0])
    frame_resources: list[bytes] = []
    sequence: list[int] = []

    for kind, payload in chunks(data, 12, riff_end):
        if kind == b"seq ":
            if len(payload) % 4:
                raise CursorError("ANI sequence chunk has an invalid length.")
            sequence = list(struct.unpack("<" + "I" * (len(payload) // 4), payload))
        elif kind == b"LIST" and len(payload) >= 4 and payload[:4] == b"fram":
            for child_kind, child_payload in chunks(payload, 4, len(payload)):
                if child_kind == b"icon":
                    frame_resources.append(child_payload)

    if not frame_resources:
        raise CursorError("No embedded cursor frames were found in the ANI file.")

    frames = [decode_cur(resource) for resource in frame_resources]
    if sequence:
        if any(index >= len(frames) for index in sequence):
            raise CursorError("ANI sequence refers to a frame that does not exist.")
        order = sequence
    else:
        order = list(range(len(frames)))
    return frames, order


def sample_frames(frames: list[Image.Image], order: list[int], count: int) -> list[Image.Image]:
    if not frames or not order:
        raise CursorError("The animated cursor contains no usable frames.")
    if len(order) == 1:
        indexes = [order[0]] * count
    else:
        indexes = [
            order[round(index * (len(order) - 1) / (count - 1))]
            for index in range(count)
        ]
    sampled = []
    for frame_index in indexes:
        image = frames[frame_index].convert("RGBA")
        image.thumbnail(CANVAS, Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", CANVAS, (0, 0, 0, 0))
        canvas.alpha_composite(
            image, ((CANVAS[0] - image.width) // 2, (CANVAS[1] - image.height) // 2)
        )
        sampled.append(canvas)
    return sampled


def read_fallback(path: Path, count: int) -> list[Image.Image]:
    try:
        frame = decode_cur(path.read_bytes())
        frame.thumbnail(CANVAS, Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", CANVAS, (0, 0, 0, 0))
        canvas.alpha_composite(
            frame, ((CANVAS[0] - frame.width) // 2, (CANVAS[1] - frame.height) // 2)
        )
        return [canvas.copy() for _ in range(count)]
    except (OSError, CursorError) as exc:
        raise CursorError(f"Could not decode fallback cursor {path}: {exc}") from exc


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ani", type=Path, required=True)
    parser.add_argument("--fallback-cur", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    try:
        try:
            frames, order = read_ani(args.ani)
            images = sample_frames(frames, order, FRAME_COUNT)
            source_name = args.ani.name
        except (OSError, CursorError) as ani_error:
            print(f"ANI extraction unavailable ({ani_error}); using the CUR fallback.")
            images = read_fallback(args.fallback_cur, FRAME_COUNT)
            source_name = args.fallback_cur.name

        args.output.mkdir(parents=True, exist_ok=True)
        for old in args.output.glob("pointer_*.png"):
            old.unlink()
        for index, image in enumerate(images):
            image.save(args.output / f"pointer_{index:02d}.png", format="PNG")
        print(f"Prepared {len(images)} Wii pointer frames from {source_name}.")
        return 0
    except (OSError, CursorError) as exc:
        parser.error(str(exc))
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
