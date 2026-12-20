import struct
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from desktop.banner_tools import build_channel_banner_app
from desktop.channel_assets import (
    build_banner_bin,
    build_sound_bin_from_pcm,
    build_static_icon_bin,
    make_u8,
    verify_asset,
)


class ChannelAssetTests(unittest.TestCase):

    def test_u8_archive_data_section_is_0x40_aligned(self):
        archive = make_u8({"meta": {"sample.bin": b"channel-data"}})
        self.assertEqual(archive[:4], b"\\x55\\xAA\\x38\\x2D")
        data_offset = struct.unpack_from(">I", archive, 12)[0]
        self.assertEqual(data_offset % 0x40, 0)
        self.assertLessEqual(data_offset, len(archive))

    def test_builds_real_banner_icon_sound_and_channel_app(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            frames_dir = root / "frames"
            frames_dir.mkdir()
            frame = frames_dir / "frame_00.png"
            Image.new("RGBA", (128, 96), (30, 145, 210, 255)).save(frame)

            meta = root / "meta"
            meta.mkdir()
            build_banner_bin([frame], meta / "banner.bin")
            icon_source = root / "icon.png"
            Image.new("RGBA", (128, 96), (240, 180, 60, 255)).save(icon_source)
            build_static_icon_bin(icon_source, meta / "icon.bin")
            pcm = struct.pack("<" + "h" * 32000, *([0] * 32000))
            build_sound_bin_from_pcm(pcm, meta / "sound.bin", sample_rate=32000)

            for filename in ("banner.bin", "icon.bin", "sound.bin"):
                payload = verify_asset(meta / filename)
                self.assertTrue(payload)

            output = build_channel_banner_app(meta, root / "00000000.app", "Test Channel")
            self.assertTrue(output.is_file())
            self.assertEqual(output.read_bytes()[0x80:0x84], b"IMET")


if __name__ == "__main__":
    unittest.main()
