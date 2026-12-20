import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class WADSigningBoundaryTests(unittest.TestCase):
    def test_wii_code_does_not_implement_signature_bypass(self):
        wad_source = (ROOT / "wii" / "source" / "wad.c").read_text(encoding="utf-8")
        self.assertNotIn("fakesign", wad_source.lower())
        self.assertNotIn("aes_cbc_", wad_source.lower())
        self.assertIn("signature bypass is not supported", wad_source.lower())

    def test_wii_app_exports_banner_project_instead_of_retargeting_wad(self):
        main_source = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("export_channel_project", main_source)
        self.assertIn('has_suffix(output_app_path, ".app")', main_source)
        self.assertNotIn("wad_retarget(", main_source)
        self.assertNotIn("wad_inject_banner", main_source)


if __name__ == "__main__":
    unittest.main()
