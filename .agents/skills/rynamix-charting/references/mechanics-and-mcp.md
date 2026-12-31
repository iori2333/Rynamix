# Rynamix Gameplay Mechanics & MCP Reference

## 1. Playfield Geometry & Judgment Constants

- **Coordinate system (`[0.0, 5.0]` continuous lateral units)**:
  - `center`: horizontal left → right (`x = 210 .. 1710`, `300 px/unit`, judgment line `y = 940`). Standard width `1.0` (`300 px`), Holds/accents `1.2–1.5`.
  - `left` / `right`: vertical **bottom → top** (`0.0` at `y = 900` near corner, `5.0` at `y = 180` near top, `144 px/unit`; judgment lines at `x = 110` / `1810`). Because side scale is `0.48×` of Center, standard Side `Pad` width is **`2.0`** (`288 px`, range `1.5–3.0`), while Side `Mixer` ribbons are typically **`1.0–1.5`** (`1.5–2.0` for wide swells).
- **Touch widths**:
  - Piano (`center`) & side `Pad`: `touchWidth = 0.6` units (`180 px` on center, `86.4 px` on side).
  - Side `Mixer`: `mixerTouchWidth = 1.528` units (`220 px`), slider center clamped to `y ∈ [235, 845]` (`position ≈ 0.38 .. 4.62`).
- **Nearest-note resolution & simultaneous seam-pinch (`掐缝`)**:
  - `pianoHitRegion` (`y ≥ 780`) overlaps `sideHitRegion(Pad)` (`left x ≤ 350`, `right x ≥ 1570`), and a single press owns one chart timestamp (`selected->time`, nearest note by time and center distance wins)—so Center notes may freely use the full `[0.0, 5.0]` width including edges `0.0` and `4.0`.
  - `scorePressRange` judges **every** overlapping note sharing that exact `note.time` within `touchWidth = 0.6` (both across a narrow `< 0.6`-unit seam on the same lane and across the Center + Side Pad corner overlap), enabling deliberate single-finger seam-pinch (`掐缝`) patterns.
- **Judge windows (`HARD`/`MEGA`/`GIGA` default, 120–160 BPM; rescaled outside)**:
  - Perfect: `±0.0390625` bar (`~±47 ms` at 125 BPM, `~±39 ms` at 150 BPM)
  - Good: `±0.1015625` bar
  - Miss: `±0.15625` bar
- **Note mechanics**:
  - `Hold`: tail (`Sub`) auto-completes on entering `tail.time - perfect`; no release timing penalty. Active Holds do **not** block placing additional `Tap`, `Chain`, or overlapping `Hold` notes on `Center` or `Pad` lanes (use sparingly for readability; never place `Chain` inside an active `Hold` on an `Auto` side lane). Release grace is `~0.2s` (`1 / dt / 5` frames) while `remaining > good`—so a single finger can briefly lift and re-tap a mid-Hold `Tap`—but drops to 2 frames inside the tail's `Good` window (`remaining ≤ good`), meaning a `Tap` placed close to a Hold tail requires **finger-stacking (`叠指`)** to guarantee `Perfect`.
  - `Chain` (Center/Pad slide): catches early window up to `0.5 × perfect` and skips recent late window `[-perfect, 0]`; fresh press uses full Perfect window. Because `Tap`/`Hold` strictly requires a fresh `Down` press (never triggered by sliding) and an early single-finger press can be claimed by a preceding `Chain`, a closely spaced **`Chain → Tap/Hold`** sequence requires **finger-stacking (`叠指`)** (one finger sliding/catching the `Chain`, another tapping the `Tap`/`Hold`) to guarantee `Perfect`.
  - `Chain` (Mixer): scored continuously by slider overlap; slider position is preserved across `Auto` Mixer segments.

## 2. Side Panel Modes (`leftRegion` / `rightRegion`)

| Mode | JSON value | Runtime behavior | Editor validation |
| --- | --- | --- | --- |
| `none` | `0` | Disabled/hidden lane | Warning `notes_on_disabled_side` if notes exist |
| `mixer` | `1` | Strict Mixer slider (`Chain` only) | Error `non_chain_on_mixer_lane` on `Tap`/`Hold`/`Sub` |
| `pad` | `2` | Explicit Pad (legacy `Chain` judged like Piano) | Warning `chain_on_pad_lane` recommending `auto` |
| `auto` | `3` or omitted | Infers initial mode from first note (`none` if empty); auto-switches `Pad ↔ Mixer` | Error `conflicting_side_note_types`; Warning `tight_side_mode_switch` if gap `< 0.35s` |

- `Auto` slider transitions:
  - `Pad → Mixer`: semi-transparent anticipation ghost slides in after the preceding Pad note settles (`~0.05s`) up to `min(travelBars, 0.5s)` before the first `Chain`.
  - `Mixer → Pad`: slider starts sliding out after the last `Chain` settles (`~0.05s`) as the incoming Pad note enters the playfield, finishing **before** the Pad note reaches the judgment line.

