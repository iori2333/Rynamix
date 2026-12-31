# Desktop Chart Editor (`rdnx-editor`)

English | [简体中文](zh-CN/editor.md)

`rdnx-editor` is a desktop-only chart authoring, preview, and export tool built on `rdnx-editor-core`, `rdnx-game`, `rdnx-render`, and Dear ImGui. It is excluded from Android and HarmonyOS builds.

## Building & Launching

```sh
cmake --build build --target rdnx-editor
build/bin/rdnx-editor                           # Launch interactive desktop GUI
build/bin/rdnx-editor chart.json --audio song.ogg --ipc
```

GUI options:

- `--audio FILE`: preload song audio (decodes waveform peaks and enables synchronized playback; sibling audio or `song.json` is also auto-discovered when opening a chart)
- `--cover FILE`: preload song cover image (`.png`/`.jpg`/`.webp`, bundled automatically when exporting song ZIP)
- `--assets SOURCE`: resource directory or `.rpak` archive (for theme sprites, fonts, and hit sounds)
- `--themes DIR`: external themes directory
- `--theme ID`: active theme ID (default: `default`)
- `--ipc [PORT]`: start the localhost (`127.0.0.1`) JSON-RPC 2.0 server (default port `47820`)

## Desktop Workspace

- **3-Side Direct Playfield Stage (Main Canvas)**: 1:1 `rdnx-game::PlayfieldRenderer` at native 1920×1080 with interactive beat/subdivision/position grid overlays across Center, Left, and Right lanes:
  - Direct note placement (`Tap`, `Chain`, `Hold`, `Bar`) on the active side (`Auto`, `Left`, `Center`, `Right`).
  - Direct manipulation in `Select` mode: click or box-select across all three sides, drag notes along each side's time and position axes, drag edges to resize width (horizontal on Center, vertical on Left/Right), and drag Hold tails (`Sub`) to lengthen or shorten duration.
  - Mouse wheel steps playhead by the current grid subdivision (`Ctrl+Wheel` adjusts scroll speed, `Shift+Wheel` adjusts placement width, middle-drag scrubs smoothly, right-click opens context menu).
- **Horizontal Waveform & Song Overview Dock (Bottom)**: zoomed audio waveform aligned to bars with Left/Center/Right note markers, A–B loop shading, click/drag scrubbing, and a full-song overview bar for instant jumping.
- **Collapsible Sidebar (Right)**:
  - **Inspector**: placement defaults, volume/theme controls, draft-buffered note editor (commits once on edit finish, including Hold start/end/duration), and selection batch actions.
  - **Chart**: song metadata, `BPM`, `timeOffset` micro-nudge controls, Left/Right region mode (`Auto` / `Off` / `Mixer` / `Pad`), and chart/audio/ZIP actions.
  - **Issues**: combo/peak NPS statistics and clickable validation diagnostics that jump to the offending bar and note.
  - **IPC**: localhost JSON-RPC toggle and recent call log.
- **Shortcuts**: `Space` Play/Pause, `V` Select, `1` Tap, `2` Chain, `3` Hold, `4` Bar guide, `Q`/`W`/`E`/`A` Left/Center/Right/Auto active side, `[` / `]` grid subdivision, `Up`/`Down` step playhead, `Alt` free snap, `Ctrl+Z` / `Ctrl+Y` Undo/Redo, `Ctrl+C` / `Ctrl+V` / `Ctrl+D` Copy/Paste/Duplicate, `Ctrl+S` Save, `Delete`/`Backspace` delete selection.
- **UI Language**: Defaults to Simplified Chinese (`简体中文`), switchable to English via **View -> Language**.
- **Export**: Rynamix v1 `map.json` (`schemas/v1/chart.schema.json`) and importable standalone song `.zip` (`schemas/v1/song.schema.json`).

## Headless CLI (Automation & Agent Use)

All headless commands emit structured JSON on `stdout` without opening a window:

```sh
rdnx-editor inspect chart.json
rdnx-editor validate chart.json
rdnx-editor query chart.json --from-bar 8 --to-bar 16 --lane center
rdnx-editor patch chart.json --ops '[{"op":"add_note","lane":"center","type":"tap","time":4.0,"position":2.0,"width":1.0}]' --out out.json
rdnx-editor render-preview chart.json --view playfield --bar 8.0 --assets assets/v1 --out frame.png
rdnx-editor render-preview chart.json --view playfield --from-bar 8 --to-bar 12 --step 0.5 --cols 4 --assets assets/v1 --out sheet.png
rdnx-editor render-preview chart.json --view timeline --from-bar 8 --to-bar 16 --audio song.ogg --assets assets/v1 --out timeline.png
rdnx-editor render-audio chart.json --audio song.ogg --from-bar 8 --to-bar 16 --metronome --assets assets/v1 --out preview.wav
rdnx-editor export-song-zip --chart chart.json --audio song.ogg --out song.zip
rdnx-editor analyze-tempo song.ogg
rdnx-editor analyze-sections song.ogg --chart chart.json
rdnx-editor extract-onsets song.ogg --chart chart.json --from-bar 8 --to-bar 16 --band all --grid 16
rdnx-editor render-spectrogram song.ogg --chart chart.json --from-bar 8 --to-bar 12 --out spec.png
```

Supported atomic `EditOp` types (shared by GUI Undo/Redo, headless `patch`, and live IPC `editor.apply_ops`):

- `add_note`, `add_hold`, `update_note`, `delete_notes`, `shift_range`, `mirror_range`, `quantize_range`, `set_metadata`

## Live Local IPC & MCP Server

When launched with `--ipc [PORT]` (or toggled via **Start IPC** in the toolbar), `rdnx-editor` serves JSON-RPC 2.0 over HTTP strictly on `127.0.0.1`:

- `GET /health`
- `POST /rpc`: `editor.get_state`, `editor.open` (open/new chart and attach audio, cover image, author, and genre in the live GUI), `editor.inspect`, `editor.validate`, `editor.query`, `editor.apply_ops` (pushed onto the GUI Undo stack), `editor.undo`, `editor.redo`, `editor.seek`, `editor.playback`, `editor.capture_preview`, `editor.render_audio`, `editor.export_chart`, `editor.export_song_zip`, `editor.analyze_tempo`, `editor.analyze_sections`, `editor.extract_onsets`, `editor.render_spectrogram`.

[tools/editor/mcp_server.py](../tools/editor/mcp_server.py) provides a zero-dependency Python standard-library stdio MCP server that routes calls to the live `rdnx-editor` GUI when running (and falls back to headless `rdnx-editor` CLI when no GUI window is open). In addition to chart editing and rendering tools, it exposes audio-assisted charting tools (`audio_estimate_tempo`, `audio_analyze_sections`, `audio_extract_onsets`, `audio_render_spectrogram`, and optional Demucs-backed `audio_separate_stems` with local WAV stem caching):

```sh
python tools/editor/mcp_server.py --ipc-url http://127.0.0.1:47820
```
