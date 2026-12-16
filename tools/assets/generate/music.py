"""Create silent default-theme music placeholders when tracks are absent."""

from pathlib import Path

import numpy as np
import soundfile as sf

RATE = 48_000
DURATION = 30.0


def ensure_track(path: Path):
    path = Path(path)
    if path.exists():
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    chunk = np.zeros((RATE, 2), dtype=np.float32)
    with sf.SoundFile(path, "w", samplerate=RATE, channels=2, format="OGG",
                      subtype="VORBIS") as track:
        for _ in range(round(DURATION)):
            track.write(chunk)
    return True


def prepare_music(outputs):
    created = []
    seen = set()

    for path in outputs.values():
        path = Path(path)
        if path in seen:
            continue
        seen.add(path)
        if ensure_track(path):
            created.append(path)
    return created
