"""Install authored default-theme music tracks, falling back to silent placeholders."""

from pathlib import Path
import shutil

AUDIO_SOURCES = Path(__file__).resolve().parents[1] / "audio"
RATE = 48_000
DURATION = 30.0


def ensure_track(path: Path, sources: Path | None = None):
    path = Path(path)
    source_dir = AUDIO_SOURCES if sources is None else Path(sources)
    source = source_dir / path.name
    if source.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        if source.resolve() != path.resolve():
            shutil.copy2(source, path)
        return True
    if path.exists():
        return False
    import numpy as np
    import soundfile as sf

    path.parent.mkdir(parents=True, exist_ok=True)
    chunk = np.zeros((RATE, 2), dtype=np.float32)
    with sf.SoundFile(path, "w", samplerate=RATE, channels=2, format="OGG",
                      subtype="VORBIS") as track:
        for _ in range(round(DURATION)):
            track.write(chunk)
    return True


def prepare_music(outputs, sources: Path | None = None):
    written = []
    seen = set()

    for path in outputs.values():
        path = Path(path)
        if path in seen:
            continue
        seen.add(path)
        if ensure_track(path, sources=sources):
            written.append(path)
    return written
