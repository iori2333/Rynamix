"""Generate the viewer's short, muted hit sound and an audition sequence."""
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

RATE = 48_000
OUTPUT = Path(__file__).resolve().parents[2] / "work/asset-staging/audio"


def make_hit() -> np.ndarray:
    t = np.arange(round(RATE * 0.080)) / RATE
    rng = np.random.default_rng(412)
    attack = 1 - np.exp(-t / 0.00065)
    phase = 2 * np.pi * (112 * t + 52 * 0.008 * (1 - np.exp(-t / 0.008)))
    body = np.sin(phase) * np.exp(-t / 0.013)
    body += 0.24 * np.sin(2 * np.pi * 327 * t) * np.exp(-t / 0.007)
    body += 0.09 * np.sin(2 * np.pi * 547 * t) * np.exp(-t / 0.004)
    contact = sosfilt(butter(2, [260, 1600], btype="bandpass", fs=RATE, output="sos"), rng.standard_normal(len(t)))
    contact *= 0.35 * np.exp(-t / 0.0045)
    hit = (body + contact) * attack
    hit = sosfilt(butter(2, 1900, fs=RATE, output="sos"), hit)
    hit = sosfilt(butter(2, 1900, fs=RATE, output="sos"), np.tanh(hit * 6))
    tail = np.clip((0.080 - t) / 0.012, 0, 1)
    hit *= tail * tail * (3 - 2 * tail)
    hit *= 10 ** (-0.8 / 20) / np.max(np.abs(hit))
    return hit


def write(path: Path, signal: np.ndarray) -> None:
    wavfile.write(path, RATE, np.rint(signal * 32767).astype(np.int16))


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    hit = make_hit()
    sf.write(OUTPUT / "hit.ogg", hit, RATE, format="OGG", subtype="VORBIS")
    preview = np.zeros(round(RATE * 2.1))
    for onset in [0.15, 0.55, 0.95, 1.15, 1.35, 1.75]:
        start = round(onset * RATE)
        preview[start:start + len(hit)] += hit
    write(OUTPUT / "hit_muted_preview.wav", preview)
    print(f"Hit: {len(hit) / RATE * 1000:.0f} ms, {RATE} Hz, mono Ogg Vorbis, peak -0.8 dBFS before encoding")


if __name__ == "__main__":
    main()
