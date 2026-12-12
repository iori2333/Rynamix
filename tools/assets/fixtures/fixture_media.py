"""Synthetic PNG and short PCM samples for native test fixtures."""
import io
import math
import struct
import wave
import zlib


def solid(width, height, rgb, right=None):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 6 if len(rgb) == 4 else 2, 0, 0, 0)
    split = width // 2 if right else width
    rows = (b"\0" + bytes(rgb) * split + bytes(right or rgb) * (width - split)) * height
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


def tone(seconds, frequency=440, rate=48000):
    out = io.BytesIO()
    with wave.open(out, "wb") as stream:
        stream.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        period = [int(4000 * math.sin(2 * math.pi * frequency * i / rate))
                  for i in range(rate)]
        count = int(seconds * rate)
        samples = (period * math.ceil(seconds))[:count]
        stream.writeframes(struct.pack(f"<{count}h", *samples))
    return out.getvalue()
