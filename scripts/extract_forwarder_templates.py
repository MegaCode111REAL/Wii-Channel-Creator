#!/usr/bin/env python3
"""Extract the embedded Wii/vWii WAD templates from the checked-in Empty Slot Creator app.

The upstream Creator embeds both prebuilt WADs as binary objects. This script
recovers those exact WAD containers from its boot.dol so our graphical Creator
can link the templates without requiring a separate donor download on the Wii.
"""
from __future__ import annotations
import argparse
import struct
from pathlib import Path

MAGIC = b"\x00\x00\x00\x20Is\x00\x00"
ALIGNMENT = 0x40

def align(value: int) -> int:
    return (value + ALIGNMENT - 1) & ~(ALIGNMENT - 1)

def wad_size(data: bytes, offset: int) -> tuple[int, int]:
    if data[offset:offset + 8] != MAGIC:
        raise ValueError("WAD magic mismatch")
    header_size, marker, cert, crl, ticket, tmd, content, footer = struct.unpack_from(">8I", data, offset)
    if header_size != 0x20 or marker != 0x49730000:
        raise ValueError("Unsupported embedded WAD header")
    total = align(header_size)
    for part_size in (cert, crl, ticket, tmd, content, footer):
        total = align(total + part_size)
    if offset + total > len(data):
        raise ValueError("Embedded WAD extends beyond boot.dol")
    if tmd < 0x1E4 or (tmd - 0x1E4) % 36:
        raise ValueError("Embedded WAD has an unexpected TMD size")
    return total, (tmd - 0x1E4) // 36

def extract(source: Path, output: Path) -> None:
    data = source.read_bytes()
    offsets: list[int] = []
    start = 0
    while True:
        found = data.find(MAGIC, start)
        if found < 0:
            break
        offsets.append(found)
        start = found + 1
    found_wads: dict[str, bytes] = {}
    for offset in offsets:
        try:
            size, content_count = wad_size(data, offset)
        except ValueError:
            continue
        # Wii has banner + forwarder (2 content records); vWii adds its NAND loader.
        kind = "vwii" if content_count == 3 else "wii" if content_count == 2 else ""
        if kind and kind not in found_wads:
            found_wads[kind] = data[offset:offset + size]
    if set(found_wads) != {"wii", "vwii"}:
        raise SystemExit(
            f"Expected one Wii and one vWii template in {source}; found {list(found_wads)}"
        )
    output.mkdir(parents=True, exist_ok=True)
    for kind, blob in found_wads.items():
        path = output / f"{kind}.wad"
        path.write_bytes(blob)
        print(f"{path}: {len(blob):,} bytes")

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    extract(args.input, args.output)

if __name__ == "__main__":
    main()
