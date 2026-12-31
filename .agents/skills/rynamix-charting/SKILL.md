---
name: rynamix-charting
description: >-
  Guide for authoring, auditing, previewing, and exporting playable 3-side Rynamix
  (Dynamix-style) charts using the rynamix-chart-editor MCP server and audio analysis
  tools. Use whenever the user asks to create, edit, re-chart, refine, or review a
  gameplay chart, or to compose patterns for a song with rdnx-editor.
---

# Rynamix Chart Authoring Skill

Author musical, human-playable 3-side Rynamix charts via the `rynamix-chart-editor`
MCP server. Read [references/mechanics-and-mcp.md](./references/mechanics-and-mcp.md)
for exact playfield constants, judgment windows, MCP parameters, and `EditOp` schemas.

---

## Mandatory Workflow (End-to-End via MCP)

Follow these stages in order; **never skip listening or verification**.

### 1. Connect & Load Media
1. Check whether `rdnx-editor --ipc` is running with `chart_state`. If not and a live
   preview is helpful, launch `rdnx-editor --ipc 47820` in the background (or run the
   MCP tools in headless mode by passing explicit `chart` / `audio` paths).
2. Call `chart_open` with `newChart: true` (or an existing `chart`), `audio`, optional
   `cover`, `author`, and `genre`.

### 2. Listen First, Then Analyze Audio
1. **Listen to the actual song audio** (e.g., via multimodal `read_file` with
   `AudioOptions`) to identify real musical phrasing: Intro, Verse, Build-up,
   Breakdown, Drop, Climax, Outro, instrument roles, and exact ending beat.
2. Run `audio_estimate_tempo` and `audio_analyze_sections` to establish `barPerMin`
   (`BPM / 4`) and initial `timeOffset`.
3. Run `audio_extract_onsets` (optionally per band: `low`, `mid`, `high`, or after
   `audio_separate_stems`) and check median `snapErrorMs` across early/mid/late
   sections. Adjust `timeOffset` until strong transients lock within **±5 ms** with
   no drift across the song.
4. Apply calibrated metadata via `chart_apply_ops` (`set_metadata` with `song`,
   `songId`, `mapId`, `difficulty`, `level`, `barPerMin`, `timeOffset`, `leftRegion`,
   `rightRegion`).

### 3. Plan Section-by-Section 3-Side Choreography
Before generating notes, write down a section plan mapping each musical section to:
- **Lane roles**:
  - `Center` (Piano): main melody, chords, syncopated riffs, staircases, Hold+Tap interplay.
  - `Left` / `Right` in `Pad` mode: punchy kicks, snare/clap accents, sustained bass Holds, symmetric dual-side impacts.
  - `Left` / `Right` in `Mixer` mode: smooth continuous `Chain` ribbons following hi-hats, filter sweeps, arpeggio swells, or trance pads.
  - `Left` / `Right` in `Auto` mode (default when `leftRegion`/`rightRegion` omitted): seamlessly shifts between `Pad` (`Tap`/`Hold`) and `Mixer` (`Chain`) across musical sections (e.g., Dual Pad drop → Dual Mixer breakdown → Pad+Mixer climax).
- **Target density curve**: clear dynamic contrast (Intro/Breakdown breathe; Build-up ramps; Drop/Climax peaks; Outro resolves cleanly on the true final beat).

### 4. Author & Push via `chart_apply_ops`
- Push edits in clean, undoable transactions via `chart_apply_ops` with descriptive
  `label`s (e.g. `"Author Drop 1 (Bars 17-32)"`) so the user can inspect or `Ctrl+Z`
  in the live GUI.
- For large charts, compose structured musical phrase builders rather than verbose
  raw tool payloads, then apply via `chart_apply_ops` (or local IPC `editor.apply_ops`)
  in 1–2 atomic transactions.

### 5. Validate, Inspect, Render & Audition (Required Gate)
1. **Static Validation**: Call `chart_validate` and `chart_inspect`.
   - Must have **0 Errors** and resolve all unintended Warnings.
   - Verify combo, average/peak NPS, and per-bar density match the target difficulty.
   - Verify finger-budget playability matching the difficulty tier: **strictly 2-finger
     playable for `BASIC`/`CASUAL`/`NORMAL`/`HARD`** (no 3-finger collisions), and
     **ergonomic multi-finger (3–4 fingers) choreography for `MEGA`/`GIGA`/`TERA`**.
2. **Visual Inspection**:
   - Call `chart_render_preview` (`view: "timeline"` and `view: "playfield"` contact
     sheet across key drops and side transitions) and inspect the rendered PNGs.
   - Call `audio_render_spectrogram` over at least one high-energy phrase to verify
     note timestamps align visually with real audio transients.
