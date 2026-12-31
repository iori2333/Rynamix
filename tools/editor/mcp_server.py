"""Stdio MCP server bridging AI agents to Rynamix's desktop chart editor.

Connects to a running ``rdnx-editor --ipc`` instance on 127.0.0.1 for live
collaborative editing (pushed directly onto the GUI Undo stack) and falls back
to headless ``rdnx-editor`` CLI commands when no GUI instance is running.

Uses only the Python standard library.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
import zlib

PROTOCOL_VERSION = "2024-11-05"
SERVER_INFO = {"name": "rynamix-chart-editor", "version": "0.1.0"}
DEFAULT_IPC_URL = "http://127.0.0.1:47820"
REPOSITORY = Path(__file__).resolve().parents[2]
MAX_INLINE_PNG_BYTES = 450_000


def _recompress_png(png_bytes: bytes) -> bytes:
    """Re-compress uncompressed PNG IDAT chunks using stdlib zlib."""
    if not png_bytes.startswith(b"\x89PNG\r\n\x1a\n") or len(png_bytes) < 33:
        return png_bytes
    pos = 8
    chunks_before: list[bytes] = []
    chunks_after: list[bytes] = []
    idat_parts: list[bytes] = []
    seen_idat = False
    try:
        while pos + 12 <= len(png_bytes):
            length = struct.unpack(">I", png_bytes[pos : pos + 4])[0]
            ctype = png_bytes[pos + 4 : pos + 8]
            end = pos + 12 + length
            if end > len(png_bytes):
                return png_bytes
            chunk = png_bytes[pos:end]
            if ctype == b"IDAT":
                seen_idat = True
                idat_parts.append(png_bytes[pos + 8 : pos + 8 + length])
            elif not seen_idat:
                chunks_before.append(chunk)
            else:
                chunks_after.append(chunk)
            pos = end
        if not idat_parts:
            return png_bytes
        raw = zlib.decompress(b"".join(idat_parts))
        comp = zlib.compress(raw, level=6)
        idat_chunk = (
            struct.pack(">I", len(comp))
            + b"IDAT"
            + comp
            + struct.pack(">I", zlib.crc32(b"IDAT" + comp) & 0xFFFFFFFF)
        )
        rebuilt = b"\x89PNG\r\n\x1a\n" + b"".join(chunks_before) + idat_chunk + b"".join(chunks_after)
        return rebuilt if len(rebuilt) < len(png_bytes) else png_bytes
    except Exception:
        return png_bytes


def _build_image_blocks(result: dict, png_bytes: bytes | None, out_path: Path | None) -> list[dict]:
    """Return MCP text + optional image blocks without exceeding stdio frame limits."""
    if png_bytes:
        compressed = _recompress_png(png_bytes)
        if out_path is not None and len(compressed) < len(png_bytes):
            try:
                out_path.write_bytes(compressed)
                result["bytes"] = len(compressed)
            except OSError:
                pass
        png_bytes = compressed
    if png_bytes and len(png_bytes) <= MAX_INLINE_PNG_BYTES:
        b64 = base64.b64encode(png_bytes).decode("ascii")
        return [
            {"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)},
            {"type": "image", "data": b64, "mimeType": "image/png"},
        ]
    if png_bytes:
        result["inlineImageOmitted"] = True
        result["inlineImageReason"] = (
            f"PNG ({len(png_bytes)} bytes) exceeds {MAX_INLINE_PNG_BYTES}-byte MCP inline limit; "
            "read the saved file directly."
        )
    return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]


def default_editor_binary() -> Path:
    exe = "rdnx-editor.exe" if os.name == "nt" else "rdnx-editor"
    candidate = REPOSITORY / "build/bin" / exe
    return candidate


TOOLS = [
    {
        "name": "chart_state",
        "description": (
            "Query the live running rdnx-editor GUI state (active chart/audio/cover paths, "
            "author/genre, playhead bar/seconds, playing state, playback rate, A-B loop, undo depth, selection)."
        ),
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "chart_open",
        "description": (
            "Open or create a chart and/or attach audio, cover image, author, and genre in the live running "
            "rdnx-editor GUI window. Supports opening an existing map.json, starting a blank chart (newChart=true), "
            "loading song audio (.ogg/.wav) for playback & waveform, and attaching a cover image (.png/.jpg/.webp) "
            "for standalone song ZIP export."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "chart": {"type": "string", "description": "Chart JSON path to load in the live GUI."},
                "newChart": {"type": "boolean", "description": "Reset the live GUI to a fresh blank chart."},
                "audio": {"type": "string", "description": "Song audio file path (.ogg/.wav) to attach."},
                "cover": {
                    "type": "string",
                    "description": "Cover image path (.png/.jpg/.webp) to attach, or empty string to clear.",
                },
                "author": {"type": "string", "description": "Song artist/author metadata for export."},
                "genre": {"type": "string", "description": "Song genre metadata for export."},
                "autoLoadMedia": {
                    "type": "boolean",
                    "default": True,
                    "description": "Auto-discover sibling song.json, audio, and cover when opening a chart.",
                },
            },
        },
    },
    {
        "name": "chart_inspect",
        "description": (
            "Inspect chart metadata, lane/type note counts, per-bar NPS density, "
            "and validation diagnostics. Uses the live editor if running, or 'chart' path in headless mode."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {"chart": {"type": "string", "description": "Optional chart JSON path for headless mode."}},
        },
    },
    {
        "name": "chart_query",
        "description": "Query notes in a bar/lane/type range with both bar and second timestamps.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "chart": {"type": "string", "description": "Optional chart JSON path for headless mode."},
                "fromBar": {"type": "number"},
                "toBar": {"type": "number"},
                "lane": {"type": "string", "enum": ["center", "left", "right"]},
                "type": {"type": "string", "enum": ["tap", "chain", "hold", "sub", "bar"]},
            },
        },
    },
    {
        "name": "chart_validate",
        "description": "Validate chart schema compliance, Hold/Sub pairing, overlaps, and side-lane consistency.",
        "inputSchema": {
            "type": "object",
            "properties": {"chart": {"type": "string"}},
        },
    },
    {
        "name": "chart_apply_ops",
        "description": (
            "Apply atomic chart edit operations (add_note, add_hold, update_note, delete_notes, "
            "shift_range, mirror_range, quantize_range, set_metadata). In live GUI mode, edits appear "
            "immediately on the Undo stack so the user can Ctrl+Z them."
        ),
        "inputSchema": {
            "type": "object",
            "required": ["ops"],
            "properties": {
                "chart": {"type": "string", "description": "Chart JSON path when running headless."},
                "out": {"type": "string", "description": "Optional output path when running headless (defaults to in-place)."},
                "label": {"type": "string", "description": "Undo transaction label shown in the GUI."},
                "ops": {"type": "array", "items": {"type": "object"}},
            },
        },
    },
    {
        "name": "chart_undo",
        "description": "Undo the most recent edit transaction in the live rdnx-editor GUI.",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "chart_redo",
        "description": "Redo the most recently undone edit transaction in the live rdnx-editor GUI.",
        "inputSchema": {"type": "object", "properties": {}},
    },
    {
        "name": "chart_seek",
        "description": "Move the live rdnx-editor playhead to a specific bar or timestamp in seconds.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "bar": {"type": "number"},
                "seconds": {"type": "number"},
            },
        },
    },
    {
        "name": "chart_playback",
        "description": "Control live playback, speed rate (0.25-2.0), and A-B loop range in rdnx-editor.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "playing": {"type": "boolean"},
                "rate": {"type": "number"},
                "loopEnabled": {"type": "boolean"},
                "loopStart": {"type": "number"},
                "loopEnd": {"type": "number"},
            },
        },
    },
    {
        "name": "chart_render_preview",
        "description": (
            "Render a 1:1 gameplay playfield PNG (single bar or contact sheet) or an annotated "
            "2D 3-lane timeline PNG with note IDs and waveform. Returns an image/png block for visual inspection."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "chart": {"type": "string", "description": "Chart JSON path when running headless."},
                "audio": {"type": "string", "description": "Optional audio path for headless timeline waveform."},
                "assets": {"type": "string", "description": "Optional asset directory/archive for headless mode."},
                "view": {"type": "string", "enum": ["playfield", "timeline"], "default": "playfield"},
                "bar": {"type": "number"},
                "fromBar": {"type": "number"},
                "toBar": {"type": "number"},
                "step": {"type": "number"},
                "cols": {"type": "integer"},
                "width": {"type": "integer"},
                "height": {"type": "integer"},
                "speed": {"type": "number"},
                "gridDiv": {"type": "integer"},
                "showNoteIds": {"type": "boolean"},
                "out": {"type": "string", "description": "Optional PNG output path to also persist on disk."},
            },
        },
    },
    {
        "name": "chart_render_audio",
        "description": (
            "Offline-render a WAV excerpt mixing song audio, sample-accurate AutoPlay hitsounds, "
            "and optional beat metronome ticks for timing audition."
        ),
        "inputSchema": {
            "type": "object",
            "required": ["out"],
            "properties": {
                "chart": {"type": "string"},
                "audio": {"type": "string"},
                "assets": {"type": "string"},
                "out": {"type": "string"},
                "fromBar": {"type": "number"},
                "toBar": {"type": "number"},
                "metronome": {"type": "boolean"},
                "musicVol": {"type": "number"},
                "sfxVol": {"type": "number"},
            },
        },
    },
    {
        "name": "chart_export",
        "description": (
            "Export the chart as a Rynamix v1 JSON file or an importable standalone song ZIP. "
            "In live GUI mode, attached audio, cover image, author, and genre are used automatically unless overridden."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "format": {"type": "string", "enum": ["json", "song_zip"], "default": "json"},
                "chart": {"type": "string", "description": "Source chart path in headless mode."},
                "audio": {"type": "string", "description": "Audio path for headless song_zip export."},
                "cover": {"type": "string"},
                "out": {"type": "string"},
                "id": {"type": "string"},
                "name": {"type": "string"},
                "author": {"type": "string"},
                "genre": {"type": "string"},
            },
        },
    },
    {
        "name": "audio_estimate_tempo",
        "description": (
            "Estimate BPM candidates, barPerMin, first-beat phase, and suggested Rynamix timeOffset "
            "from the live editor's loaded audio or an explicit audio file path."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "audio": {"type": "string", "description": "Optional audio file path (uses live GUI audio when omitted)."},
                "minBpm": {"type": "number", "default": 65.0},
                "maxBpm": {"type": "number", "default": 220.0},
                "maxCandidates": {"type": "integer", "default": 5},
            },
        },
    },
    {
        "name": "audio_analyze_sections",
        "description": (
            "Compute per-bar RMS energy, low/mid/high spectral ratios, onset density, and structural "
            "section boundaries (quiet/medium/high/peak) to plan chart pacing and side-lane activation."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "audio": {"type": "string", "description": "Optional audio or separated stem path (uses live GUI audio when omitted)."},
                "chart": {"type": "string", "description": "Optional chart JSON for BPM/timeOffset in headless mode."},
                "bpm": {"type": "number", "description": "Optional BPM override."},
                "offset": {"type": "number", "description": "Optional timeOffset (bars) override."},
            },
        },
    },
    {
        "name": "audio_extract_onsets",
        "description": (
            "Extract multi-band audio onsets (low=kick/bass, mid=snare/melody/vocals, high=hihat/lead) "
            "with bar timestamps, grid snap errors, strength, sustain duration (suggestHold), and YIN "
            "dominant pitch contour (up/down/same) to assist musical chart authoring. Works on full mixes "
            "or Demucs-separated stem WAVs."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "audio": {"type": "string", "description": "Optional audio or separated stem path (uses live GUI audio when omitted)."},
                "chart": {"type": "string", "description": "Optional chart JSON for BPM/timeOffset in headless mode."},
                "bpm": {"type": "number"},
                "offset": {"type": "number"},
                "fromBar": {"type": "number"},
                "toBar": {"type": "number"},
                "gridDiv": {"type": "integer", "default": 16},
                "band": {"type": "string", "enum": ["all", "low", "mid", "high"], "default": "all"},
                "sensitivity": {"type": "number", "default": 0.55},
                "minIntervalMs": {"type": "number", "default": 55.0},
                "maxEvents": {"type": "integer", "default": 1000},
            },
        },
    },
    {
        "name": "audio_render_spectrogram",
        "description": (
            "Render a horizontal log-frequency spectrogram PNG overlaid with multi-band onset pins, "
            "sustain bars, measure/beat grid, and optional 3-lane chart notes for visual timing verification."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "audio": {"type": "string", "description": "Optional audio or separated stem path (uses live GUI audio when omitted)."},
                "chart": {"type": "string", "description": "Optional chart JSON in headless mode."},
                "bpm": {"type": "number"},
                "offset": {"type": "number"},
                "fromBar": {"type": "number"},
                "toBar": {"type": "number"},
                "width": {"type": "integer", "default": 1280},
                "height": {"type": "integer", "default": 540},
                "gridDiv": {"type": "integer", "default": 4},
                "band": {"type": "string", "enum": ["all", "low", "mid", "high"], "default": "all"},
                "sensitivity": {"type": "number", "default": 0.55},
                "overlayChart": {"type": "boolean", "default": True},
                "out": {"type": "string", "description": "Optional PNG output path to persist on disk."},
            },
        },
    },
    {
        "name": "audio_separate_stems",
        "description": (
            "Separate an audio track into stems (drums, bass, vocals, other; or 6 stems with htdemucs_6s) "
            "using an optional local Demucs installation, caching WAV outputs for reuse with "
            "audio_extract_onsets and audio_render_spectrogram."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "audio": {"type": "string", "description": "Optional audio path (defaults to live GUI audioPath when running)."},
                "model": {
                    "type": "string",
                    "default": "htdemucs",
                    "description": "Demucs model name (e.g. htdemucs, htdemucs_ft, htdemucs_6s).",
                },
                "twoStems": {
                    "type": "string",
                    "description": "Optional single target stem for faster 2-stem split (e.g. vocals or drums).",
                },
                "outDir": {"type": "string", "description": "Optional directory to store separated stem WAVs."},
                "force": {"type": "boolean", "default": False, "description": "Re-run separation even if cached stems exist."},
            },
        },
    },
]


class EditorBridge:
    """Routes tool calls to live rdnx-editor IPC with headless CLI fallback."""

    def __init__(self, ipc_url: str = DEFAULT_IPC_URL,
                 editor_bin: Path | None = None,
                 default_assets: Path | None = None,
                 stems_cache_dir: Path | None = None,
                 demucs_cmd: list[str] | None = None):
        self.ipc_url = ipc_url.rstrip("/")
        self.editor_bin = Path(editor_bin) if editor_bin else default_editor_binary()
        self.default_assets = Path(default_assets) if default_assets else (REPOSITORY / "assets/v1")
        self.stems_cache_dir = (
            Path(stems_cache_dir)
            if stems_cache_dir
            else Path(tempfile.gettempdir()) / "rynamix-editor-stems"
        )
        self.demucs_cmd = demucs_cmd

    def _find_demucs_cmd(self) -> list[str] | None:
        if self.demucs_cmd:
            return list(self.demucs_cmd)
        env_cmd = os.environ.get("RDNX_DEMUCS_CMD", "").strip()
        if env_cmd:
            return shlex.split(env_cmd, posix=(os.name != "nt"))
        exe = shutil.which("demucs")
        if exe:
            return [exe]
        venv_candidates = [
            REPOSITORY / ".venv/Scripts/demucs.exe",
            REPOSITORY / ".venv/Scripts/demucs",
            REPOSITORY / ".venv/bin/demucs",
        ]
        for cand in venv_candidates:
            if cand.is_file():
                return [str(cand)]
        if importlib.util.find_spec("demucs") is not None:
            return [sys.executable, "-m", "demucs"]
        return None

    def _separate_stems(self, args: dict) -> dict:
        audio_arg = args.get("audio")
        if not audio_arg and self.ipc_alive():
            state = self.call_ipc("editor.get_state", {})
            audio_arg = state.get("audioPath") or ""
        if not audio_arg:
            raise RuntimeError(
                "audio_separate_stems requires an 'audio' file path (or an audio file loaded in the live GUI)."
            )
        audio_path = Path(audio_arg).resolve()
        if not audio_path.is_file():
            raise RuntimeError(f"Audio file not found: {audio_path}")

        model = str(args.get("model") or "htdemucs")
        two_stems = args.get("twoStems")
        force = bool(args.get("force", False))

        h = hashlib.sha256()
        with audio_path.open("rb") as fh:
            for chunk in iter(lambda: fh.read(65536), b""):
                h.update(chunk)
        key = f"{model}-{two_stems or 'all'}-{h.hexdigest()[:16]}"
        base_out = Path(args["outDir"]) if args.get("outDir") else (self.stems_cache_dir / key)
        stem_dir = base_out / model / audio_path.stem

        def collect_stems(directory: Path) -> dict[str, str]:
            if not directory.is_dir():
                return {}
            return {p.stem: str(p) for p in sorted(directory.glob("*.wav"))}

        existing = collect_stems(stem_dir)
        if existing and not force:
            return {
                "ok": True,
                "cached": True,
                "model": model,
                "audio": str(audio_path),
                "outputDir": str(stem_dir),
                "stems": existing,
            }

        cmd = self._find_demucs_cmd()
        if not cmd:
            raise RuntimeError(
                "Demucs is not installed on this machine. Install it (e.g. `uv tool install demucs` "
                "or `pip install demucs`, or set RDNX_DEMUCS_CMD) to enable AI stem separation. "
                "For zero-dependency charting, use audio_extract_onsets with band='low'|'mid'|'high'."
            )

        base_out.mkdir(parents=True, exist_ok=True)
        full_cmd = [*cmd, "-n", model, "-o", str(base_out)]
        if two_stems:
            full_cmd += ["--two-stems", str(two_stems)]
        full_cmd.append(str(audio_path))

        proc = subprocess.run(full_cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if proc.returncode != 0:
            detail = (proc.stderr or proc.stdout or "").strip()
            raise RuntimeError(f"Demucs failed (exit {proc.returncode}): {detail[-600:]}")

        stems = collect_stems(stem_dir)
        if not stems:
            # Some Demucs versions write directly under base_out / model / *.wav or base_out / *.wav
            for alt in (base_out / model, base_out):
                stems = collect_stems(alt)
                if stems:
                    stem_dir = alt
                    break
        if not stems:
            raise RuntimeError(f"Demucs finished but produced no WAV stems under {base_out}")

        return {
            "ok": True,
            "cached": False,
            "model": model,
            "audio": str(audio_path),
            "outputDir": str(stem_dir),
            "stems": stems,
        }

    def ipc_alive(self, timeout: float = 0.25) -> bool:
        try:
            with urllib.request.urlopen(f"{self.ipc_url}/health", timeout=timeout) as resp:
                data = json.loads(resp.read().decode("utf-8"))
                return bool(data.get("ok"))
        except Exception:
            return False

    def call_ipc(self, method: str, params: dict) -> dict:
        payload = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}).encode("utf-8")
        req = urllib.request.Request(
            f"{self.ipc_url}/rpc",
            data=payload,
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=30.0) as resp:
            body = json.loads(resp.read().decode("utf-8"))
        if "error" in body:
            raise RuntimeError(body["error"].get("message", str(body["error"])))
        return body["result"]

    def run_cli(self, args: list[str]) -> dict:
        if not self.editor_bin.is_file():
            raise RuntimeError(f"rdnx-editor binary not found: {self.editor_bin}")
        proc = subprocess.run(
            [str(self.editor_bin), *args],
            capture_output=True,
            text=True,
            encoding="utf-8",
        )
        if proc.stdout.strip():
            data = json.loads(proc.stdout)
            if proc.returncode != 0 and data.get("ok", True):
                raise RuntimeError(proc.stderr.strip() or f"rdnx-editor exited with {proc.returncode}")
            return data
        if proc.returncode != 0:
            raise RuntimeError(proc.stderr.strip() or f"rdnx-editor exited with {proc.returncode}")
        return {"ok": True}

    def call_tool(self, name: str, args: dict) -> list[dict]:
        args = args or {}
        use_live = not args.get("chart") and self.ipc_alive()

        live_only = {"chart_state", "chart_open", "chart_undo", "chart_redo", "chart_seek", "chart_playback"}
        if name in live_only:
            if not self.ipc_alive():
                raise RuntimeError(
                    f"Tool '{name}' requires a running rdnx-editor GUI with --ipc enabled ({self.ipc_url})"
                )
            method_map = {
                "chart_state": "editor.get_state",
                "chart_open": "editor.open",
                "chart_undo": "editor.undo",
                "chart_redo": "editor.redo",
                "chart_seek": "editor.seek",
                "chart_playback": "editor.playback",
            }
            result = self.call_ipc(method_map[name], args)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_inspect":
            result = self.call_ipc("editor.inspect", {}) if use_live else self.run_cli(["inspect", args["chart"]])
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_validate":
            result = self.call_ipc("editor.validate", {}) if use_live else self.run_cli(["validate", args["chart"]])
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_query":
            if use_live:
                result = self.call_ipc("editor.query", args)
            else:
                cli = ["query", args["chart"]]
                if "fromBar" in args:
                    cli += ["--from-bar", str(args["fromBar"])]
                if "toBar" in args:
                    cli += ["--to-bar", str(args["toBar"])]
                if "lane" in args:
                    cli += ["--lane", str(args["lane"])]
                if "type" in args:
                    cli += ["--type", str(args["type"])]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_apply_ops":
            if use_live:
                result = self.call_ipc("editor.apply_ops", args)
            else:
                cli = ["patch", args["chart"], "--ops", json.dumps(args["ops"])]
                if args.get("out"):
                    cli += ["--out", args["out"]]
                else:
                    cli += ["--in-place"]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_render_preview":
            if use_live:
                out_arg = args.get("out")
                params = {**args, "includeBase64": not bool(out_arg)}
                result = self.call_ipc("editor.capture_preview", params)
                b64 = result.pop("base64Png", "")
                out_path = Path(out_arg) if out_arg else None
                png_bytes = out_path.read_bytes() if (out_path and out_path.is_file()) else (
                    base64.b64decode(b64) if b64 else None
                )
                return _build_image_blocks(result, png_bytes, out_path)

            with tempfile.TemporaryDirectory() as tmp:
                out_path = Path(args["out"]) if args.get("out") else Path(tmp) / "preview.png"
                cli = ["render-preview", args["chart"], "--out", str(out_path)]
                cli += ["--view", args.get("view", "playfield")]
                assets = args.get("assets") or (str(self.default_assets) if self.default_assets.is_dir() else None)
                if assets:
                    cli += ["--assets", assets]
                if args.get("audio"):
                    cli += ["--audio", args["audio"]]
                for key, flag in (
                    ("bar", "--bar"),
                    ("fromBar", "--from-bar"),
                    ("toBar", "--to-bar"),
                    ("step", "--step"),
                    ("cols", "--cols"),
                    ("width", "--width"),
                    ("height", "--height"),
                    ("speed", "--speed"),
                    ("gridDiv", "--grid"),
                ):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                if args.get("showNoteIds") is False:
                    cli.append("--no-ids")
                result = self.run_cli(cli)
                png_bytes = out_path.read_bytes()
                return _build_image_blocks(result, png_bytes, Path(args["out"]) if args.get("out") else None)

        if name == "chart_render_audio":
            if use_live:
                result = self.call_ipc("editor.render_audio", args)
            else:
                cli = ["render-audio", args["chart"], "--out", args["out"]]
                assets = args.get("assets") or (str(self.default_assets) if self.default_assets.is_dir() else None)
                if assets:
                    cli += ["--assets", assets]
                if args.get("audio"):
                    cli += ["--audio", args["audio"]]
                for key, flag in (
                    ("fromBar", "--from-bar"),
                    ("toBar", "--to-bar"),
                    ("musicVol", "--music-vol"),
                    ("sfxVol", "--sfx-vol"),
                ):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                if args.get("metronome"):
                    cli.append("--metronome")
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "chart_export":
            fmt = args.get("format", "json")
            if use_live:
                method = "editor.export_song_zip" if fmt == "song_zip" else "editor.export_chart"
                result = self.call_ipc(method, args)
            else:
                if fmt != "song_zip":
                    raise RuntimeError("Headless chart_export supports format='song_zip' (use chart_apply_ops for JSON).")
                cli = ["export-song-zip", "--chart", args["chart"], "--audio", args["audio"], "--out", args["out"]]
                for key, flag in (
                    ("cover", "--cover"),
                    ("id", "--id"),
                    ("name", "--name"),
                    ("author", "--author"),
                    ("genre", "--genre"),
                ):
                    if args.get(key):
                        cli += [flag, str(args[key])]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "audio_separate_stems":
            result = self._separate_stems(args)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "audio_estimate_tempo":
            if use_live:
                result = self.call_ipc("editor.analyze_tempo", args)
            else:
                cli = ["analyze-tempo", args["audio"]]
                for key, flag in (("minBpm", "--min-bpm"), ("maxBpm", "--max-bpm"), ("maxCandidates", "--candidates")):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "audio_analyze_sections":
            if use_live:
                result = self.call_ipc("editor.analyze_sections", args)
            else:
                cli = ["analyze-sections", args["audio"]]
                for key, flag in (("chart", "--chart"), ("bpm", "--bpm"), ("offset", "--offset")):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "audio_extract_onsets":
            if use_live:
                result = self.call_ipc("editor.extract_onsets", args)
            else:
                cli = ["extract-onsets", args["audio"]]
                for key, flag in (
                    ("chart", "--chart"),
                    ("bpm", "--bpm"),
                    ("offset", "--offset"),
                    ("fromBar", "--from-bar"),
                    ("toBar", "--to-bar"),
                    ("gridDiv", "--grid"),
                    ("band", "--band"),
                    ("sensitivity", "--sensitivity"),
                    ("minIntervalMs", "--min-interval-ms"),
                    ("maxEvents", "--max-events"),
                ):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                result = self.run_cli(cli)
            return [{"type": "text", "text": json.dumps(result, ensure_ascii=False, indent=2)}]

        if name == "audio_render_spectrogram":
            if use_live:
                out_arg = args.get("out")
                params = {**args, "includeBase64": not bool(out_arg)}
                result = self.call_ipc("editor.render_spectrogram", params)
                b64 = result.pop("base64Png", "")
                out_path = Path(out_arg) if out_arg else None
                png_bytes = out_path.read_bytes() if (out_path and out_path.is_file()) else (
                    base64.b64decode(b64) if b64 else None
                )
                return _build_image_blocks(result, png_bytes, out_path)

            with tempfile.TemporaryDirectory() as tmp:
                out_path = Path(args["out"]) if args.get("out") else Path(tmp) / "spectrogram.png"
                cli = ["render-spectrogram", args["audio"], "--out", str(out_path)]
                for key, flag in (
                    ("chart", "--chart"),
                    ("bpm", "--bpm"),
                    ("offset", "--offset"),
                    ("fromBar", "--from-bar"),
                    ("toBar", "--to-bar"),
                    ("width", "--width"),
                    ("height", "--height"),
                    ("gridDiv", "--grid"),
                    ("band", "--band"),
                    ("sensitivity", "--sensitivity"),
                ):
                    if key in args and args[key] is not None:
                        cli += [flag, str(args[key])]
                result = self.run_cli(cli)
                png_bytes = out_path.read_bytes()
                return _build_image_blocks(result, png_bytes, Path(args["out"]) if args.get("out") else None)

        raise ValueError(f"Unknown tool: {name}")


def handle_mcp_message(bridge: EditorBridge, message: dict) -> dict | None:
    msg_id = message.get("id")
    method = message.get("method", "")
    params = message.get("params") or {}

    if method == "notifications/initialized":
        return None
    if method == "initialize":
        return {
            "jsonrpc": "2.0",
            "id": msg_id,
            "result": {
                "protocolVersion": PROTOCOL_VERSION,
                "capabilities": {"tools": {}},
                "serverInfo": SERVER_INFO,
            },
        }
    if method == "ping":
        return {"jsonrpc": "2.0", "id": msg_id, "result": {}}
    if method == "tools/list":
        return {"jsonrpc": "2.0", "id": msg_id, "result": {"tools": TOOLS}}
    if method == "tools/call":
        try:
            content = bridge.call_tool(params["name"], params.get("arguments") or {})
            return {
                "jsonrpc": "2.0",
                "id": msg_id,
                "result": {"content": content, "isError": False},
            }
        except Exception as error:
            return {
                "jsonrpc": "2.0",
                "id": msg_id,
                "result": {
                    "content": [{"type": "text", "text": f"Error: {error}"}],
                    "isError": True,
                },
            }
    if msg_id is None:
        return None
    return {
        "jsonrpc": "2.0",
        "id": msg_id,
        "error": {"code": -32601, "message": f"Method not found: {method}"},
    }


def main() -> None:
    if hasattr(sys.stdin, "reconfigure"):
        sys.stdin.reconfigure(encoding="utf-8")
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ipc-url", default=os.environ.get("RDNX_EDITOR_IPC_URL", DEFAULT_IPC_URL))
    parser.add_argument("--editor-bin", type=Path, default=None)
    parser.add_argument("--assets", type=Path, default=None)
    args = parser.parse_args()

    bridge = EditorBridge(ipc_url=args.ipc_url, editor_bin=args.editor_bin, default_assets=args.assets)
    for raw_line in sys.stdin:
        line = raw_line.strip()
        if not line:
            continue
        try:
            message = json.loads(line)
        except json.JSONDecodeError as error:
            response = {
                "jsonrpc": "2.0",
                "id": None,
                "error": {"code": -32700, "message": f"Parse error: {error}"},
            }
        else:
            response = handle_mcp_message(bridge, message)
        if response is not None:
            sys.stdout.write(json.dumps(response, ensure_ascii=False) + "\n")
            sys.stdout.flush()


if __name__ == "__main__":
    main()
