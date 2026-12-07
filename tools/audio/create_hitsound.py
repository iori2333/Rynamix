"""Generate coordinated, short Tap/Hold and Chain hit sounds."""
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

RATE = 48_000
OUTPUT = Path(__file__).resolve().parents[2] / "work/asset-staging/audio"


def make_hit(frequency: float, duration: float, decay: float, seed: int) -> np.ndarray:
    t = np.arange(round(RATE * duration)) / RATE
    rng = np.random.default_rng(seed)
    attack = 1 - np.exp(-t / 0.00045)
    # A shared set of resonances gives both strikes the same material character.
    phase = 2 * np.pi * (frequency * t + 60 * 0.0018 * (1 - np.exp(-t / 0.0018)))
    body = np.zeros_like(t)
    for ratio, amplitude, damping in (
        (1.0, 0.64, 1.0), (2.04, 0.24, 0.60),
        (3.10, 0.12, 0.38), (4.60, 0.065, 0.22),
    ):
        body += amplitude * np.sin(phase * ratio) * np.exp(-t / (decay * damping))
    body += 0.20 * np.sin(phase * 0.40) * np.exp(-t / (decay * 0.8))
    contact = sosfilt(
        butter(2, [1200, 5600], btype="bandpass", fs=RATE, output="sos"),
        rng.standard_normal(len(t)),
    )
    hit = (body + 0.22 * contact * np.exp(-t / 0.003)) * attack
    hit = sosfilt(butter(2, 180, btype="highpass", fs=RATE, output="sos"), hit)
    hit = sosfilt(butter(2, 6600, fs=RATE, output="sos"), np.tanh(hit * 1.4))
    tail = np.clip((duration - t) / 0.006, 0, 1)
    hit *= tail * tail * (3 - 2 * tail)
    hit *= 10 ** (-6 / 20) / np.max(np.abs(hit))
    return hit


def write(path: Path, signal: np.ndarray) -> None:
    wavfile.write(path, RATE, np.rint(signal * 32767).astype(np.int16))


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    tap = make_hit(460, 0.055, 0.010, 412)
    chain = make_hit(1040, 0.040, 0.0075, 413)
    for name, hit in (("hit", tap), ("hit_chain", chain)):
        sf.write(OUTPUT / (name + ".ogg"), hit, RATE, format="OGG", subtype="VORBIS")
        print(f"{name}: {len(hit) / RATE * 1000:.0f} ms, {RATE} Hz, mono, peak -6 dBFS before encoding")
    preview = np.zeros(round(RATE * 3.6))
    strikes = [(0.15, tap), (0.50, tap), (0.85, tap),
               (1.35, chain), (1.70, chain), (2.05, chain)]
    strikes += [(2.55 + i * 0.125, tap if i % 2 == 0 else chain) for i in range(8)]
    for onset, hit in strikes:
        start = round(onset * RATE)
        preview[start:start + len(hit)] += hit
    write(OUTPUT / "hit_preview.wav", preview)


if __name__ == "__main__":
    main()
