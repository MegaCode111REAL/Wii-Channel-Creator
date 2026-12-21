import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class WiiTextureRenderingRegressionTests(unittest.TestCase):
    def test_cpu_decoded_textures_are_flushed_before_first_gpu_draw(self):
        source = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        self.assertIn("DCFlushRange(texture->data, byte_count);", source)
        self.assertIn("GX_InvalidateTexAll();", source)
        self.assertIn("const u32 pixels = texture->tilew * texture->tileh;", source)
        self.assertIn("case GX_TF_RGBA8:", source)
        self.assertIn("case GX_TF_CMPR:", source)

    def test_texture_cache_publication_happens_before_grrlib_draw(self):
        source = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        flush = source.index("DCFlushRange(texture->data, byte_count);")
        draw = source.index("GRRLIB_DrawImg(x, y, texture")
        self.assertLess(flush, draw)

    def test_texture_draw_keeps_the_existing_grrlib_transform_and_alpha(self):
        source = (ROOT / "wii" / "source" / "wiixplorer_gui_host.cpp").read_text(encoding="utf-8")
        self.assertIn(
            "GRRLIB_DrawImg(x, y, texture, 0.0f, scaleX, scaleY,",
            source,
        )
        self.assertIn("RGBA(255, 255, 255, alpha)", source)


if __name__ == "__main__":
    unittest.main()
