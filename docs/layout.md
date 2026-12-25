# Interface, Layout & Transitions

English | [简体中文](zh-CN/layout.md)

The game and all UI screens share a `1920 × 1080` logical canvas with top-left origin, +X right, +Y down, and clockwise positive angles. The default desktop window is `1920 × 1080`; the logical canvas scales proportionally and centers inside the window with black letterbox bars. Mobile runs in landscape. Fonts and touch regions scale with the canvas, rendering glyphs at the output display's physical pixel density.

Song selection, rank selection, settings, decorations, and results share outer margins of 5% width (`96`) horizontally and 6% height (`64.8`) vertically. Backgrounds fill the entire canvas; gameplay uses its own playfield and HUD layout.

Settings, decorations, and results share a common header: a 48-unit page title aligned to the content top-left, a divider at `y = 78` below the content top, and body content starting `24` units below the divider. Headers and footers remain fixed while body content scrolls. Adjacent components align shared pixel boundaries via `Viewport::pixelBounds`. See [UI Components and Layout](development.md#ui-components-and-layout).

The playfield center is `(960, 540)`. Judgment line centers sit at `(960, 940)` (bottom), `(110, 470)` (left), and `(1810, 470)` (right). Bottom notes travel from `Y = −10` to `940`; side notes travel outward from `X = 960`. Mixer slider centers span `Y = 235` to `845`.

Pointer input converts from window coordinates into logical canvas coordinates on arrival; letterbox margins are ignored. Chart `position` and `width` remain in lane units, with side lane position increasing upward. Notes, guide lines, side cues, and pre-roll share approach duration in bars; at speed 1, notes travel 1.5 full approaches per second.

## Song Selection & Settings

The song list supports search, sorting (click the active sort to toggle ascending/descending), and package/category filtering (including in-game ZIP import and long-press deletion of external packages and standalone songs). Selecting a song loops its preview audio, preserving playback position across difficulties sharing the same preview file. Touch scrolling uses inertia. Decorations and Settings buttons sit at the top-right. See [Home Decorations](decorations.md).

Settings supports mouse wheel, scrollbar dragging, and touch scrolling. Sliders preview on horizontal drag and commit on release. Theme and renderer dropdowns left-align text with full-row highlight and underline; overflowing single-line labels scroll on hover.

When a fresh replay database is created **and** tutorial assets are installed, the startup screen launches directly into the basic tutorial and returns to song selection on completion. Tutorials can also be launched from Settings (returning to Settings afterward); if tutorial assets are absent from the active resource source, first-run skips straight to song selection and the tutorial buttons in Settings are disabled. See [Tutorials](resources.md#tutorials).

## Transitions

Full-page transitions are coordinated by `rdnx-ui`'s `ScreenHost`:

- Major scene changes fade the foreground out over `0.35 s` and in over `0.45 s` (song/rank previews reuse the fade-in duration).
- Navigating between song/rank selection and Decorations or Settings preserves the current preview and uses `0.18 s` fade-out and fade-in.
- Backgrounds transition based on actual displayed content: identical covers or video sources stay seamlessly in place while dimming adjusts during fade-out. When background content changes, the previous frame remains visible until the target is ready, then crossfades with the new foreground.
- Scene fade-out waits for target audio and first-frame readiness before starting fade-in; elapsed loading time never eats into fade animations. Input is suspended during full-page transitions.
- In-page selection switches (song, difficulty, rank, or rank stage) update metadata immediately without locking input and blend changed backgrounds over `0.18 s`.
- Popups (menus, sort/filter dropdowns, replay list, rank stage picker) fade over `0.12 s`; closing immediately releases input. Pause overlay and controls transition over `0.22 s`.

## Rank Selection

Song selection and rank selection are peer screens switched via the first top-right button (trophy icon for Ranks, music-list icon for Songs). Closing Decorations or Settings returns to whichever screen was active. Both screens share the draggable home character, two-column layout, inertial scrolling, cover background blending, preview playback, and bottom Start bar.

- **Left column**: rank name, cover thumbnail, and rank level, filtered by packages that declare ranks and ordered by the user's package order and each package's `ranks` array order. Ranks with missing stage dependencies stay listed so users can inspect what is missing.
- **Right column**: rank cover, title, level, and the ordered stage list showing stage index, song title, and locked difficulty/level. Selecting a stage switches the background to that song's cover and shows its best-clear stage score; clicking again returns to the rank overview. **Start Rank** always begins at Stage 1 and is disabled if any referenced package, song, or chart is missing.

| Rule | Rank Challenge Setting |
| --- | --- |
| Bleed | Enabled; health carries over across all stages |
| Character effects, Auto | Disabled (character visual remains displayed) |
| Mirror, Narrow, Accel | Disabled |
| Judgment & touch matching | Default judgment mode and default overlap priority |

Starting a rank validates all stage references and snapshots the fixed challenge rules without overwriting normal song-selection options. Retrying from Pause restarts Stage 1; exiting returns to Rank Selection. Rank results display total score, cumulative judgments, max combo peak across stages, and grade derived from the stage average score, with a stage switcher button to inspect individual stages.

## Gameplay, Pause & Retry

The default theme draws white bottom and side judgment lines with an active beat glow above the bottom line. The top bar displays progress, score, pause button, and combo (plus the health gradient when Bleed is active). The bottom-left shows song title and difficulty (or tutorial hints); the bottom-right shows active modifiers matching the results screen.

The progress bar overlays the very top edge of the canvas without taking vertical layout space. Score and combo digits advance by 61 units (scaling widest glyphs within 52). Song title and difficulty/hint center on visible glyph bounds with 12 logical pixels between lines.

Starting or retrying shows the playfield for roughly 1 second of pre-roll before music and BGA start. Resuming from Pause continues immediately; moving the app to the background pauses gameplay automatically.

When AP/FC indicators are enabled, the bottom beat glow reflects cumulative status using [theme HUD colors](themes.md#hud-colors): cyan (`#50E5F4FF`) for All Perfect, mint green (`#8FEDACFF`) for Full Combo with Good, and rose (`#B45C75FF`) after a Miss in the default theme (staying on `apGlow` when indicators are disabled). Particle density, Chain emblems, and cross-lane chord cues are configurable in Settings. See [Gameplay Rules](gameplay.md).

## Ending & Results

See [Typography & Colors](typography.md) for the exact results screen font and color specs.

Natural completion enters the results screen showing grade badge, score, max combo, and Perfect/Good/Miss counts. All Perfect and Full Combo start their live ending presentations immediately upon the final judgment and wait for the music to finish. Bleed failure freezes the score and enters silent results after the failed ending presentation completes.

The final BGA frame stays visible through gameplay end and crossfades to the cover on page transition. See [BGA Video](bga.md).
