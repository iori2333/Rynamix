# Theme Packs

English | [简体中文](zh-CN/themes.md)

Theme format v1 (`formatVersion: 1`, validated by [`schemas/v1/theme.schema.json`](../schemas/v1/theme.schema.json)) organizes `theme.json` into `audio`, `icons`, `startup`, `notes`, `layout`, `hud`, `fonts`, and `animations`. External themes only need to declare the sections and slots they override; omitted or invalid slots fall back to the built-in default theme. See [tools/assets/generate/theme.json](../tools/assets/generate/theme.json) for the complete default manifest.

Playfield geometry on the `1920 × 1080` logical canvas is fixed by `rdnx-game`. The thickness of judgment line `core` strips determines where side lines, lane masks, and bar guide lines terminate. Song BGA playback is independent of themes.

## Installing, Importing, Layering & Reordering Themes

- **In-game management**: open **Settings → Packs & themes → Manage packs & themes** and switch to the **Themes** tab:
  - **Import ZIP**: click **Import theme…** and pick a `.zip` archive containing a valid `theme.json` at its root (its `id` must not be reserved `default` or conflict with an installed theme). Valid archives extract into `themes/<id>/` in the background and appear immediately.
  - **Toggle & priority layering**: themes stack from top to bottom (higher-priority enabled themes override lower-priority ones; un-overridden or invalid slots fall through to lower enabled themes and finally to the built-in default theme). Toggle any external theme on/off or drag its left handle to adjust priority; the built-in `default` theme stays pinned at the bottom and cannot be disabled.
  - **Delete**: click the delete button on an external theme and confirm; if it was enabled, it is removed from the active stack immediately. The built-in default theme cannot be deleted.
- **Manual installation**: place a theme directory or `.zip` directly inside `themes/` (repo root `themes/` on desktop, overridden via `RDNX_THEMES_DIR` or `--themes DIR`; app data `themes/` on mobile) and restart. Directories take precedence over `.zip` archives with the same ID.

Enabled themes and priority order persist in `settings.json` (`enabledThemes`, `themeOrder`). Fonts, icons, and sound effects update on the next frame; BGM applies on next track load; gameplay textures/animations apply on next play; the startup logo applies on next launch.

## Exporting a Starting Template

```sh
python tools/assets/export_theme.py
```

Exports the built-in default theme as an editable `themes/example.classic.zip` without overwriting existing files (use `--output themes/my.theme.zip` for a custom filename). Unzip, change `id` (matching the directory or ZIP stem), `name`, and `author`, and remove any keys you do not wish to override.

## Minimal Override Example

`theme.json` must sit at the archive/directory root, be UTF-8 JSON up to 64 KiB, and use safe relative POSIX paths (`/` separator, case-sensitive, no absolute paths or `..`).

```json
{
  "formatVersion": 1,
  "id": "example.tap",
  "name": "Example Tap",
  "author": "Example",
  "version": "1.0.0",
  "notes": {
    "tap": {
      "normal": {
        "left": "art/west.png",
        "body": "art/middle.png",
        "right": "art/east.png"
      }
    }
  },
  "animations": {
    "flash": {
      "normal": "motion/light.json"
    }
  }
}
```

## Sections & Slots

