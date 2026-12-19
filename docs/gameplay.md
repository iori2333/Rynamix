# Gameplay, Scoring & Replays

English | [简体中文](zh-CN/gameplay.md)

The Rynamix playfield consists of a bottom piano lane and left/right side lanes. The bottom lane accepts taps, holds, and chains; each side lane is configured per chart as Pad, Mixer, or hidden. Song selection supports text search, sorting, and package/category filtering. Switching songs preserves the selected difficulty when available, falling back to the lowest available difficulty otherwise.

## Notes & Input

| Note | Interaction |
| --- | --- |
| Tap | Tap at the note's position near the judgment line |
| Hold | Hit the head, then keep at least one touch inside the judgment zone until the tail |
| Chain | Maintain contact and slide through consecutive notes; side Mixers judge by slider position |

Any touch inside a Hold's active zone sustains the Hold. Cross-lane chord cues highlight Tap and Hold notes that arrive simultaneously on the bottom lane and a side lane (or on both side lanes); Chains keep their standard appearance. The Chain center emblem can be toggled off in Settings.

When **Bar Guide Lines** are enabled under Settings → Display, horizontal guide lines appear on the bottom lane once music playback begins, spanning between the inner edges of active side judgment lines (or to the screen edge when a side lane is disabled). Active side lanes display vertical guide lines from the top down to the bottom judgment line. Guide lines follow explicit `Bar` markers in the chart when present, or fall back to integer bar boundaries.

## Timing Windows & Judgment Modes

Charts are timed in bars (`barPerMin = BPM / 4` for 4/4 charts). Casual uses a wider Perfect window; Normal shares Casual's Good window with a tighter Perfect window; Hard, Mega, and Giga share one set of windows.

| Difficulty | Perfect (bars) | Good (bars) | Miss outer edge (bars) |
| --- | ---: | ---: | ---: |
| Casual | 0.0625 | 0.125 | 0.15625 |
| Normal | 0.0390625 | 0.125 | 0.15625 |
| Hard / Mega / Giga | 0.0390625 | 0.1015625 | 0.15625 |

At 1× playback speed, **Default** computes each half-window in seconds as `base × 240 / clamp(BPM, 120, 160)`. **Fixed** always evaluates windows at 160 BPM for the chart's difficulty. **Strict** fixes windows to ±40 / ±110 / ±160 ms. Hits outside the Good window and within the Miss outer edge register as Miss.

Judgments use pointer event timestamps. A single press selects one chart timestamp and judges all eligible overlapping Tap, Hold head, and bottom Chain notes at that timestamp. Continuous contact or sliding still judges bottom Chains. When a bottom Tap and Chain compete on a press, an unjudged Tap under the pointer that qualifies for Perfect takes priority. When a press overlaps multiple timestamps on the same lane, unjudged groups currently within Perfect or Good windows are resolved in chart order first; genuinely early presses can still judge Miss, unless the touch also falls inside an already-judged group and only a farther future group would be judged Miss early.

In the overlap zone between the bottom lane and a side Pad, the closer-in-time candidate takes priority; simultaneous eligible notes on both lanes are judged together.

## Volume & Hit Sounds

Settings provides Master, BGM, and SFX volume sliders. Master scales overall output; BGM controls song previews, gameplay music, tutorials, and results music; SFX controls hit sounds and the failure cue. Changes apply immediately and persist on slider release. Muting BGM keeps timing and judgment intact.

Tap and Hold share a short percussive hit sound; Chain uses a lighter, higher-pitched companion sound. Both are preloaded into reusable voice pools and triggered by actual judged note type across manual play, Auto, and replays.

## Scoring & Grades

```text
score = trunc((920000 × Perfect + 80000 × maxCombo) / totalNotes)
      + trunc(552000 × Good / totalNotes)
```

Both Perfect and Good maintain combo; Miss breaks combo. An All Perfect yields 1,000,000; an all-Good full combo yields 632,000.

| Grade | Score Threshold |
| --- | --- |
| O | > 999,999 |
| Y | > 980,000 |
| X | > 950,000 |
| S | > 900,000 |
| A | > 800,000 |
| B | > 700,000 |
| C | > 600,000 |
| D | > 500,000 |
| E | > 400,000 |
| F | Otherwise |

## Gameplay Options

- **Background**: choose Video (BGA), Cover, or Off. See [BGA Video](bga.md).
- **Mirror**: mirrors the chart horizontally; **Narrow** scales note width to 75% or 50%; **Accel** enables accelerated note approach.
- **Bleed**: enables health (base max 10,000; Perfect +20, Good +10, Miss −500). Starts full; reaching 0 fails the chart.
- **Character**: enabled by default; applies the selected character's Bleed health modifiers. See [Character Effects](decorations.md#character-effects).
- **Auto**: defaults to Off and cycles through Off → Full Auto → L Auto → R Auto → LR Auto. Side Auto modes automate only the specified side lane(s).

## Replays

Manual clears (Cleared, Full Combo, or All Perfect) automatically save an input replay. Auto modes, replay playback, tutorials, and failed runs do not save replays. Each song/difficulty retains its top 5 valid records (plus any records referenced by saved rank clears), ordered by score descending and then newest first.

The button left of Start opens the replay list for the selected difficulty, showing score, date, and Fixed/Strict mode if used. The best score and grade appear at the bottom-left of the song info panel and expand to show Perfect/Good/Miss counts.

Replays match on `(songKey, chartId, difficulty, chartSha256)`. Records for charts with different hashes are preserved separately, while only matching records appear for the active chart. Replay playback evaluates inputs under the current judgment/option settings.

Replays and score summaries are stored locally in `replays.sqlite3`: `replay_data` holds chart identity and CBOR-encoded input streams, `song_replay` holds single-song summaries, and `rank_replay` holds rank totals plus ordered `song_replay` IDs. Clearing a rank also writes individual stage records visible on the song selection page. CBOR input objects fix `canvas` to `[1920, 1080]` with top-left origin so window resizes never distort replay coordinates; each frame records bar position, delta time, interactive/playing flags, pointer events (7 fields), and active pointers (5 fields). Replays use the current playback rate (rank runs always play at 1×). See [Local Data](development.md#local-data).
