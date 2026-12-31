"""Generate short, crisp Tap/Hold and Chain hit sounds."""

from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.io import wavfile
from scipy.signal import butter, sosfilt

RATE = 48_000
REPOSITORY = Path(__file__).resolve().parents[3]
OUTPUT = REPOSITORY / "assets/v1/themes/default/audio/effects"
PREVIEW_OUTPUT = REPOSITORY / "work/audio-preview"


def _noise_band(rng, duration, center, octaves, decay, attack=0.00018):
    n = round(RATE * duration)
    t = np.arange(n) / RATE
    noise = rng.standard_normal(n)
    spectrum = np.fft.rfft(noise)
    freqs = np.fft.rfftfreq(n, 1 / RATE)
    distance = np.log2(np.maximum(freqs, 1.0) / center)
    band = np.exp(-0.5 * (distance / (octaves * 0.5)) ** 2)
    band[0] = 0
    shaped = np.fft.irfft(spectrum * band, n)
    shaped /= max(float(np.max(np.abs(shaped))), 1e-9)
    envelope = (1 - np.exp(-t / attack)) * np.exp(-t / decay)
    return shaped * envelope


def _add(buffer, start, signal):
    begin = round(start * RATE)
    end = min(len(buffer), begin + len(signal))
    buffer[begin:end] += signal[: end - begin]


def _finish(signal, duration, peak, drive=1.5, highpass=200, lowpass=9000):
    n = round(RATE * duration)
    signal = signal[:n]
    t = np.arange(len(signal)) / RATE
    signal = sosfilt(butter(2, highpass, btype="highpass", fs=RATE, output="sos"), signal)
    signal = sosfilt(butter(2, lowpass, fs=RATE, output="sos"), signal)
    tail = np.clip((duration - t) / 0.004, 0, 1)
    signal *= tail * tail * (3 - 2 * tail)
    signal /= max(float(np.max(np.abs(signal))), 1e-9)
    if drive > 1:
        signal = np.tanh(signal * drive) / np.tanh(drive)
    signal *= 10 ** (peak / 20)
    return signal.astype(np.float32)


def make_tap(pitch: float = 1.0, peak: float = -1) -> np.ndarray:
    """Crisp short "pa": bright slap transient with minimal low body."""
    duration = 0.058
    rng = np.random.default_rng(412)
    crack = _noise_band(rng, duration, 5200 * pitch, 0.9, 0.0008, 0.00005) * 0.30
    slap = _noise_band(rng, duration, 2800 * pitch, 1.2, 0.0030, 0.00007) * 1.0
    presence = _noise_band(rng, duration, 1700 * pitch, 1.1, 0.0042, 0.00009) * 0.46
    consonant = _noise_band(rng, duration, 1100 * pitch, 1.0, 0.0028, 0.00014) * 0.30
    body = _noise_band(rng, duration, 550 * pitch, 1.0, 0.009, 0.0003) * 0.20
    return _finish(
        crack + slap + presence + consonant + body,
        duration,
        peak,
        1.5,
        highpass=200 * pitch,
        lowpass=9000 * pitch,
    )


def make_tap_good() -> np.ndarray:
    """Lower-pitched Tap/Hold variant for Good judgments."""
    return make_tap(pitch=0.70, peak=-2.0)


def make_chain(pitch: float = 1.0, peak: float = -1) -> np.ndarray:
    """Short "ka-da": two compact, slightly different clicks."""
    duration = 0.058
    buffer = np.zeros(round(RATE * duration), dtype=np.float64)
    rng = np.random.default_rng(413)
    first = (
        _noise_band(rng, 0.018, 5000 * pitch, 0.9, 0.0007, 0.00005) * 0.22
        + _noise_band(rng, 0.018, 2600 * pitch, 1.1, 0.0018, 0.00007) * 1.0
        + _noise_band(rng, 0.018, 1700 * pitch, 1.0, 0.0024, 0.0001) * 0.40
        + _noise_band(rng, 0.018, 1200 * pitch, 1.0, 0.0028, 0.00015) * 0.28
    )
    _add(buffer, 0.0, first)
    second = (
        _noise_band(rng, 0.022, 4200 * pitch, 1.0, 0.0009, 0.00007) * 0.18
        + _noise_band(rng, 0.022, 1900 * pitch, 1.2, 0.0022, 0.0001) * 1.0
        + _noise_band(rng, 0.022, 1200 * pitch, 1.0, 0.003, 0.00016) * 0.42
        + _noise_band(rng, 0.022, 800 * pitch, 1.0, 0.0035, 0.0002) * 0.28
    )
    _add(buffer, 0.019, second * 0.92)
    return _finish(
        buffer,
        duration,
        peak,
        1.7,
        highpass=200 * pitch,
        lowpass=9000 * pitch,
    )


def make_chain_good() -> np.ndarray:
    """Lower-pitched Chain variant for Good judgments."""
    return make_chain(pitch=0.70, peak=-2.0)


