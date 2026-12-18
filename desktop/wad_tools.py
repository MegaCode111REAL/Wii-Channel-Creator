#!/usr/bin/env python3
"""Read-only structural inspection of installable Wii WAD containers.

This checks the outer section table and 0x40-byte alignment. It does not
verify RSA signatures, decrypt content, or make a WAD installable.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

ALIGNMENT = 0x40
HEADER_SIZE = 0x20


class WadError(ValueError):
    pass


def align(value: int) -> int:
    return (value + ALIGNMENT - 1) & ~(ALIGNMENT - 1)


def inspect_wad(path: Path) -> dict:
    path = path.expanduser().resolve()
    if not path.is_file():
        raise WadError(f"File does not exist: {path}")
    file_size = path.stat().st_size
    if file_size < HEADER_SIZE:
        raise WadError("File is too small to contain a WAD header.")

    with path.open("rb") as stream:
        header = stream.read(HEADER_SIZE)

    header_size, wad_type, version, cert_size, reserved, ticket_size, tmd_size, data_size, footer_size = struct.unpack(
        ">I2sHIIIIII", header
    )
    if header_size != HEADER_SIZE:
        raise WadError(f"Unexpected header size: 0x{header_size:X}")
    if wad_type not in (b"Is", b"ib"):
        raise WadError(f"Unknown WAD type marker: {wad_type!r}")
    if reserved != 0:
        raise WadError("Reserved WAD header field is non-zero.")

    sections = []
    offset = align(HEADER_SIZE)
    for name, size in (
        ("certificate_chain", cert_size),
        ("ticket", ticket_size),
        ("title_metadata", tmd_size),
        ("encrypted_content", data_size),
        ("footer", footer_size),
    ):
        start = offset
        end = start + size
        if end > file_size:
            raise WadError(
                f"{name} section exceeds file bounds (ends at 0x{end:X}, file is 0x{file_size:X})."
            )
        sections.append({"name": name, "offset": start, "size": size})
        offset = align(end)

    minimum_size = sections[-1]["offset"] + sections[-1]["size"] if sections else align(HEADER_SIZE)
    return {
        "path": str(path),
        "file_size": file_size,
        "wad_type": wad_type.decode("ascii"),
        "version": version,
        "reserved": reserved,
        "sections": sections,
        "minimum_size": minimum_size,
        "trailing_bytes": max(0, file_size - minimum_size),
        "structurally_valid": True,
        "signature_verified": False,
        "installable": False,
    }


def format_report(report: dict) -> str:
    lines = [
        f"File: {report['path']}",
        f"Size: {report['file_size']:,} bytes",
        f"Type: {report['wad_type']}    Version: {report['version']}",
        "",
        "Sections (offset / size):",
    ]
    for section in report["sections"]:
        lines.append(
            f"  {section['name']}: 0x{section['offset']:08X} / {section['size']:,} bytes"
        )
    lines.extend([
        "",
        f"Trailing bytes: {report['trailing_bytes']}",
        "Outer WAD structure: valid",
        "Cryptographic signatures: NOT verified",
        "Installability: NOT established",
    ])
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Inspect the outer structure of a Wii WAD file.")
    parser.add_argument("wad", type=Path)
    args = parser.parse_args(argv)
    try:
        print(format_report(inspect_wad(args.wad)))
        return 0
    except (OSError, WadError) as exc:
        print(f"WAD inspection failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
