import io
import struct
import unittest
from unittest.mock import patch

from PIL import Image

from scripts.extract_ani_cursor import CursorError, chunks, decode_cur, read_ani, sample_frames


def riff_chunk(kind: bytes, payload: bytes) -> bytes:
    result = kind + struct.pack("<I", len(payload)) + payload
    return result + (b"\0" if len(payload) & 1 else b"")


class AniCursorTests(unittest.TestCase):
    def test_chunk_reader_honours_word_padding(self):
        payload = riff_chunk(b"ONE!", b"abc") + riff_chunk(b"TWO!", b"1234")
        parsed = list(chunks(payload, 0, len(payload)))
        self.assertEqual(parsed, [(b"ONE!", b"abc"), (b"TWO!", b"1234")])

    def test_decodes_png_backed_cur_directory(self):
        image = Image.new("RGBA", (32, 32), (255, 30, 120, 200))
        stream = io.BytesIO()
        image.save(stream, format="PNG")
        png = stream.getvalue()
        directory = struct.pack("<HHH", 0, 2, 1)
        entry = struct.pack("<BBBBHHII", 32, 32, 0, 0, 3, 4, len(png), 22)
        decoded = decode_cur(directory + entry + png)
        self.assertEqual(decoded.size, (32, 32))
        self.assertEqual(decoded.getpixel((0, 0)), (255, 30, 120, 200))

    def test_read_ani_extracts_embedded_cursor_resources_and_sequence(self):
        frames = riff_chunk(b"icon", b"frame-a") + riff_chunk(b"icon", b"frame-b")
        frame_list = riff_chunk(b"LIST", b"fram" + frames)
        sequence = riff_chunk(b"seq ", struct.pack("<4I", 1, 0, 1, 0))
        header = riff_chunk(b"anih", bytes(36))
        body = b"ACON" + header + sequence + frame_list
        ani = b"RIFF" + struct.pack("<I", len(body)) + body
        with patch(
            "scripts.extract_ani_cursor.decode_cur",
            side_effect=[Image.new("RGBA", (16, 16), "red"), Image.new("RGBA", (16, 16), "blue")],
        ):
            images, order = read_ani_from_bytes_for_test(ani)
        self.assertEqual(len(images), 2)
        self.assertEqual(order, [1, 0, 1, 0])

    def test_sampler_creates_eight_transparent_pointer_frames(self):
        frames = [
            Image.new("RGBA", (32, 24), (255, 0, 0, 180)),
            Image.new("RGBA", (24, 32), (0, 0, 255, 180)),
        ]
        result = sample_frames(frames, [0, 1], 8)
        self.assertEqual(len(result), 8)
        self.assertTrue(all(frame.size == (48, 48) for frame in result))
        self.assertLess(result[0].getchannel("A").getbbox()[0], 48)

    def test_rejects_malformed_chunk_bounds(self):
        malformed = b"BAD!" + struct.pack("<I", 20) + b"tiny"
        with self.assertRaises(CursorError):
            list(chunks(malformed, 0, len(malformed)))


def read_ani_from_bytes_for_test(data: bytes):
    from pathlib import Path
    import tempfile
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "cursor.ani"
        path.write_bytes(data)
        return read_ani(path)


if __name__ == "__main__":
    unittest.main()
