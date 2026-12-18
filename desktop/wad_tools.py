#!/usr/bin/env python3
"""Inspect and assemble the outer structure of Wii WAD containers.

Assembly places user-supplied certificate, ticket, TMD, and encrypted-content
sections into the aligned WAD container. It does not create or alter tickets,
TMDs, signatures, title keys, or encrypted content, and it cannot establish
that a WAD is installable.
"""
from __future__ import annotations

import argparse
import shutil
import struct
import sys
import tempfile
from pathlib import Path

ALIGNMENT = 0x40
HEADER_SIZE = 0x20
HEADER_FORMAT = ">I2sHIIIIII"
SECTION_NAMES = ("certificate_chain", "ticket", "title_metadata", "encrypted_content", "footer")
COPY_CHUNK_SIZE = 1024 * 1024


class WadError(ValueError):
    """Raised when a WAD cannot be safely inspected or assembled."""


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
    if len(header) != HEADER_SIZE:
        raise WadError("Incomplete WAD header.")

    (header_size, wad_type, version, cert_size, reserved, ticket_size,
     tmd_size, data_size, footer_size) = struct.unpack(HEADER_FORMAT, header)
    if header_size != HEADER_SIZE:
        raise WadError(f"Unexpected header size: 0x{header_size:X}")
    if wad_type not in (b"Is", b"ib"):
        raise WadError(f"Unknown WAD type marker: {wad_type!r}")
    if reserved != 0:
        raise WadError("Reserved WAD header field is non-zero.")

    sections = []
    offset = align(HEADER_SIZE)
    for name, size in zip(SECTION_NAMES, (cert_size, ticket_size, tmd_size, data_size, footer_size)):
        start = offset
        end = start + size
        if end > file_size:
            raise WadError(
                f"{name} section exceeds file bounds (ends at 0x{end:X}, file is 0x{file_size:X})."
            )
        sections.append({"name": name, "offset": start, "size": size})
        offset = align(end)

    minimum_size = sections[-1]["offset"] + sections[-1]["size"]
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


def assemble_wad(
    certificate_chain: Path,
    ticket: Path,
    tmd: Path,
    encrypted_content: Path,
    output: Path,
    *,
    footer: Path | None = None,
    wad_type: str = "Is",
    version: int = 0,
) -> Path:
    """Assemble a WAD container from caller-provided sections without signing."""
    if wad_type not in ("Is", "ib"):
        raise WadError("WAD type must be 'Is' or 'ib'.")
    if not 0 <= version <= 0xFFFF:
        raise WadError("WAD header version must fit in an unsigned 16-bit value.")

    inputs: list[Path | None] = [
        certificate_chain, ticket, tmd, encrypted_content, footer
    ]
    resolved_inputs: list[Path | None] = []
    sizes: list[int] = []
    for index, section_path in enumerate(inputs):
        if section_path is None:
            resolved_inputs.append(None)
            sizes.append(0)
            continue
        path = section_path.expanduser().resolve()
        if not path.is_file():
            raise WadError(f"Required WAD section does not exist: {path}")
        size = path.stat().st_size
        if index < 4 and size == 0:
            raise WadError(f"Required WAD section is empty: {path}")
        if size > 0xFFFFFFFF:
            raise WadError(f"WAD section is too large: {path}")
        resolved_inputs.append(path)
        sizes.append(size)

    output = output.expanduser().resolve()
    if output in [item for item in resolved_inputs if item is not None]:
        raise WadError("Output path must not overwrite one of the input sections.")
    output.parent.mkdir(parents=True, exist_ok=True)

    header = struct.pack(
        HEADER_FORMAT,
        HEADER_SIZE,
        wad_type.encode("ascii"),
        version,
        sizes[0],
        0,
        sizes[1],
        sizes[2],
        sizes[3],
        sizes[4],
    )

    temp_name: str | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb", prefix=output.name + ".", suffix=".tmp",
            dir=output.parent, delete=False,
        ) as destination:
            temp_name = destination.name
            destination.write(header)
            position = HEADER_SIZE
            padding = align(position) - position
            destination.write(bytes(padding))
            position += padding

            for index, source_path in enumerate(resolved_inputs):
                if source_path is not None:
                    copied = 0
                    with source_path.open("rb") as source:
                        while True:
                            chunk = source.read(COPY_CHUNK_SIZE)
                            if not chunk:
                                break
                            destination.write(chunk)
                            copied += len(chunk)
                    if copied != sizes[index]:
                        raise WadError(f"WAD section changed while being read: {source_path}")
                    position += copied

                if index != len(resolved_inputs) - 1:
                    padding = align(position) - position
                    destination.write(bytes(padding))
                    position += padding

        inspect_wad(Path(temp_name))
        Path(temp_name).replace(output)
    except Exception:
        if temp_name:
            try:
                Path(temp_name).unlink(missing_ok=True)
            except OSError:
                pass
        raise

    return output


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Inspect or assemble a Wii WAD container.")
    sub = parser.add_subparsers(dest="command", required=True)

    inspect = sub.add_parser("inspect", help="Inspect WAD sections and alignment.")
    inspect.add_argument("wad", type=Path)

    build = sub.add_parser(
        "assemble",
        help="Assemble supplied WAD sections without creating or changing signatures.",
    )
    build.add_argument("--cert", type=Path, required=True, help="Certificate-chain section.")
    build.add_argument("--ticket", type=Path, required=True, help="Ticket section.")
    build.add_argument("--tmd", type=Path, required=True, help="Title metadata section.")
    build.add_argument("--content", type=Path, required=True, help="Encrypted content section.")
    build.add_argument("--footer", type=Path, help="Optional footer section.")
    build.add_argument("--type", choices=("Is", "ib"), default="Is", dest="wad_type")
    build.add_argument("--version", type=int, default=0)
    build.add_argument("--output", type=Path, required=True)

    args = parser.parse_args(argv)
    try:
        if args.command == "inspect":
            print(format_report(inspect_wad(args.wad)))
            return 0
        output = assemble_wad(
            args.cert, args.ticket, args.tmd, args.content, args.output,
            footer=args.footer, wad_type=args.wad_type, version=args.version,
        )
        print(f"Assembled WAD container: {output}")
        print(format_report(inspect_wad(output)))
        print("Note: section signatures were not created or verified; installability is not established.")
        return 0
    except (OSError, WadError, struct.error) as exc:
        print(f"WAD operation failed: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
