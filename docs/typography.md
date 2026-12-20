# Typography & Colors

English | [简体中文](zh-CN/typography.md)

Global font sizes and text colors are centralized in [ui::Style](../packages/rdnx-ui/include/dnx/ui/style.h) using `1920 × 1080` logical design units. The UI uses 7 fixed size presets and 8 semantic text colors.

## Font Size Scale

| Preset (`TextSize`) | Size | Typical Usage |
| --- | ---: | --- |
| `Small` | 18 | Compact option values, filter counts, difficulty card labels |
| `Caption` | 24 | Song list subtitles, decoration thumbnail names, option group labels, rank levels, missing-dependency notices, filter/sort/metadata labels, mode summaries, HUD difficulty and tutorial hints |
| `Body` | 30 | Default body copy, settings rows, song and rank list titles, decoration section headers, rank stage titles, replay judgment details, character modifier percentages |
| `Heading` | 36 | Start, Continue, and primary action buttons |
| `Title` | 48 | Settings, Decorations, and Results headers; HUD song title; difficulty card levels and best-score digits |
| `Display` | 60 | Song and rank detail hero titles |
| `Score` | 120 | Results screen primary score |

Long song/rank titles and best-score cards shrink proportionally to fit their available width. In-gameplay score and combo digits scale to `0.98×` digit-cell height (~94.44 by default) without adding extra presets.

## Text Color Palette

| Preset | Hex | Purpose |
| --- | --- | --- |
| `primary` | `#EDF7FB` | Primary text (titles, list items, main scores, active labels) |
| `muted` | `#97B2C0` | Secondary metadata (artists, subtitles, option hints, separators, Cleared status) |
| `disabled` | `#708A9C` | Disabled controls and unavailable difficulty cards |
| `accent` | `#95EDEF` | Selected items, primary highlights, Rank levels, Fixed mode badge |
| `gold` | `#FFDD99` | Perfect, All Perfect, Auto, and Replay indicators |
| `success` | `#8FEDAC` | Good, Full Combo |
| `warning` | `#FF8596` | Miss, Failed, Strict, Bleed, missing dependencies, negative character modifiers |
| `onLight` | `#062A35` | Dark foreground text/icons on bright accent buttons (Start, Continue) and light startup backgrounds |

Domain-specific colors come from their respective data sources:

- Difficulty tints are assigned by [difficultyTint](../packages/rdnx/src/game/gameplay_hud.cpp): `BASIC`/`CASUAL` `#66DE9C`, `NORMAL` `#63B8FF`, `HARD` `#FF6F7D`, `MEGA` `#C48FFF`, and other difficulties `#B8C2CF`.
- Gameplay HUD score, combo, title, subtitle, and icon colors come from [theme `hud.colors`](themes.md#hud-colors); chart difficulty badges still use system difficulty tints.
- Best-score card digits inherit their color from the corresponding grade animation (`textWhiteMix`).

## Results Screen Specifications

The [results screen](../packages/rdnx-ui/src/screens/results.cpp) (shared by songs and ranks) uses the active theme's `fonts.text` (body) and `fonts.title` (title, falling back to `fonts.text` for missing glyphs). Panel geometry and typography are system-controlled.

| Element | Font | Size | Color |
| --- | --- | ---: | --- |
| Page header ("Results") | Body | 48 | `primary` |
| Song / rank title | Body | 60 | `primary` (scales down beyond width 1290) |
| Artist / package / selected stage title | Body | 24 | `muted` |
| Difficulty & level | Title | 30 | Difficulty tint |
| Rank level | Title | 30 | `accent` |
| Failed / All Perfect / Full Combo / Cleared | Title | 48 / 48 / 36 / 36 | `warning` / `gold` / `success` / `muted` |
| Score label & value | Title | 24 / 120 | `primary` |
| Perfect / Good / Miss labels | Title | 24 | `gold` / `success` / `warning` |
| Judgment counts | Title | 48 | `primary` |
| Combo label & total denominator | Title | 24 | `muted` |
| Max combo value | Title | 48 | `primary` |
| Bottom mode summary | Title | 24 | Auto & Replay `gold`; Mirror/Narrow/separators `muted`; Fixed `accent`; Bleed & Strict `warning` |
| Retry / Continue buttons | Body | 30 / 36 | `primary` / `onLight` on `accent` |
| Rank stage picker menu | Body | 30 | Selection menu `primary` |

Panel fill is `#07101B91`, header divider `#CCEBF72D`, and inner divider `#CCEBF723`. The vertical bar beside the score uses `accent`.

## Controls & Adding New Text

- Use `Label` for wrapped multi-line text, `MarqueeLabel` for single-line ellipsized text that scrolls when active/hovered, and `FittedLabel` for single-line text that shrinks to fit.
- When drawing text directly, measure and render with the same `render::FontView` obtained via `style.font(role)` or `style.titleFont(role)`.
- For single-line alignment, center between glyph top and baseline via [TextLine](../packages/rdnx-ui/include/dnx/ui/typography.h) while leaving clip room for descenders. Multi-line blocks use fixed line height to prevent vertical jitter when text changes.
- `ModeLabels` formats active modifiers on both gameplay HUD (right-aligned body font) and results footer (left-aligned title font). `StatGroup` distributes equal columns for judgment counts and character modifiers with 42-unit vertical center spacing between label and value.
