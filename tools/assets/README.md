# Built-in Theme & Resource Packing

English | [简体中文](README.zh-CN.md)

`tools/assets/` handles procedural generation and export of the built-in default theme, packaging of the runtime resource archive (`resources.rpak`), packaging of external music packages and standalone song ZIPs, and JSON Schema regression validation.

## Authored Inputs

The default theme manifest ([generate/theme.json](generate/theme.json)), base animation definitions ([generate/animations/](generate/animations/)), built-in tutorial charts ([generate/tutorial/](generate/tutorial/)), and built-in BGM/tutorial audio tracks ([audio/](audio/)) are maintained directly in the repository with no external staging files required. Open-source font sources are downloaded and verified against pinned SHA-256 checksums into `work/fonts/` by [generate/font_sources.py](generate/font_sources.py). Prepare your Python virtual environment and dependencies as described in [Building](../../README.md#building).

## Default Theme Generation

```sh
python -m tools.assets.generate
```

This command generates `assets/v1/packages/index.json` (`formatVersion: 1`, empty `packages` array), `assets/v1/tutorial/` (built-in basic/advanced tutorial charts and audio), and the complete `assets/v1/themes/default/` directory. `audio.effects` are synthesized procedurally by [generate/create_hitsound.py](generate/create_hitsound.py), `audio.music` copies matching Ogg tracks from [audio/](audio/) (falling back to 30-second silent placeholders only when a track is missing), and all 20 SVG icons are generated procedurally by [generate/icons.py](generate/icons.py). Output paths follow `generate/theme.json`.

All generators live under [generate/](generate/). Partial regeneration flags:

| Target | Command |
| --- | --- |
| Judgment line and progress bar `core` strips | `python -m tools.assets.generate.hud_strips` |
| SVG UI icons | `python -m tools.assets.generate --icons-only` |
| Hit and failure sound effects | `python -m tools.assets.generate --effects-only` |
| Built-in BGM tracks (or missing placeholders) | `python -m tools.assets.generate --music-only` |
| Built-in audio latency calibration loop | `python -m tools.assets.generate --calibration-only` |
| Built-in tutorial charts and audio | `python -m tools.assets.generate --tutorial-only` |
| Mixer slider body and frame | `python -m tools.assets.generate --slider-only` |
| Tap, Chain, Hold, and chord note textures | `python -m tools.assets.generate --notes-only` |
| Animations and default `theme.json` | `python -m tools.assets.generate --animations-only` |
| Subsetted fonts and OFL licenses | `python -m tools.assets.generate --fonts-only` |
| Startup logo and animation | `python -m tools.assets.generate --startup-only` |

Generator modules:

- [generate/notes.py](generate/notes.py): draws all note textures (normal and chord variants). Normal and holding Hold fills share pattern length and opacity, shifting from light blue to deeper teal while held.
- [generate/flashes.py](generate/flashes.py): renders normal and mixer flash textures from [generate/animations/flash/](generate/animations/flash/). Hit particles are defined in [generate/animations/hit/](generate/animations/hit/) and use soft-edged square sprites rendered by [generate/hits.py](generate/hits.py).
- [generate/endings.py](generate/endings.py): builds the `ap`, `fc`, and `failed` live ending scenes and textures from the timelines in [generate/animations/ending/](generate/animations/ending/).
- [generate/grades.py](generate/grades.py): draws 512×512 grade badges (`O`–`F`), soft glow sprites, and per-grade particle animations using built-in grade palettes. Grades `A`–`F` render framed halos; `S`, `X`, `Y`, and `O` progressively increase particle layers, emission rate, and brightness.
- [generate/fonts.py](generate/fonts.py): subsets Orbitron and Noto Sans SC cached in `work/fonts/` and writes OFL license files; downloads are handled by [generate/font_sources.py](generate/font_sources.py).
- [generate/startup.py](generate/startup.py): renders the `Rynamix` startup logo using Orbitron SemiBold and generates the default looping startup scene (`animations/startup/scene.json`).
- [generate/create_hitsound.py](generate/create_hitsound.py): synthesizes Tap/Hold, Chain, and Failure audio effects directly into the theme directory (and also exports preview WAVs to `work/audio-preview/` when run standalone).
- [generate/calibration.py](generate/calibration.py): synthesizes the built-in 120 BPM minimalist calibration loop (`assets/v1/audio/calibration.ogg`, and exports a preview WAV to `work/audio-preview/` when run standalone).
- [generate/music.py](generate/music.py): copies authored BGM tracks from [audio/](audio/) into the theme directory, falling back to 30-second silent Ogg placeholders for missing slots.
- [generate/tutorial.py](generate/tutorial.py): installs the built-in tutorial charts from [generate/tutorial/](generate/tutorial/) and tutorial audio from [audio/](audio/) into `assets/v1/tutorial/`.
- [generate/icons.py](generate/icons.py): procedurally generates all 20 monochrome white SVG UI icons.
- [generate/slider.py](generate/slider.py): draws the Mixer slider `body` and `frame` layers.
- [generate/hud_strips.py](generate/hud_strips.py): draws the default judgment line and progress bar `core` strips.

## Exporting a Theme Template

```sh
python tools/assets/export_theme.py
```

Exports the default theme as an editable `themes/example.classic.zip` without overwriting existing files. Pass `--output themes/my.theme.zip` to export under a different filename, then edit `id`, `name`, and `author` in `theme.json`. See [Themes](../../docs/themes.md) for the full manifest format.

Shared manifest validation and theme file collection live in [theme.py](theme.py) and are reused by the generators, theme exporter, and resource packer.

## Packing Archives, Packages & Standalone Songs

- `python -m tools.assets.pack`: builds the runtime `resources.rpak` archive (invoked by CMake `pack-assets`, Android Gradle, and HarmonyOS `build.sh`).
- `python -m tools.assets.music_pack --package <package-id> --id <target-id> --name "<name>" --author "<author>" --output <out.zip>`: packs selected packages or songs into an external music package ZIP with `formatVersion: 1`.
- `python -m tools.assets.song_pack --source <dir-with-song.json> --output <out.zip>`: packs a single song directory into an importable standalone song ZIP.

## Regression Tests

Registered in [CMakeLists.txt](CMakeLists.txt) and run via CTest:

- `rdnx_theme_assets` ([test_theme.py](test_theme.py)): validates theme manifest rules, animation `_base` inheritance collection, and theme export.
- `rdnx_asset_pack` ([test_pack.py](test_pack.py)): validates dependency closure, optional roots (such as tutorial), music package merging, and standalone song packing.
- `rdnx_json_schemas` ([test_schemas.py](test_schemas.py)): validates all 11 Draft 2020-12 schemas under `schemas/v1/`, repo resource JSONs, generated `assets/v1/` files when present, and positive/negative schema constraints with zero third-party dependencies.
