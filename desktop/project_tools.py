#!/usr/bin/env python3
"""Validate and export Wii Channel Creator prepared-media projects.

These archives contain source assets only. They are not Wii banner.bin,
icon.bin, sound.bin, installable WADs, or NAND installation packages.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

PROJECT_FORMAT = "wii-channel-creator-project"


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
    if data.get("format") != PROJECT_FORMAT:
        raise ProjectError("Unrecognized project format.")
    if data.get("schema_version") != 1:
        raise ProjectError(f"Unsupported project schema: {data.get('schema_version')!r}")
    if not isinstance(data.get("inputs"), dict) or not isinstance(data.get("prepared_assets"), dict):
        raise ProjectError("Project manifest is missing inputs or prepared_assets.")
    return data


def _safe_asset_path(project_dir: Path, relative: str) -> Path:
    if not isinstance(relative, str) or not relative:
        raise ProjectError("An asset path in project.json is invalid.")
    root = project_dir.resolve()
    path = (root / relative).resolve()
    if path != root and root not in path.parents:
        raise ProjectError(f"Asset path escapes the project folder: {relative}")
    return path


def validate_project(project_dir: Path) -> list[str]:
    project_dir = project_dir.expanduser().resolve()
    manifest = load_manifest(project_dir)
    assets = manifest["prepared_assets"]
    problems: list[str] = []

    banner = assets.get("banner_frames")
    if banner:
        folder = _safe_asset_path(project_dir, banner)
        frames = sorted(folder.glob("frame_*.png")) if folder.is_dir() else []
        if not frames:
            problems.append(f"Banner frame folder is missing or empty: {banner}")
        expected = manifest.get("inputs", {}).get("banner_video", {}).get("frames")
        if expected is not None and len(frames) != expected:
            problems.append(f"Banner frame count mismatch: expected {expected}, found {len(frames)}")

    icon = assets.get("icon_frames")
    if icon:
        folder = _safe_asset_path(project_dir, icon)
        frames = sorted(folder.glob("frame_*.png")) if folder.is_dir() else []
        if not frames:
            problems.append(f"Icon frame folder is missing or empty: {icon}")
        expected = manifest.get("inputs", {}).get("icon_video", {}).get("frames")
        if expected is not None and len(frames) != expected:
            problems.append(f"Icon frame count mismatch: expected {expected}, found {len(frames)}")

    sound = assets.get("sound")
    if sound:
        audio = _safe_asset_path(project_dir, sound)
        if not audio.is_file() or audio.stat().st_size == 0:
            problems.append(f"Audio asset is missing or empty: {sound}")

    if not any((banner, icon, sound)):
        problems.append("Project does not reference any prepared assets.")
    return problems


def export_project(project_dir: Path, output: Path) -> Path:
    project_dir = project_dir.expanduser().resolve()
    output = output.expanduser().resolve()
    manifest = load_manifest(project_dir)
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