def make_failed() -> np.ndarray:
    """Warm electronic single note supported by one low bass note."""
    duration = 1.65
    n = round(RATE * duration)
    t = np.arange(n) / RATE
    left = np.zeros(n, dtype=np.float64)
    right = np.zeros(n, dtype=np.float64)

    def voice(onset, frequency, decay, amplitude, pan, sub, index):
        local = t - onset
        active = local >= 0
        local_t = np.where(active, local, 0.0)
        envelope = np.where(
            active,
            (1 - np.exp(-local_t / 0.018)) * np.exp(-local_t / decay),
            0.0,
        )
        angle = (pan + 1) * np.pi / 4
        left_gain = np.sqrt(2) * np.cos(angle)
        right_gain = np.sqrt(2) * np.sin(angle)
        layers = []
        for detune in (0.997, 1.003):
            f = frequency * detune
            phase = 2 * np.pi * f * local_t
            mod_env = np.exp(-local_t / (decay * 0.30))
            wave = (
                0.78 * np.sin(phase + index * mod_env * np.sin(2 * phase))
                + 0.18 * np.sin(2 * phase) * np.exp(-local_t / (decay * 0.45))
                + 0.06 * np.sin(3 * phase) * np.exp(-local_t / (decay * 0.25))
            )
            if sub:
                wave += sub * np.sin(phase * 0.5) * np.exp(-local_t / (decay * 1.15))
            layers.append(wave * envelope * amplitude)
        return (
            (layers[0] * 0.62 + layers[1] * 0.38) * left_gain,
            (layers[0] * 0.38 + layers[1] * 0.62) * right_gain,
        )

    # One warm electronic main note (C4).
    main_l, main_r = voice(0.05, 261.63, 0.72, 0.30, 0.10, 0.24, 1.35)
    left += main_l
    right += main_r

    # One lower bass note (F3) supporting the main note.
    bass_l, bass_r = voice(0.16, 174.61, 0.78, 0.28, -0.12, 0.46, 0.85)
    left += bass_l
    right += bass_r

    # Quiet airy space around the two voices.
    air = _noise_band(np.random.default_rng(503), duration, 1100, 1.4, 0.48, 0.12)
    air_r = _noise_band(np.random.default_rng(504), duration, 1100, 1.4, 0.48, 0.12)
    left += 0.012 * air
    right += 0.012 * air_r

    stereo = np.stack((left, right), axis=1)
    stereo = sosfilt(
        butter(2, 35, btype="highpass", fs=RATE, output="sos"), stereo, axis=0
    )
    stereo = sosfilt(
        butter(2, 3400, fs=RATE, output="sos"), stereo, axis=0
    )
    fade = np.clip((duration - t) / 0.24, 0, 1)
    stereo *= (fade * fade * (3 - 2 * fade))[:, None]
    stereo *= 10 ** (-1 / 20) / max(float(np.max(np.abs(stereo))), 1e-9)
    return stereo.astype(np.float32)


def write(path: Path, signal: np.ndarray) -> None:
    wavfile.write(path, RATE, np.rint(signal * 32767).astype(np.int16))


def flatten_effects(effects: dict) -> dict[str, str]:
    flat: dict[str, str] = {}
    for key, value in effects.items():
        if isinstance(value, dict):
            for variant, path in value.items():
                flat[f"{key}.{variant}"] = path
        else:
            flat[key] = value
    return flat


def prepare_effects(outputs: dict[str, Path]) -> list[Path]:
    """Synthesize built-in theme sound effects directly to their target paths."""
    generators = {
        "hit": make_tap,
        "hit.perfect": make_tap,
        "hit.good": make_tap_good,
        "chain": make_chain,
        "chain.perfect": make_chain,
        "chain.good": make_chain_good,
        "failed": make_failed,
    }
    written = []
    for key, path in outputs.items():
        if key not in generators:
            raise ValueError(f"Unknown built-in effect key: {key}")
        target = Path(path)
        target.parent.mkdir(parents=True, exist_ok=True)
        sf.write(target, generators[key](), RATE, format="OGG", subtype="VORBIS")
        written.append(target)
    return written


def main() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    PREVIEW_OUTPUT.mkdir(parents=True, exist_ok=True)
    tap = make_tap()
    tap_good = make_tap_good()
    chain = make_chain()
    chain_good = make_chain_good()
    for name, hit in (
        ("hit-perfect", tap),
        ("hit-good", tap_good),
        ("chain-perfect", chain),
        ("chain-good", chain_good),
    ):
        sf.write(OUTPUT / (name + ".ogg"), hit, RATE, format="OGG", subtype="VORBIS")
        print(f"{name}: {len(hit) / RATE * 1000:.0f} ms, {RATE} Hz, mono")
    failed = make_failed()
    sf.write(OUTPUT / "failed.ogg", failed, RATE, format="OGG", subtype="VORBIS")
    print(
        f"failed: {len(failed) / RATE:.2f} s, {RATE} Hz, stereo, peak -1 dBFS before encoding"
    )
    preview = np.zeros(round(RATE * 3.6))
    strikes = [(0.15, tap), (0.50, tap_good), (0.85, tap),
               (1.35, chain), (1.70, chain_good), (2.05, chain)]
    strikes += [(2.55 + i * 0.125, tap if i % 2 == 0 else chain) for i in range(8)]
    for onset, hit in strikes:
        start = round(onset * RATE)
        preview[start:start + len(hit)] += hit
    write(PREVIEW_OUTPUT / "hit_preview.wav", np.clip(preview, -1, 1))
    failed_preview = np.zeros((int(RATE * 0.15), 2))
    write(PREVIEW_OUTPUT / "failed_preview.wav", np.clip(np.concatenate((failed_preview, failed), axis=0), -1, 1))


if __name__ == "__main__":
    main()