3. **Aural Audition**:
   - Call `chart_render_audio` (`metronome: false`) on key transitions and climax bars,
     then **actually listen to the rendered WAVs** to verify hitsounds feel rhythmic,
     locked to the melody/drums, and free of off-beat clutter.
4. **Iterate & Export**:
   - Fix any awkward pattern, overlap, crowded bar, or mistimed accent found in
     preview/audition.
   - Export with `chart_export` (`format: "json"` and optionally `"song_zip"`), and
     if the GUI is open, `chart_seek` to a good starting bar for user review.

---

## Core Chart Design Principles

1. **Musicality Over Onset Density**
   - Every note must correspond to an audible musical event. Omit faint spectral noise,
     reverb tails, and unmotivated filler.
   - Mirror the song's real structure: let Breakdowns breathe, build tension gradually
     before Drops, and end cleanly on the final musical impact.
2. **Respect Side Panel Physics**
   - **`Mixer` segments**: 100% continuous `Chain` ribbons with smooth, reachable slider
     deltas (typically `≤ 0.6–0.8` units per 8th note). Give Mixer segments musical
     rests and phrasing—never a 100% duty-cycle robotic snake.
   - **`Pad` segments**: Discrete, readable rhythmic `Tap` and `Hold` anchors (e.g.,
     Bottom `0.8`, Mid `1.9`, Top `3.0`).
   - **`Auto` side transitions**: Keep `≥ 0.35s` (prefer `≥ 0.25` bar) clean buffer
     between adjacent `Chain` and `Tap`/`Hold` notes so slider anticipation and exit
     complete cleanly. Remember slider Y position is **preserved across Mixer segments**,
     so design re-entry heights thoughtfully.
3. **Finger Budget & Ergonomics by Difficulty Tier**
   - **`BASIC` / `CASUAL` / `NORMAL` / `HARD` — Strictly 2-Finger Playable**:
     - Design charts to be **theoretically playable with 2 fingers**: never require 3+
       simultaneous touches at any timestamp.
     - During a Center `Hold + Tap` phrase, anchor the `Hold` clearly on one side
       (e.g., `[0.0, 1.4]`), place taps on the opposite side (`[2.6, 5.0]`), and **rest
       the side lanes** so a third finger is never required.
   - **`MEGA` / `GIGA` / `TERA` — Ergonomic Multi-Finger Choreography (3–4 Fingers)**:
     - Actively incorporate **multi-finger (3–4 finger) 3-side patterns** as a core part
       of high-difficulty expressiveness, **strictly respecting 2D human hand anatomy**
       on the `1920 × 1080` playfield (every simultaneous note set MUST partition cleanly
       into a **Left Hand** and a **Right Hand**, max 2 fingers per hand on MEGA):
       - **One hand on Center chord (`≤ 2.0` units span) + other hand on Side (any
         height)**: e.g., Left hand hits Left Pad (Low/Mid/High) while Right hand plays
         a compact 2-note Center chord (`[2.0, 3.0] + [4.0, 5.0]`), or vice versa.
       - **One hand splitting Side + Center**: ONLY valid when the Side note reaches the
         **lower corner zone** (bottom `pos ≤ 1.0`, near `y = 700–900`) AND the Center
         note sits on the **adjacent outer edge** (`pos ≤ 1.0` for Left hand, `pos ≥ 3.0`
         for Right hand, 2D pixel distance `≤ 450 px`).
       - **4-finger Dual Side + Dual Center chords**: Left hand takes `Left LOW + Center
         left (0.0)`, Right hand takes `Right LOW + Center right (4.0)`.
       - **3-note / 4-note Center chords** (sides rest): split cleanly into Left hand
         (`≤ 2.0` span) + Right hand (`≤ 2.0` span).
       - **NEVER** combine `Left Side + Right Side + Center Middle (pos 1.5–2.5)`—no
         two-handed human can reach both side rails and the bottom center at once!
       - **NEVER** force one hand to hold/tap a **HIGH Side note** (`pos ≥ 2.0`,
         `y < 600`) while simultaneously tapping **Center** (`y = 940`), nor combine a
         wide `Center 0.0 + 4.0` chord with a HIGH Side note!
   - Alternate hands naturally on 16th-note bursts and staircases; avoid unnatural
     cross-overs.
   - **Account for `Chain → Tap/Hold` and Hold-tail overlay finger-stacking (`叠指`)**:
     - Unlike `Tap → Chain` (which flows smoothly with one press-and-slide finger),
       placing a `Chain` shortly before a `Tap` or `Hold` requires **two-finger
       stacking (`叠指`)** to guarantee `Perfect` on both—one finger takes/slides the
       leading `Chain` while another makes the fresh press required by `Tap`/`Hold`.
     - Similarly, when layering a `Tap` over an active `Hold`: in the **middle** of
       the Hold (`> good` before `tail.time`), the Hold's ~200 ms release grace lets a
       single finger briefly lift and re-tap safely; however, if a `Tap` sits **near
       the Hold tail** (within the tail's `Good` window, `tail.time - good` to
       `tail.time - perfect`), lifting causes the tail to grade `Good` after 2 frames,
       so **two-finger stacking (`叠指`)** is required to guarantee `Perfect`.
     - Treat both situations as consuming an extra finger slot: **avoid them on
       `HARD` and below** (or when they would push a 2-finger chart to 3 fingers), and
       use them deliberately within the ergonomic multi-finger budget on `MEGA+`.