## 3. Difficulty & Density Guidelines (Reference Targets)

| Difficulty | Typical Level | Avg NPS | Peak NPS | Finger Budget & Typical Choreography |
| --- | --- | --- | --- | --- |
| `BASIC` / `CASUAL` | 1–4 | 1.5–3.0 | 3–5 | **2-finger**: mostly Center 4th/8th, sparse single-side accents |
| `NORMAL` | 4–7 | 3.0–5.0 | 5–8 | **2-finger**: Center 8ths + gentle 2-side phrasing, simple Holds |
| `HARD` | 7–11 | 5.5–8.0 | 9–12 | **2-finger**: full 3-side interplay, clean 16th fills, 2-finger Hold+Tap |
| `MEGA` | 11–14 | 7.5–11.0 | 12–16 | **Multi-finger (3–4F)**: 3-side simultaneous combos, 3–4 note impact chords, fast 16th runs, expressive `Auto` switches |
| `GIGA` / `TERA` | 14–16 | 10.0+ | 16+ | **Multi-finger (4F+)**: dense 3-side coordination, sustained multi-finger holds/chords, advanced syncopation & `叠指` |

## 4. `rynamix-chart-editor` MCP Tool Reference

### Live & Headless Chart Tools
- `chart_state`: inspect active paths, playhead, playing state, playback rate, A–B loop, undo depth, selection.
- `chart_open`: load existing `chart` or start `newChart: true`, attach `audio`, `cover`, `author`, `genre` in live GUI.
- `chart_inspect`: return metadata, `sideSwitches`, lane/type counts, combo, avg/peak NPS, per-bar density, and diagnostics.
- `chart_validate`: run full schema + gameplay validation diagnostics.
- `chart_query`: query notes filtered by `fromBar`, `toBar`, `lane`, `type` (returns both bar and second timestamps).
- `chart_apply_ops`: apply atomic `ops` array with optional `label` (pushed onto GUI Undo stack).
- `chart_undo` / `chart_redo`: undo/redo last transaction in live GUI.
- `chart_seek`: move live playhead to `bar` or `seconds`.
- `chart_playback`: toggle `playing`, set `rate` (`0.25–2.0`), configure A–B loop (`loopEnabled`, `loopStart`, `loopEnd`).
- `chart_render_preview`: render `view: "playfield"` (single `bar` or contact sheet `fromBar`/`toBar`/`step`/`cols`) or `view: "timeline"` (`fromBar`/`toBar`) to `out` PNG.
- `chart_render_audio`: offline-render WAV mixing song audio, sample-accurate hitsounds, and optional `metronome` to `out`.
- `chart_export`: export `format: "json"` (`map.json`) or `format: "song_zip"` (importable standalone song archive).

### Audio-Assisted Charting Tools
- `audio_estimate_tempo`: estimate BPM candidates and downbeat phase (`minBpm`, `maxBpm`, `maxCandidates`).
- `audio_analyze_sections`: per-bar RMS/flux energy profile and detected musical section boundaries.
- `audio_extract_onsets`: extract grid-snapped onsets (`band`: `all|low|mid|high`, `gridDiv`, `sensitivity`, `fromBar`, `toBar`, `bpm`, `offset`), returning `snapErrorMs`, `strength`, `sustainBars`, `suggestHold`, `midiNote`, `contour`.
- `audio_render_spectrogram`: render log-frequency spectrogram PNG overlaid with grid lines, detected onsets, and 3-lane chart notes for visual alignment verification.
- `audio_separate_stems`: optional local Demucs stem separation (`drums`, `bass`, `vocals`, `other`) with SHA-256 WAV caching.

## 5. Atomic `EditOp` Schemas (`chart_apply_ops`)

```json
{"op": "set_metadata", "song": "Title", "songId": "song_id", "mapId": "map_id",
 "difficulty": "HARD", "level": 10, "barPerMin": 32.0, "timeOffset": 0.0,
 "leftRegion": "auto", "rightRegion": "auto"}

{"op": "add_note", "lane": "center", "type": "tap", "time": 4.0, "position": 1.5, "width": 1.0}
{"op": "add_hold", "lane": "left", "time": 8.0, "endTime": 8.5, "position": 1.0, "width": 1.2}
{"op": "update_note", "lane": "center", "id": 12, "time": 4.25, "position": 2.0, "width": 1.0}
{"op": "delete_notes", "notes": [{"lane": "center", "id": 12}]}
{"op": "shift_range", "fromBar": 8.0, "toBar": 16.0, "deltaBars": 0.5, "lanes": ["center"]}
{"op": "mirror_range", "fromBar": 8.0, "toBar": 16.0, "swapSides": true}
{"op": "quantize_range", "fromBar": 8.0, "toBar": 16.0, "gridDiv": 16}
```
