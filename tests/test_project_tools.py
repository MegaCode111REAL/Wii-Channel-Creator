import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path

from desktop.project_tools import ProjectError, export_project, validate_project

PNG_640x480 = (
    b"\x89PNG\r\n\x1a\n"
    + struct.pack(">I", 13)
    + b"IHDR"
    + struct.pack(">IIBBBBB", 640, 480, 8, 6, 0, 0, 0)
)


class ProjectToolsTests(unittest.TestCase):
    def make_project(self, root: Path) -> Path:
        project = root / "ExampleProject"
        project.mkdir()
        frames = project / "banner_frames"
        frames.mkdir()
        (frames / "frame_0001.png").write_bytes(PNG_640x480)
        (project / "project.json").write_text(json.dumps({
            "format": "wii-channel-creator-project",
            "schema_version": 1,
            "inputs": {"banner_video": {"frames": 1}},
            "prepared_assets": {"banner_frames": "banner_frames/"}
        }), encoding="utf-8")
        return project

    def make_sound_bin(self, project: Path) -> Path:
        meta = project / "meta"
        meta.mkdir(exist_ok=True)
        payload = b"RIFF" + struct.pack("<I", 4) + b"WAVE"
        data = (
            b"IMD5"
            + struct.pack(">I", len(payload))
            + bytes(8)
            + hashlib.md5(payload).digest()
            + payload
        )
        sound_bin = meta / "sound.bin"
        sound_bin.write_bytes(data)
        manifest_path = project / "project.json"
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        manifest["prepared_assets"]["sound_bin"] = "meta/sound.bin"
        manifest_path.write_text(json.dumps(manifest), encoding="utf-8")
        return sound_bin

    def test_validates_wii_sound_bin(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            self.make_sound_bin(project)
            self.assertEqual(validate_project(project), [])

    def test_rejects_corrupt_wii_sound_bin_checksum(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            sound_bin = self.make_sound_bin(project)
            data = bytearray(sound_bin.read_bytes())
            data[-1] ^= 0xFF
            sound_bin.write_bytes(data)
            problems = validate_project(project)
            self.assertTrue(any("IMD5 checksum" in problem for problem in problems))

    def test_valid_project(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            self.assertEqual(validate_project(project), [])

    def test_export_contains_manifest_and_assets(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            project = self.make_project(root)
            archive = export_project(project, root / "out" / "project.zip")
            self.assertTrue(archive.is_file())
            import zipfile
            with zipfile.ZipFile(archive) as z:
                self.assertIn("ExampleProject/project.json", z.namelist())
                self.assertIn("ExampleProject/banner_frames/frame_0001.png", z.namelist())

    def test_rejects_path_traversal(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            data = json.loads((project / "project.json").read_text())
            data["prepared_assets"]["banner_frames"] = "../outside"
            (project / "project.json").write_text(json.dumps(data))
            with self.assertRaises(ProjectError):
                validate_project(project)

    def test_detects_missing_frames(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            (project / "banner_frames" / "frame_0001.png").unlink()
            self.assertTrue(validate_project(project))

    def test_rejects_invalid_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            (project / "banner_frames" / "frame_0001.png").write_bytes(b"not png")
            self.assertTrue(validate_project(project))

    def test_rejects_non_object_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = self.make_project(Path(tmp))
            (project / "project.json").write_text("[]", encoding="utf-8")
            with self.assertRaises(ProjectError):
                validate_project(project)


if __name__ == "__main__":
    unittest.main()
