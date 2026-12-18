#!/usr/bin/env python3
"""Validate and export Wii Channel Creator prepared-media projects.

These archives contain source assets only. They are not Wii banner.bin,
icon.bin, sound.bin, installable WADs, or NAND installation packages.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

PROJECT_FORMAT = "wii-channel-creator-project"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


class ProjectError(ValueError):
    """Raised when a project manifest or its assets are invalid."""


def load_manifest(project_dir: Path) -> dict:
    project_dir = project_dir.expanduser().resolve()
    manifest_path = project_dir / "project.json"
    if not manifest_path.is_file():
        raise ProjectError(f"Missing project.json in {project_dir}")
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ProjectError(f"Cannot read project.json: {exc}") from exc
    if not isinstance(data, dict):
        raise ProjectError("project.json must contain a JSON object.")
    if data.get("format") != PROJECT_FORMAT:
        raise ProjectError("Unrecognized project format.")
    if data.get("schema_version") != 1:
        raise ProjectError(f"Unsupported project schema: {data.get('schema_version')!r}")
    if not isinstance(data.get("inputs"), dict) or not isinstance(data.get("prepared_assets"), dict):
        raise ProjectError("Project manifest is missing inputs or prepared_assets objects.")
    return data


def _safe_asset_path(project_dir: Path, relative: str) -> Path:
    if not isinstance(relative, str) or not relative:
        raise ProjectError("An asset path in project.json is invalid.")
    root = project_dir.resolve()
    path = (root / relative).resolve()
    if path != root and root not in path.parents:
        raise ProjectError(f"Asset path escapes the project folder: {relative}")
    return path


def _png_dimensions(path: Path) -> tuple[int, int] | None:
    try:
        with path.open("rb") as stream:
            header = stream.read(24)
    except OSError:
        return None
    if len(header) < 24 or header[:8] != PNG_SIGNATURE or header[12:16] != b"IHDR":
        return None
    width, height = struct.unpack(">II", header[16:24])
    return (width, height) if width > 0 and height > 0 else None


def _expected_frame_count(inputs: dict, input_name: str) -> int | None:
    item = inputs.get(input_name)
    if item is None:
        return None
    if not isinstance(item, dict):
        raise ProjectError(f"inputs.{input_name} must be an object.")
    count = item.get("frames")
    if count is not None and (not isinstance(count, int) or isinstance(count, bool) or count < 1):
        raise ProjectError(f"inputs.{input_name}.frames must be a positive integer.")
    return count


def _validate_frames(project_dir: Path, folder_ref: str, label: str,
                     expected: int | None, dimensions: tuple[int, int],
                     problems: list[str]) -> None:
    folder = _safe_asset_path(project_dir, folder_ref)
    frames = sorted(folder.glob("frame_*.png")) if folder.is_dir() else []
    if not frames:
        problems.append(f"{label} frame folder is missing or empty: {folder_ref}")
        return
    if expected is not None and len(frames) != expected:
        problems.append(f"{label} frame count mismatch: expected {expected}, found {len(frames)}")
    for frame in frames:
        dims = _png_dimensions(frame)
        if dims is None:
            problems.append(f"{label} frame is not a valid PNG header: {frame.name}")
        elif dims != dimensions:
            problems.append(
                f"{label} frame has dimensions {dims[0]}x{dims[1]}, expected "
                f"{dimensions[0]}x{dimensions[1]}: {frame.name}"
            )
        if len(problems) >= 20:
            problems.append("Further asset errors omitted.")
            break


def validate_project(project_dir: Path) -> list[str]:
    project_dir = project_dir.expanduser().resolve()
    manifest = load_manifest(project_dir)
    inputs = manifest["inputs"]
    assets = manifest["prepared_assets"]
    problems: list[str] = []

    banner = assets.get("banner_frames")
    if banner:
        expected = _expected_frame_count(inputs, "banner_video")
        _validate_frames(project_dir, banner, "Banner", expected, (640, 480), problems)

    icon = assets.get("icon_frames")
    if icon:
        expected = _expected_frame_count(inputs, "icon_video")
        _validate_frames(project_dir, icon, "Icon", expected, (128, 96), problems)

    sound = assets.get("sound")
    if sound:
        audio = _safe_asset_path(project_dir, sound)
        try:
            header = audio.read_bytes()[:12] if audio.is_file() else b""
        except OSError:
            header = b""
        if len(header) < 12 or header[:4] != b"RIFF" or header[8:12] != b"WAVE":
            problems.append(f"Audio asset is missing or is not a RIFF/WAVE file: {sound}")

    sound_bin = assets.get("sound_bin")
    if sound_bin:
        sound_path = _safe_asset_path(project_dir, sound_bin)
        try:
            data = sound_path.read_bytes() if sound_path.is_file() else b""
        except OSError:
            data = b""
        if len(data) < 44 or data[:4] != b"IMD5":
            problems.append(f"Wii sound asset is missing or has no IMD5 header: {sound_bin}")
        else:
            declared_size = struct.unpack(">I", data[4:8])[0]
            payload = data[0x20:]
            if declared_size != len(payload) or data[8:16] != bytes(8):
                problems.append(f"Wii sound asset has an invalid IMD5 header: {sound_bin}")
            elif hashlib.md5(payload).digest() != data[16:32]:
                problems.append(f"Wii sound asset has an invalid IMD5 checksum: {sound_bin}")
            elif len(payload) < 12 or payload[:4] != b"RIFF" or payload[8:12] != b"WAVE":
                problems.append(f"Wii sound asset is not a supported PCM WAV: {sound_bin}")

    if not any((banner, icon, sound, sound_bin)):
        problems.append("Project does not reference any prepared assets.")
    return problems


def export_project(project_dir: Path, output: Path) -> Path:
    project_dir = project_dir.expanduser().resolve()
    output = output.expanduser().resolve()
    load_manifest(project_dir)
    problems = validate_project(project_dir)
    if problems:
        raise ProjectError("Project validation failed:\n- " + "\n- ".join(problems))
    if output == project_dir or project_dir in output.parents:
        raise ProjectError("Export archive must be outside the project folder.")
    output.parent.mkdir(parents=True, exist_ok=True)
    root_name = project_dir.name
    with ZipFile(output, "w", ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(project_dir.rglob("*")):
            if path.is_symlink():
                raise ProjectError(f"Project export does not include symlinks: {path}")
            if path.is_file():
                archive.write(path, Path(root_name) / path.relative_to(project_dir))
    return output


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate or export a prepared media project.")
    sub = parser.add_subparsers(dest="command", required=True)
    validate = sub.add_parser("validate", help="Check project.json and all referenced assets.")
    validate.add_argument("project", type=Path)
    export = sub.add_parser("export", help="Create a ZIP of the prepared source assets.")
    export.add_argument("project", type=Path)
    export.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)

    try:
        if args.command == "validate":
            issues = validate_project(args.project)
            if issues:
                print("Project is INVALID:")
                for issue in issues:
                    print(f" - {issue}")
                return 1
            print(f"Project is valid: {args.project.resolve()}")
            print("Note: this is a source-media project, not a Wii channel or WAD.")
            return 0
        path = export_project(args.project, args.output)
        print(f"Exported source project: {path}")
        print("This ZIP is not an installable Wii channel or WAD.")
        return 0
    except (ProjectError, OSError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