| Object Path | Keys |
| --- | --- |
| `audio.effects` | `hit`, `chain` (single path or `{perfect, good}`), `failed` |
| `audio.music` | `startup`, `empty`, `result`, `rankPass`, `rankFail` |
| `icons` | `settings`, `close`, `back`, `forward`, `retry`, `replay`, `play`, `pause`, `sort`, `narrow`, `mirror`, `character`, `bleed`, `accel`, `auto`, `background`, `chevronUp`, `chevronDown`, `rank`, `songs` |
| `startup` | `logo` (startup screen PNG), optional `background` (`#RRGGBBAA`, defaults to `#FFFFFFFF`) |
| `notes.tap` | `normal`, `chord` — each `{left, body, right}` |
| `notes.chain` | `normal` (`{left, body, right}`), `emblem` |
| `notes.hold` | `head`, `headChord`, `tail` (`{left, body, right}`); `rails`, `railsChord` (`{left, right}`); `pattern` (`{normal, holding}`); `chordFill`; optional style numbers (`tailPivot`, `patternLength`, `patternOpacity`, `chordLength`) |
| `layout.piano` | `core` and optional `glow` — each `{left, body, right}` |
| `layout.side` | `core` and optional `glow` — each `{bottom, body, top}` (`bottom` meets bottom lane) |
| `layout.progress` | `core` and optional `glow` — each `{body, head}` |
| `layout.slider` | `body`, `frame` (equal dimensions) |
| [`hud.colors`](#hud-colors) | Per-key `#RRGGBBAA` overrides for gameplay HUD |
| `fonts` | `text`, `title` |
| `animations.flash` | `normal`, `mixer` |
| [`animations.hit`](animations.md#particles) | `perfect`, `good`, `hold`, `mixer` |
| `animations.ending` | `ap`, `fc`, `failed` |
| `animations.startup` | Optional startup screen background animation (unified animation JSON, or `null` to disable) |
| `animations.grade` | `O`, `Y`, `X`, `S`, `A`, `B`, `C`, `D`, `E`, `F` |

Each animation slot replaces as a whole; composite strips and slider layers fall back as a unit if any part is missing, corrupt, or has mismatched height/dimensions. PNG width and height are capped at 4096 px.

## Audio, Icons and Startup Logo

```json
{
  "audio": {
    "effects": {
      "hit": {
        "perfect": "samples/tap-perfect.ogg",
        "good": "samples/tap-good.ogg"
      },
      "chain": "samples/chain.ogg"
    },
    "music": { "result": "music/score.ogg" }
  },
  "icons": { "rank": "symbols/cup.svg" },
  "startup": { "logo": "brand.png", "background": "#0A121CFF" }
}
```

- Effects preload on theme selection; music loads on demand. Use single-stream Ogg Vorbis (trim leading silence on hit sounds). `hit` (Tap/Hold) and `chain` each accept either a single path or `{perfect, good}` variants; if a theme specifies only one of `perfect` or `good`, that sample is shared by both judgments. `rankPass` plays for rank grades S/X/Y/O, `rankFail` for A–F, and `effects.failed` on gameplay failure.
- Icons are monochrome white SVGs with transparent backgrounds and proper `viewBox`; controls tint them per state.
- Startup fills the screen with `startup.background` (`#FFFFFFFF` pure white by default; `#0A121CFF` in the built-in default theme), optionally renders `animations.startup` (omit or set `null` for a static background), and draws `startup.logo` centered and scaled proportionally to width 840 logical units. Version and prompt text adapt automatically to light or dark backgrounds.

## HUD Colors

Declare any subset of `hud.colors` as `#RRGGBBAA` (`00` transparent, `FF` opaque). Default theme values:

```json
{
  "hud": {
    "colors": {
      "score": "#FFFFFFFF",
      "combo": "#FFFFFFFF",
      "title": "#EFF7FBFF",
      "subtitle": "#A3BCC9FF",
      "icon": "#EFF7FBFF",
      "topGradient": "#00000090",
      "healthGradient": "#D2182660",
      "pauseOverlay": "#00000091",
      "apGlow": "#50E5F4FF",
      "fcGlow": "#8FEDACFF",
      "missGlow": "#B45C75FF"
    }
  }
}
```

- `score` / `combo`: HUD numbers; `title`: song or tutorial title; `subtitle`: tutorial hint text (normal chart difficulty uses system difficulty tint).
- `icon` / `pauseOverlay`: pause controls and dim overlay.
- `topGradient` / `healthGradient`: top bar tint and Bleed health gradient.
- `apGlow` / `fcGlow` / `missGlow`: bottom beat glow color for All Perfect, Full Combo (with Good), and post-Miss states (set alpha `00` to hide).

## Judgment Lines, Progress Bar & Mixer Slider

`layout.piano`, `layout.side`, and `layout.progress` each load as a unit requiring complete `core` parts; `glow` is optional, but when present must supply all parts of that layer with matching heights within each layer. Default judgment lines are core-only white strips (height 7 bottom, height 5 side; progress bar height 5, head width 45).

`layout.slider.frame` and `layout.slider.body` must have identical canvas dimensions and render in order: hit flash → frame → hit particles → body (automatically mirrored on the left lane).

## Note Dimensions & Hold Styling

1 PNG pixel equals 1 logical unit on the `1920 × 1080` canvas. Optional Hold style overrides inside `notes.hold`:

| Field | Default | Meaning & Range |
| --- | --- | --- |
| `tailPivot` | `0.3` | Tail anchor ratio from top edge of tail PNG (`0`–`1`) |
| `patternLength` | `180` | Vertical repeat period of Hold interior fill (`1`–`65536`) |
| `patternOpacity` | `0.5` | Hold interior fill opacity (`0`–`1`) |
| `chordLength` | `180` | Chord highlight length from Hold head center (`0`–`65536`) |

See [Built-in Theme & Resource Packing](../tools/assets/README.md) for commands to regenerate default theme assets.
