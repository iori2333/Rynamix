"""Install built-in tutorial charts and audio into assets/v1/tutorial."""

from pathlib import Path
import shutil

from ..theme import check_relative_path, read_json

TUTORIAL_SOURCES = Path(__file__).resolve().parent / "tutorial"
AUDIO_SOURCES = Path(__file__).resolve().parents[1] / "audio"


def prepare_tutorials(output, charts=None, sources: Path | None = None, audio_sources: Path | None = None):
    output = Path(output)
    chart_dir = TUTORIAL_SOURCES if sources is None else Path(sources)
    audio_dir = AUDIO_SOURCES if audio_sources is None else Path(audio_sources)

    if charts is None:
        chart_paths = [f"tutorial/{path.name}" for path in sorted(chart_dir.glob("*.json"))]
    else:
        chart_paths = [check_relative_path(path) for path in charts]

    written = []
    copied_audio = set()
    for rel_path in chart_paths:
        src_chart = chart_dir / Path(rel_path).name
        if not src_chart.is_file():
            raise FileNotFoundError(f"Missing authored tutorial chart: {src_chart}")
        dst_chart = output / rel_path
        dst_chart.parent.mkdir(parents=True, exist_ok=True)
        if src_chart.resolve() != dst_chart.resolve():
            shutil.copy2(src_chart, dst_chart)
        written.append(dst_chart)

        data = read_json(src_chart)
        audio_rel = check_relative_path(data["audio"])
        dst_audio = dst_chart.parent / audio_rel
        if dst_audio not in copied_audio:
            copied_audio.add(dst_audio)
            src_audio = audio_dir / Path(audio_rel).name
            if not src_audio.is_file():
                raise FileNotFoundError(f"Missing authored tutorial audio: {src_audio}")
            dst_audio.parent.mkdir(parents=True, exist_ok=True)
            if src_audio.resolve() != dst_audio.resolve():
                shutil.copy2(src_audio, dst_audio)
            written.append(dst_audio)
    return written
