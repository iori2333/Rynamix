"""Generate a minimalist melodic calibration loop for audio offset adjustment."""

from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.io import wavfile

RATE = 48_000
BPM = 120.0
BEATS_PER_BAR = 4
BARS = 4
BEAT_SECONDS = 60.0 / BPM
BAR_SECONDS = BEAT_SECONDS * BEATS_PER_BAR
LOOP_SECONDS = BAR_SECONDS * BARS
TARGET_PHASE_SECONDS = 0.0

REPOSITORY = Path(__file__).resolve().parents[3]
PREVIEW_OUTPUT = REPOSITORY / "work/audio-preview"


def _circular_add(stereo: np.ndarray, start_sec: float, signal: np.ndarray) -> None:
    """Add a stereo signal into a looping buffer, wrapping any tail cleanly."""
    total = len(stereo)
    begin = round(start_sec * RATE) % total
    length = len(signal)
    first = min(length, total - begin)
    stereo[begin : begin + first] += signal[:first]
    rem = length - first
    if rem > 0:
        stereo[:rem] += signal[first : first + rem]


def _pan_gains(pan: float) -> tuple[float, float]:
    angle = (pan + 1.0) * np.pi / 4.0
    return float(np.cos(angle)), float(np.sin(angle))


def _band_click(rng: np.random.Generator, duration: float, center: float,
                octaves: float, decay: float, attack: float = 0.00012) -> np.ndarray:
    """Zero-phase spectral-shaped micro-click with an exact t=0 onset."""
    n = round(RATE * duration)
    t = np.arange(n, dtype=np.float64) / RATE
    noise = rng.standard_normal(n)
    spectrum = np.fft.rfft(noise)
    freqs = np.fft.rfftfreq(n, 1.0 / RATE)
    distance = np.log2(np.maximum(freqs, 1.0) / center)
    band = np.exp(-0.5 * (distance / (octaves * 0.5)) ** 2)
    band[0] = 0.0
    shaped = np.fft.irfft(spectrum * band, n)
    shaped /= max(float(np.max(np.abs(shaped))), 1e-9)
    env = (1.0 - np.exp(-t / attack)) * np.exp(-t / decay)
    fade = np.clip((duration - t) / 0.003, 0.0, 1.0)
    return shaped * env * fade


def _kick(duration: float = 0.24) -> np.ndarray:
    """Tight, warm low-end thump anchoring the strong beat."""
    n = round(RATE * duration)
    t = np.arange(n, dtype=np.float64) / RATE
    freq = 54.0 + 78.0 * np.exp(-t / 0.016)
    phase = 2.0 * np.pi * np.cumsum(freq) / RATE
    body = np.sin(phase)
    click_harmonic = 0.18 * np.sin(phase * 2.0) * np.exp(-t / 0.014)
    env = (1.0 - np.exp(-t / 0.0004)) * np.exp(-t / 0.085)
    fade = np.clip((duration - t) / 0.02, 0.0, 1.0)
    mono = (body + click_harmonic) * env * fade
    return np.stack((mono, mono), axis=1)


def _bell_tone(freq: float, duration: float, decay: float, amp: float,
               brightness: float = 1.0, pan: float = 0.0,
               attack: float = 0.0008) -> np.ndarray:
    """Clean, minimalist glassy electric-piano / celesta tone."""
    n = round(RATE * duration)
    t = np.arange(n, dtype=np.float64) / RATE
    env = (1.0 - np.exp(-t / attack)) * np.exp(-t / decay)
    fade = np.clip((duration - t) / 0.03, 0.0, 1.0)
    left_g, right_g = _pan_gains(pan)

    voices = []
    for detune in (0.9988, 1.0012):
        f = freq * detune
        p = 2.0 * np.pi * f * t
        mod = 0.45 * brightness * np.exp(-t / (decay * 0.18)) * np.sin(2.0 * p)
        wave = (
            0.80 * np.sin(p + mod)
            + 0.16 * brightness * np.sin(2.0 * p) * np.exp(-t / (decay * 0.35))
            + 0.05 * brightness * np.sin(3.0 * p) * np.exp(-t / (decay * 0.16))
        )
        voices.append(wave * env * fade * amp)

    left = (voices[0] * 0.65 + voices[1] * 0.35) * left_g
    right = (voices[0] * 0.35 + voices[1] * 0.65) * right_g
    return np.stack((left, right), axis=1)


def _bass_note(freq: float, duration: float, decay: float, amp: float) -> np.ndarray:
    """Warm, uncluttered bass foundation for beat 1."""
    n = round(RATE * duration)
    t = np.arange(n, dtype=np.float64) / RATE
    p = 2.0 * np.pi * freq * t
    env = (1.0 - np.exp(-t / 0.004)) * np.exp(-t / decay)
    fade = np.clip((duration - t) / 0.04, 0.0, 1.0)
    wave = (
        0.84 * np.sin(p)
        + 0.16 * np.sin(2.0 * p) * np.exp(-t / (decay * 0.45))
    ) * env * fade * amp
    return np.stack((wave, wave), axis=1)


def _guide_pluck(freq: float, duration: float, decay: float, amp: float,
                 pan: float = 0.0) -> np.ndarray:
    """Short, dry, airy pluck for guiding beats 2, 3, and 4."""
    n = round(RATE * duration)
    t = np.arange(n, dtype=np.float64) / RATE
    p = 2.0 * np.pi * freq * t
    env = (1.0 - np.exp(-t / 0.0005)) * np.exp(-t / decay)
    fade = np.clip((duration - t) / 0.015, 0.0, 1.0)
    wave = (
        0.82 * np.sin(p)
        + 0.18 * np.sin(2.0 * p) * np.exp(-t / (decay * 0.30))
    ) * env * fade * amp
    left_g, right_g = _pan_gains(pan)
    return np.stack((wave * left_g, wave * right_g), axis=1)