4. **Clean Visual Readability & Full-Width Note Sizing**
   - Use the **full `[0.0, 5.0]` playfield width** and snap to clean canonical columns
     (e.g., standard 5-column `0.0 / 1.0 / 2.0 / 3.0 / 4.0` with `width = 1.0`, or
     4-column `0.0 / 1.35 / 2.65 / 4.0`) rather than cramping notes toward the middle
     or using noisy arbitrary decimals. Do **not** artificially avoid the left/right edges
     of Center—nearest-note judgment handles the side corners cleanly.
   - **Respect the 2:1 pixel-scale difference between Center (`300 px/unit`) and Side
     (`144 px/unit`)**:
     - **Center**: default standard width is **`1.0`** (`300 px`)—keep normal melodies
       and 16th runs at **`1.0`** rather than shrinking them skinny; use **`1.2–1.5`**
       for heavy accents/Holds, and reserve narrow `< 0.85` widths only for deliberate
       expressive highlights or dense multi-finger splits.
     - **Side `Pad`**: standard width is **`2.0`** (`288 px`, matching a standard
       Center note's physical size!), agile multi-step Pad fills **`1.5–1.8`**, heavy
       impacts/Holds **`2.0–3.0`**. Avoid `1.0`-wide Pad notes—they look and feel half
       size on screen!
     - **Side `Mixer`**: standard ribbons **`1.0–1.5`** (`144–216 px`), wide swells
       **`1.5–2.0`**, nimble sweeps **`0.8–1.0`**.

---

## Pattern Craft, Flow & Restrained Creativity

### Building Great Game Feel (Flow)
- **Follow physical momentum**: map pitch rise to left→right (or bottom→top on sides)
  and pitch fall in reverse; end each phrase so hand momentum leads naturally into the
  next downbeat instead of forcing jarring teleports.
- **Consistent timbre-to-space mapping**: keep stable instrument-to-lane roles within a
  song (e.g., lead on Center, kick on Left Pad, synth/hi-hat sweeps on Right Mixer) so
  players build intuitive muscle memory within 4 bars.
- **Theme, variation, and rich pattern vocabulary**: establish a clean, readable motif
  on the first pass of a phrase, then evolve every 4–8 bars by rotating across varied
  pattern archetypes—**interval jumps, symmetric/skewed chords, 2-hand split trills,
  Hold+Tap interplay, `Tap → Chain` glides, cross-plane relays, and syncopated
  accents**. Never fall into monotonous single-pattern loops (especially filling long
  drops with endless `0-1-2-3-4-3-2-1` zig-zag staircases).
- **Contrast and breathing room**: create impact through density and width contrast
  (pull back in Breakdowns with Holds or light slides before opening wide chords and
  3-side motion on the Drop).

### Creative 3-Side Techniques (Use Selectively)
- **Cross-plane relay**: sweep a Center staircase toward the edge and seamlessly
  continue upward along the adjacent Pad or Mixer rail on an ascending musical fill.
- **Hold anchor + cross-lane counter-melody**: hold a sustained bass/pad note on one
  side (or one half of Center) while the other hand plays the melody or slides Mixer.
- **Symmetric framing**: expand chords outward on strong downbeats and draw phrases
  inward on transitions; use mirrored or contrary-motion Dual Mixer arcs in serene
  breakdowns.
- **Expressive `Tap + Chain` slides**: start vocal bends or synth glides with a crisp
  `Tap` followed by smooth stepped `Chain`s tracing the pitch contour (single-finger
  press-and-slide). Remember the reverse (`Chain` closely leading `Tap`/`Hold`) is *not*
  a single-finger slide—it demands `叠指` (finger-stacking) for guaranteed `Perfect`, so
  reserve tight `Chain → Tap/Hold` transitions for deliberate higher-difficulty accents.
- **Musically motivated `Auto` mode switches**: tie `Pad ↔ Mixer` transitions to real
  arrangement shifts (e.g., Dual Pad drum drive → Dual Mixer pad breakdown → Pad+Mixer
  drop), taking advantage of preserved slider Y position for smooth re-entry.
- **Syncopated accents & brief rests**: emphasize off-beat grooves (`3-3-2`, claps) on a
  side lane or leave a deliberate 1-beat breath right before a wide impact chord.
- **Layered notes over active Holds (Hold 叠键)**: the engine allows placing `Tap`,
  `Chain`, or even another `Hold` temporally (or spatially) over an active `Hold` on
  `Center` or `Pad` lanes to express counter-rhythms, accented pulses inside a sustain,
  or rich visual layering. Note the tail timing nuance: a `Tap` in the middle of the
  Hold (`> good` before `tail.time`) can be single-finger lift-and-retapped within the
  ~200 ms release grace, whereas a `Tap` inside the Hold tail's `Good` window forces
  `叠指` (finger-stacking) to guarantee `Perfect`. Use **sparingly** and verify
  sight-readability in preview renders so the overlay never obscures the Hold body or
  upcoming notes (and on `Auto` side lanes, never place a `Chain` inside an active
  `Hold`).
- **Seam-pinch simultaneous hits (掐缝配置)**: a single press has `touchWidth = 0.6`
  units (`180 px` on Center, `86.4 px` on Side) and judges **all** overlapping notes at
  the exact same timestamp (`note.time`) simultaneously—both across a narrow seam
  (`< 0.6` units, e.g., `0.15–0.35` gap) on the same lane and across the Center + Side
  Pad bottom-corner overlap zone. You can deliberately design expressive "掐缝"
  (single-finger seam-pinch) chords or compact 3-note-with-2-fingers patterns when
  visually clear and musically justified, while using them with restraint.

### Restraint & Anti-Backfire Rule (Critical)
- **Never abuse creative gimmicks**: novel configurations (frequent `Auto` switches,
  cross-plane relays, tight syncopations, narrow expressive notes, unconventional
  asymmetries) must be **evaluated with restraint and introduced only where the music
  genuinely calls for them**.
- **Readability and flow always outrank novelty**: a chart packed with constant tricks
  exhausts sight-reading, breaks flow, and feels gimmicky rather than fun. Anchor
  80%+ of the chart in solid, readable core patterns and reserve signature creative
  moments for memorable musical highlights (pre-drop fills, breakdowns, climax hooks).
- **Quick feel check**: before finalizing, verify (1) sight-readability without
  memorization, (2) hitsound-only WAV sounds like a cohesive musical performance, and
  (3) every creative pattern feels earned rather than forced.

---

## Hard Red Lines (Never Violate)

1. **NEVER put `Tap`, `Hold`, or `Sub` on a `Mixer` lane** — it is physically unplayable
   and a validation Error (`non_chain_on_mixer_lane`).
2. **NEVER mix `Chain` on an explicit `Pad` lane for new charts** — runtime supports it
   only for legacy community chart compatibility, and the editor warns (`chain_on_pad_lane`).
   Use `Auto` mode whenever a side lane needs both `Pad` and `Mixer`.
3. **NEVER overlap `Chain` with `Tap`/`Hold` in `Auto` mode** — same-timestamp conflicts
   or a `Chain` inside an active `Hold` are validation Errors (`conflicting_side_note_types`).
   Never leave `< 0.35s` between `Chain` and `Tap`/`Hold` (`tight_side_mode_switch`).
4. **NEVER generate blind onset-threshold ping-pong charts** — writing a script that
   fires on raw flux thresholds with mechanical `pos += dir * step` without listening
   produces unplayable, unmusical charts.
5. **NEVER violate difficulty finger-budget, hand anatomy, or create teleports** — never
   require 3+ simultaneous fingers on `HARD` or below; on `MEGA+`, every simultaneous
   multi-finger pattern MUST partition cleanly into two human hands (never `Dual Side +
   Center Middle`, never `HIGH Side + Center` on the same hand, same-hand Center chord
   span `≤ 2.0` units), and never create instant `0.5 → 4.5` 16th-note Mixer teleports.
6. **NEVER create unreadable same-timestamp stacks or cluttered Hold overlays** — keep
   standard chords cleanly separated (`≥ 0.2` units) unless designing an intentional,
   visually clear seam-pinch (`掐缝`) configuration; layered `Tap`/`Chain`/`Hold` notes
   over an active `Hold` are allowed on `Center`/`Pad` for expressiveness, but must stay
   sparse and sight-readable (and never put a `Chain` inside an active `Hold` on an
   `Auto` side lane).
7. **NEVER place Mixer Chains outside slider reach** — keep Mixer Chain centers
   comfortably within the slider's clamped reach (`position` + `width/2` within
   `≈ [0.45, 4.55]`), while Side `Pad` notes may freely span `[0.0, 5.0]`.
8. **NEVER copy official charts** — always author original choreography from the audio.
9. **NEVER spam gimmicks or over-switch `Auto` modes** — frequent unnecessary
   `Pad ↔ Mixer` switches (every 1–2 beats) or stacked novelty patterns ruin
   sight-reading and game feel; prioritize clean flow and use creative configurations
   sparingly at genuine musical highlights.
