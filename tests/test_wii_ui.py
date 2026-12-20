import struct
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def png_dimensions(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:24]
    if len(data) != 24 or data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
        raise AssertionError(f"Invalid PNG header: {path}")
    return struct.unpack(">II", data[16:24])


class WiiUiRegressionTests(unittest.TestCase):
    def test_wii_screen_is_painted_white_before_content(self):
        host = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        white = "wcc_gui_draw_rect(0, 0, 640, 480, RGBA(255, 255, 255, 255), 1);"
        self.assertGreaterEqual(host.count(white), 2)
        self.assertLess(host.index(white), host.index("wcc_draw_screen_content();"))

    def test_home_strips_use_original_wiixplorer_left_alignment(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("draw_home_texture_alpha(top, 0.0f, top_y", main)
        self.assertIn("draw_home_texture_alpha(bottom, 0.0f, bottom_y", main)

    def test_wiimote_uses_original_wiixplorer_bottom_alignment(self):
        main = (ROOT / "wii" / "source" / "main.c").read_text(encoding="utf-8")
        self.assertIn("368.0f + 112.0f * (1.0f - t)", main)
        self.assertNotIn("120.0f + 112.0f * (1.0f - t)", main)
        self.assertEqual(png_dimensions(ROOT / "wii" / "data" / "wiixplorer" / "wiimote.png"), (88, 344))

    def test_home_strip_assets_match_original_768_by_112_layout(self):
        assets = ROOT / "wii" / "data" / "wiixplorer"
        for name in ("homemenu_top.png", "homemenu_top_over.png",
                     "homemenu_bottom.png", "homemenu_bottom_over.png"):
            with self.subTest(asset=name):
                self.assertEqual(png_dimensions(assets / name), (768, 112))


if __name__ == "__main__":
    unittest.main()