def make_calibration() -> np.ndarray:
    """Synthesize a seamless 4-bar 120 BPM minimalist calibration loop.

    Strong beats (tap targets) fall on beat 1 of each bar:
    0.000 s, 2.000 s, 4.000 s, 6.000 s (period = 2.000 s).
    Beats 2, 3, and 4 play a light minimalist guiding pulse stepping into beat 1.
    """
    total_samples = round(RATE * LOOP_SECONDS)
    stereo = np.zeros((total_samples, 2), dtype=np.float64)
    rng = np.random.default_rng(709)

    # Note frequencies (A4 = 440 Hz, C major / A minor pentatonic palette).
    notes = {
        "E3": 164.81,
        "F3": 174.61,
        "G3": 196.00,
        "A3": 220.00,
        "G4": 392.00,
        "A4": 440.00,
        "B4": 493.88,
        "C5": 523.25,
        "D5": 587.33,
        "E5": 659.25,
    }

    # 4-bar progression (IV -> V -> vi -> iii):
    # (bass, inner_harmony, accent_bell, [beat2, beat3, beat4])
    bars = [
        ("F3", "A4", "C5", ("A4", "B4", "C5")),
        ("G3", "B4", "D5", ("B4", "C5", "D5")),
        ("A3", "C5", "E5", ("D5", "C5", "A4")),
        ("E3", "G4", "B4", ("G4", "A4", "B4")),
    ]

    kick = _kick(duration=0.24) * 0.42
    accent_click_mono = (
        _band_click(rng, 0.032, 3400.0, 0.85, 0.0026, 0.00008) * 0.42
        + _band_click(rng, 0.032, 1650.0, 0.80, 0.0040, 0.00010) * 0.28
    )
    accent_click = np.stack((accent_click_mono, accent_click_mono), axis=1)

    for bar_index, (bass_n, inner_n, bell_n, guide_notes) in enumerate(bars):
        bar_start = bar_index * BAR_SECONDS

        # Beat 1 (strong beat / downbeat): crisp click + warm kick + resonant bell.
        _circular_add(stereo, bar_start, accent_click)
        _circular_add(stereo, bar_start, kick)
        _circular_add(stereo, bar_start, _bass_note(notes[bass_n], 0.95, 0.34, 0.24))
        _circular_add(
            stereo,
            bar_start,
            _bell_tone(notes[bell_n], 0.95, 0.30, 0.30, brightness=1.15, pan=0.06),
        )
        _circular_add(
            stereo,
            bar_start,
            _bell_tone(notes[inner_n], 0.80, 0.26, 0.14, brightness=0.70, pan=-0.10),
        )

        # Beats 2, 3, 4: minimalist soft guide clicks + sparse leading plucks.
        guide_levels = (0.095, 0.105, 0.130)
        tick_levels = (0.070, 0.075, 0.095)
        tick_centers = (1450.0, 1550.0, 1850.0)
        pans = (-0.12, 0.08, -0.04)

        for step, note_name in enumerate(guide_notes, start=1):
            beat_time = bar_start + step * BEAT_SECONDS
            tick_mono = _band_click(
                rng, 0.022, tick_centers[step - 1], 0.75, 0.0024, 0.00012
            ) * tick_levels[step - 1]
            tick = np.stack((tick_mono, tick_mono), axis=1)
            _circular_add(stereo, beat_time, tick)
            _circular_add(
                stereo,
                beat_time,
                _guide_pluck(
                    notes[note_name],
                    duration=0.36,
                    decay=0.095,
                    amp=guide_levels[step - 1],
                    pan=pans[step - 1],
                ),
            )

    # Normalize cleanly to -1.5 dBFS without causal IIR phase shift.
    peak = max(float(np.max(np.abs(stereo))), 1e-9)
    stereo *= (10.0 ** (-1.5 / 20.0)) / peak
    return stereo.astype(np.float32)


def prepare_calibration(path: Path) -> Path:
    """Synthesize the calibration audio loop directly to its target OGG path."""
    target = Path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    sf.write(target, make_calibration(), RATE, format="OGG", subtype="VORBIS")
    return target


def main() -> None:
    PREVIEW_OUTPUT.mkdir(parents=True, exist_ok=True)
    loop = make_calibration()
    # Concatenate 2 full loops (16 s) so the preview lets you hear the seamless loop boundary.
    preview = np.concatenate((loop, loop), axis=0)
    wav_path = PREVIEW_OUTPUT / "calibration_preview.wav"
    wavfile.write(wav_path, RATE, np.rint(np.clip(preview, -1.0, 1.0) * 32767).astype(np.int16))
    print(f"Wrote {wav_path} ({len(preview) / RATE:.2f} s, {RATE} Hz, stereo)")
    for i in range(BARS):
        start = round(i * BAR_SECONDS * RATE)
        window = loop[start : start + round(0.020 * RATE)]
        peak_offset_ms = float(np.argmax(np.max(np.abs(window), axis=1))) / RATE * 1000.0
        peak_val = float(np.max(np.abs(window)))
        print(f"  Bar {i + 1} downbeat @ {i * BAR_SECONDS:.3f} s: peak={peak_val:.3f} at +{peak_offset_ms:.2f} ms")
    seam_jump = float(np.max(np.abs(loop[0] - loop[-1])))
    print(f"  Loop seam delta: {seam_jump:.6f}")


if __name__ == "__main__":
    main()
