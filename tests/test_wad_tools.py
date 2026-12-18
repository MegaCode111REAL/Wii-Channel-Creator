import struct
import tempfile
import unittest
from pathlib import Path

from desktop.wad_tools import WadError, inspect_wad


class WadToolsTests(unittest.TestCase):
    def make_wad(self, path: Path):
        # A minimal outer container with empty sections; this is only a parser fixture.
        header = struct.pack(">I2sHIIIIII", 0x20, b"Is", 0, 0, 0, 0, 0, 0, 0)
        path.write_bytes(header + bytes(0x20))

    def test_inspects_outer_header(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sample.wad"
            self.make_wad(path)
            result = inspect_wad(path)
            self.assertTrue(result["structurally_valid"])
            self.assertEqual(result["wad_type"], "Is")
            self.assertFalse(result["signature_verified"])

    def test_rejects_truncated_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "broken.wad"
            path.write_bytes(b"short")
            with self.assertRaises(WadError):
                inspect_wad(path)

    def test_rejects_invalid_type(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "invalid.wad"
            path.write_bytes(struct.pack(">I2sHIIIIII", 0x20, b"??", 0, 0, 0, 0, 0, 0, 0) + bytes(0x20))
            with self.assertRaises(WadError):
                inspect_wad(path)


if __name__ == "__main__":
    unittest.main()
