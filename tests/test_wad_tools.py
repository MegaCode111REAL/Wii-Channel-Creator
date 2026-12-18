import struct
import tempfile
import unittest
from pathlib import Path

from desktop.wad_tools import WadError, assemble_wad, inspect_wad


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

    def test_assembles_aligned_sections(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            sections = {}
            for key, payload in {
                "cert": b"certificate-data",
                "ticket": b"ticket-data",
                "tmd": b"title-metadata",
                "content": b"encrypted-content" * 20,
            }.items():
                sections[key] = root / f"{key}.bin"
                sections[key].write_bytes(payload)
            output = assemble_wad(
                sections["cert"], sections["ticket"], sections["tmd"],
                sections["content"], root / "assembled.wad",
            )
            result = inspect_wad(output)
            self.assertTrue(result["structurally_valid"])
            self.assertEqual([s["size"] for s in result["sections"][:4]],
                             [len(sections[k].read_bytes()) for k in ("cert", "ticket", "tmd", "content")])
            self.assertTrue(all(s["offset"] % 0x40 == 0 for s in result["sections"]))
            self.assertFalse(result["signature_verified"])
            self.assertFalse(result["installable"])

    def test_assembly_does_not_overwrite_input(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            cert = root / "cert.bin"
            ticket = root / "ticket.bin"
            tmd = root / "tmd.bin"
            content = root / "content.app"
            for path in (cert, ticket, tmd, content):
                path.write_bytes(b"section")
            with self.assertRaises(WadError):
                assemble_wad(cert, ticket, tmd, content, cert)


if __name__ == "__main__":
    unittest.main()
