import hashlib
import struct
import tempfile
import unittest
import wave
from pathlib import Path

from libWiiPy.archive.lz77 import compress_lz77
from libWiiPy.archive.u8 import IMETHeader, U8Archive, pack_u8

from desktop.banner_tools import (
    BannerBuildError,
    build_channel_banner_app,
    build_sound_bin,
    validate_banner_components,
)


def make_imd5(payload: bytes) -> bytes:
    return (
        b"IMD5"
        + struct.pack(">I", len(payload))
        + bytes(8)
        + hashlib.md5(payload).digest()
        + payload
    )


def make_valid_banner_component(root: Path, name: str) -> bytes:
    folder = root / name
    (folder / "arc" / "anim").mkdir(parents=True)
    (folder / "arc" / "blyt").mkdir(parents=True)
    (folder / "arc" / "timg").mkdir(parents=True)
    # These are format fixtures for the wrapper test, not usable animation resources.
    (folder / "arc" / "anim" / "fixture.brlan").write_bytes(b"test-animation")
    (folder / "arc" / "blyt" / "fixture.brlyt").write_bytes(b"test-layout")
    (folder / "arc" / "timg" / "fixture.tpl").write_bytes(b"test-texture")
    raw_u8 = pack_u8(folder)
    return make_imd5(compress_lz77(raw_u8, compression_level=1))


class BannerToolsTests(unittest.TestCase):
    def make_meta_dir(self, root: Path) -> Path:
        meta = root / "meta"
        meta.mkdir()
        (meta / "banner.bin").write_bytes(make_valid_banner_component(root, "banner"))
        (meta / "icon.bin").write_bytes(make_valid_banner_component(root, "icon"))
        # Minimal WAV signature used to test sound-container identification.
        wav = b"RIFF" + struct.pack("<I", 4) + b"WAVE"
        (meta / "sound.bin").write_bytes(make_imd5(wav))
        return meta

    def test_builds_channel_app_with_imet_at_channel_offset(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            meta = self.make_meta_dir(root)
            output = build_channel_banner_app(meta, root / "00000000.app", "Test Channel")
            data = output.read_bytes()
            self.assertEqual(data[0x80:0x84], b"IMET")
            archive = U8Archive()
            archive.load(data[0x640:])
            imet = IMETHeader()
            imet.load(data[0x40:0x640])
            self.assertEqual(imet.channel_names[1], "Test Channel")
            self.assertEqual(imet.sizes, [
                (meta / "icon.bin").stat().st_size,
                (meta / "banner.bin").stat().st_size,
                (meta / "sound.bin").stat().st_size,
            ])
            self.assertTrue({"meta", "banner.bin", "icon.bin", "sound.bin"}.issubset(
                set(archive.file_name_list)
            ))

    def test_build_sound_bin_from_pcm_wav(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_path = root / "sound.wav"
            with wave.open(str(wav_path), "wb") as audio:
                audio.setnchannels(1)
                audio.setsampwidth(2)
                audio.setframerate(32000)
                audio.writeframes(struct.pack("<100h", *([0] * 100)))

            output = build_sound_bin(wav_path, root / "meta" / "sound.bin")
            data = output.read_bytes()
            payload = data[0x20:]
            self.assertEqual(data[:4], b"IMD5")
            self.assertEqual(struct.unpack(">I", data[4:8])[0], len(payload))
            self.assertEqual(hashlib.md5(payload).digest(), data[16:32])
            self.assertEqual(payload[:4], b"RIFF")
            self.assertEqual(payload[8:12], b"WAVE")

    def test_rejects_non_pcm_wav_for_sound_bin(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wav_path = root / "wrong.wav"
            with wave.open(str(wav_path), "wb") as audio:
                audio.setnchannels(1)
                audio.setsampwidth(1)
                audio.setframerate(32000)
                audio.writeframes(bytes(100))
            with self.assertRaises(BannerBuildError):
                build_sound_bin(wav_path, root / "meta" / "sound.bin")

    def test_rejects_corrupt_imd5_checksum(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            meta = self.make_meta_dir(root)
            path = meta / "icon.bin"
            data = bytearray(path.read_bytes())
            data[-1] ^= 0xFF
            path.write_bytes(data)
            with self.assertRaises(BannerBuildError):
                validate_banner_components(meta)

    def test_rejects_invalid_inner_banner_u8(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            meta = root / "meta"
            meta.mkdir()
            (meta / "banner.bin").write_bytes(make_imd5(b"not a U8 archive"))
            (meta / "icon.bin").write_bytes(make_imd5(b"not a U8 archive"))
            (meta / "sound.bin").write_bytes(make_imd5(b"RIFF" + bytes(4) + b"WAVE"))
            with self.assertRaises(BannerBuildError):
                validate_banner_components(meta)

    def test_rejects_missing_component(self):
        with tempfile.TemporaryDirectory() as tmp:
            meta = Path(tmp) / "meta"
            meta.mkdir()
            with self.assertRaises(BannerBuildError):
                validate_banner_components(meta)

    def test_rejects_too_long_title(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            meta = self.make_meta_dir(root)
            with self.assertRaises(BannerBuildError):
                build_channel_banner_app(meta, root / "00000000.app", "A" * 43)


if __name__ == "__main__":
    unittest.main()
