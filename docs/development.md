# Build & Architecture

English | [简体中文](zh-CN/development.md)

All build commands assume the repository root as working directory. Initialize Git submodules after cloning. Before running the game or building mobile packages, generate the built-in default theme into `assets/v1/` with `python -m tools.assets.generate` if it does not already exist. See [Building](../README.md#building) and [Asset Tools](../tools/README.md).

## Source Layout and Formatting

Each package gathers its `.cpp` sources via `rdnx_library` (`CONFIGURE_DEPENDS`). Adding or removing a source file automatically updates the target on the next build. `rdnx-platform` compiles common code, desktop or mobile shared code, and the active OS backend (including the background task runner `dnx::Task`). `rdnx-render` explicitly selects its backend directory (`sdl3`). Mobile and desktop entry points build separately; tests register names, labels, and fixtures through `rdnx_test`.

Desktop and mobile builds run `format-check` before compiling by default. The host `clang-format` checks all sources, headers, and tests under `desktop/` and `packages/` against the root `.clang-format`. Failures block the build without modifying files; successful results are cached per file and invalidated whenever `.clang-format` changes.

```sh
cmake --build build --target format-check
cmake --build build --target format
```

Only running `format` manually rewrites files. Use `-DRDNX_CLANG_FORMAT=<path>` to pick a specific binary, or `-DRDNX_FORMAT_CHECK=OFF` to disable the automatic pre-build check.

## Gameplay Frame Diagnostics

`RDNX_DIAGNOSTICS` is `OFF` by default. Only Debug builds with `-DRDNX_DIAGNOSTICS=ON` compile gameplay frame timing, slow-frame logging, and CSV tracing. Release and RelWithDebInfo builds exclude diagnostic code even when sharing a build directory.

```sh
cmake -S . -B build/diagnostics -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRDNX_DIAGNOSTICS=ON
cmake --build build/diagnostics --target rdnx
```

On mobile, pass `-DRDNX_DIAGNOSTICS=ON` via Android's `externalNativeBuild.cmake.arguments` or HarmonyOS's `externalNativeOptions.arguments`. Pass `-DRDNX_DIAGNOSTICS=OFF` explicitly to clear a cached toggle.

Diagnostic builds emit `GameFrame` logs for key and slow frames. To record per-frame timings, create a `gameplay-trace/` directory alongside `settings.json` before launch. Each run records up to 2,048 frames from gameplay entry through 12 frames after the first judgment; a background task writes `manual.csv`, `auto.csv`, or `replay.csv` (with `song` in seconds and frame/stage durations in milliseconds).

## Windows & Linux

Requires a C++23 compiler, CMake 3.24+, Ninja, and Python 3. Pass `-DPython3_EXECUTABLE=<path>` if multiple Python interpreters are installed.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L smoke --output-on-failure
```

Run `build/bin/rdnx` (`build/bin/rdnx.exe` on Windows). Use `--help` for CLI flags, including `--size 960x540`, `--fps 120`, `--stage 0` (jump straight to song selection), `--assets SOURCE`, `--packages DIR`, and `--themes DIR` (see [Theme Packs](themes.md)).

Pass `-DBUILD_TESTING=OFF` to disable tests, or `-DRDNX_ASSET_TOOLS=OFF` to disable the desktop `pack-assets` target while keeping local asset paths.

### Windows Installer & Portable Package

Run [desktop/package-windows.ps1](../desktop/package-windows.ps1) to build a Release package configured to resolve `resources.rpak`, `bundles/`, and `themes/` directly beside `rdnx.exe` inside the installation directory:

```powershell
powershell -ExecutionPolicy Bypass -File desktop/package-windows.ps1
```

When Inno Setup 6 (`ISCC.exe`) is installed (`winget install JRSoftware.InnoSetup` or `scoop install inno-setup`), CPack generates a per-user installer (`%LOCALAPPDATA%\Programs\Rynamix`) so in-game ZIP import/deletion into `bundles/` and `themes/` works without administrator privileges. If `ISCC.exe` is not found (or `-Format zip` is passed), it falls back to a portable ZIP archive.

- `bundles/` and `themes/` are created empty beside `rdnx.exe` and preserved across uninstall.
- CPack Inno Setup configuration lives in [cmake/Packaging.cmake](../cmake/Packaging.cmake) and [cmake/windows/rynamix.iss](../cmake/windows/rynamix.iss).

## Android

Android uses the Gradle Wrapper. Prerequisites: JDK 17+, `python` on `PATH`, Android SDK Platform 36, Build Tools 36.0.0, NDK 28.2.13676358, and CMake 3.31.6. Set `sdk.dir` in `android/local.properties`. The app targets ARM64 with `minSdk 24`. See [android/app/build.gradle](../android/app/build.gradle).

```sh
cd android
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Use `gradlew.bat` on Windows. Gradle's `packageResources` task runs `tools.assets.pack --core-only` against `assets/v1/` to produce `assets/resources.rpak` inside the APK (bundling common assets, the default theme, and optional tutorials if present). External music packages and themes can be imported directly in-game via ZIP files or placed in the app data directory's `music-packages/` and `themes/` folders. The application ID is `dev.rynamix`.

## HarmonyOS

HarmonyOS targets ARM64 on API 26.0.0 (both target and compatible SDK). Install DevEco Studio and the matching SDK on Windows, open `harmonyos/`, and configure signing under **Project Structure > Signing Configs**. Match `signingConfig` in `harmonyos/build-profile.json5` if using a custom signing profile.

Run from Git Bash at the repository root (set `DEVECO_STUDIO_HOME` or `PYTHON` if needed):

```sh
bash harmonyos/build.sh
hdc install -r harmonyos/entry/build/default/outputs/default/entry-default-signed.hap
```

The script packs `entry/src/main/resources/rawfile/resources.rpak` via `tools.assets.pack --core-only`, then invokes `ohpm` and Hvigor. For IDE debugging, run `bash harmonyos/build.sh --assets-only` first to refresh `resources.rpak`, then run `entry`. Signed HAP output lands in `harmonyos/entry/build/default/outputs/default/`.

External music package ZIPs can be imported in-game or pushed directly to the sandbox while the app is closed:

```sh
app=dev.rynamix.game
dest=data/storage/el2/base/files/rynamix/music-packages
hdc shell -b "$app" "mkdir -p $dest"
hdc file send -b "$app" "bundles/example.pack.zip" "$dest/"
```

## Local Data

`settings.json` and `replays.sqlite3` share the application data directory. Missing settings files or `{}` fall back to defaults; every field (including nested entries in `gameOptions`, `librarySelection`, and `decorations`) is optional. For example, `{"gameOptions":{"mirror":true}}` enables Mirror while keeping all other defaults. External music packages live in `music-packages/` on mobile and `bundles/` (at the repo root) on desktop; external themes live in `themes/`.

| Platform | Typical Application Data Directory |
| --- | --- |
| Windows | `%APPDATA%\rynamix\` |
| Linux | `$XDG_DATA_HOME/rynamix/` (default `~/.local/share/rynamix/`) |
| Android | `Context.getFilesDir()` (typically `/data/user/0/dev.rynamix/files/`) |
| HarmonyOS | App sandbox `files/rynamix/` |

## Application Structure

All platforms build the `rdnx` target on top of the static library `rdnx-app` (`packages/rdnx/`), which application tests link directly.

- Desktop builds `desktop/main.cpp` to parse CLI flags, launching into the startup screen by default or directly into a requested stage/song.
- Android and HarmonyOS share `packages/rdnx/src/entry.cpp` (`SDL_main` exported by `librdnx.so` on Android and `libmain.so` on HarmonyOS), starting in `StartupMode::Interactive`.

`packages/rdnx/src/` is organized by responsibility:

- `assets/`: loaders for themes, fonts, images, animations, music packages, ranks, charts, tutorials, decorations, and in-game ZIP package/theme import & deletion (`package_import.cpp`), plus localized text and cover/thumbnail caches.
- `data/`: user settings, gameplay options, library selection/filter state, decoration selection, and SQLite replay storage.
- `game/`: screen navigation, input routing, song/rank selection, rank reward unlocking, and page view-model binding.
- `render/`: window/device lifecycle, BGA scheduling, and scene coordination.
- `audio/`: music, preview, and hit-sound preloading and playback.

## Gameplay Simulation

`rdnx-game` is a standalone static library with no windowing, audio, or filesystem dependencies. The application parses a chart and calls `prepareChart`, verifying replay signatures against the transformed chart. `Session` owns the `PreparedChart` and reuses it across retries; character health modifiers, initial rank health, playfield width, playback rate, and ending clip durations are passed to `Session::start`.

- `src/session/session.cpp`: drives pre-roll, song clock, and ending presentations, delivering the final score, health, and optional recorded frames via `takeResult()`.
- `src/session/input.cpp`: handles per-frame pointer input, recording, and replay playback using monotonic nanosecond timestamps.
- `src/rules/`: manual and Auto judgment, Hold/Mixer tracking, scoring, and health rules.
- `src/render/`: `PlayfieldRenderer` precomputes chord cues, bar guide lines, and chunked note indices (each chunk spanning Hold tails so seeks still draw active long notes), submitting field, guides, Holds, notes, flashes, slider frames, particles, slider bodies, and ending presentations in order.
- `rdnx/src/assets/playfield_assets.cpp`: resolves theme slots and animations, handles group fallback, and owns GPU textures borrowed per frame as `PlayfieldVisuals`. Beat glow, side lane cues, note fade-in/out, and Hold pattern switches are computed by `rdnx-game`. The app draws HUD last and hides it during failed endings.
- `Session::backgroundTime()` drives BGA playback and returns empty during ending presentations to freeze the video frame. `rdnx-app` resolves loop intervals and platform decoders, while `rdnx-render`'s `VideoPlayer` manages worker-thread decoding, buffering, looping, and seeking. `ui::Background` handles aspect-fill cropping, crossfading, and dimming.

## UI Components and Layout

`rdnx-ui` depends only on `rdnx-render`'s public API. Startup, song selection, rank selection, settings, decorations, results, gameplay HUD, and the pause overlay are all built from `rdnx-ui` components. The application owns `ui::Context` and page instances, supplying translated text, fonts, input, and canvas, and never leaking themes, settings, charts, or storage into `rdnx-ui`.

Song selection and rank selection share `SelectionPage` with virtualized visible-row binding. Implementation files are grouped under `src/components/`, `src/interaction/`, `src/layout/`, `src/style/`, and `src/screens/`.

Text layout uses logical units (`1920 × 1080` canvas). Single-line text centers on its line height; stacked pairs use `TextLine` and `textPairY` from `dnx/ui/typography.h` (16 logical units regular spacing, 12 for `TextSpacing::Compact`). Buttons and sliders draw 3-logical-pixel underlines via `Style::drawUnderline`.

Fixed controls live as page members: constructors build layout and wire callbacks, while `update()` synchronizes view state:

```cpp
#include "dnx/ui/layout.h"

namespace dnx::ui {
enum class MenuAction { Back };

class SamplePage final : public Page {
public:
  SamplePage() {
    setBody(content_);
    setFooter(back_);
    content_.add(description_);
    back_.onClick = [this] { actions_.push(MenuAction::Back); };
  }

  void update(std::string_view title, std::string_view description,
              std::string_view back) {
    setTitle(title);
    description_.setText(description);
    back_.setText(back);
  }

  auto takeActions() { return actions_.take(); }

private:
  Column content_{Scroll::Enabled};
  Label description_;
  Button back_;
  ActionQueue<MenuAction> actions_;
};
} // namespace dnx::ui
```

Key UI lifecycle rules:

- `ui::Fonts` caches faces at `Style::sizes` and falls back from title font to body font for missing glyphs. Call `context.setStyle(style)` only on initial load or when fonts, styles, or metrics change.
- Mount the root page via `context.mount(page)` and unmount via `context.unmount()` on leave. Call `context.layout(canvas)` before dispatching logical-coordinate pointer events (`press`, `move`, `release`, `hover`, `scroll`) and `context.advance(dt)`.
- `Row` and `Column` measure content first and distribute remaining space by positive weights (`add(child, weight)`). `ScrollView`, `VirtualList`, and the decoration catalog draw overlay scrollbars on the right edge.
- `Menu` anchors to any mounted widget and recycles visible rows. `Icon` selects power-of-two raster sizes via `IconCache` and preserves SVG data across device resets.
- `SettingsPage` (`dnx/ui/screens/settings.h`) separates option IDs from localized `SettingsLabels`, drives `ChoiceGroup`, `Select`, and `Slider` (reporting `EditPhase` for preview, commit, and cancel), and disables tutorial buttons when tutorial assets are not installed.
- Widgets notify `ui::Context` at the narrowest invalidation scope:

| Change | Call | Scope |
| --- | --- | --- |
| Color, pressed/hover state, visual-only animation | `invalidatePaint()` | Redraw only; preserve layout |
| Scroll offset or placement shift | `invalidatePlacement()` | Reposition affected subtree; reuse measurements |
| Text, spacing, child add/remove | `invalidate()` | Remeasure along parent chain; unchanged branches reuse cached results |

- `ui::ScreenHost` owns the foreground texture cache and page transition clock, reusing cached foreground textures when `context.needsRedraw()` is false, compositing overlays (`Menu`, popups) separately, and supporting `drawImmediate` for live gameplay. In-page fades use `ui::Fade` and `ui::ContentSwitch<Key>`.

Run UI tests alone with:

```sh
cmake --build build --target rdnx-test-ui-layout rdnx-test-ui-components rdnx-test-ui-settings rdnx-test-ui-screens
ctest --test-dir build -L rdnx-ui --output-on-failure
```

## Rendering & Audio

- **`rdnx-render`** (`include/dnx/render/`) provides `Device`, `Canvas`, `Texture`, `Image`, `Font`, `VideoPlayer`, animation/particle evaluators, and `AudioDevice`. The SDL3 backend uses `SDL3_image` (images and SVG rasterization), `SDL3_ttf` (with bundled FreeType), and `SDL3_mixer` (with built-in `stb_vorbis` for single-logical-stream Ogg Vorbis decoding).
- Rendering and texture ownership live on the render thread; `render::Image` decoding/scaling/compositing and `AudioClip` decoding run asynchronously on background tasks (`dnx::Task`).
- Hardware video decoders fill reusable `NV12` / `P010` frames on a worker thread and upload via `Device::uploadVideo`.
- `Device::setFrameMode` and `Device::present()` handle VSync, uncapped frames, frame pacing, and FPS sampling.
- `AudioTrack` handles play, pause, seek, loop, rate, and fade; `VoicePool` reuses preallocated hit-sound voices (two voices for Tap/Hold, two for Chain).
- Offscreen rendering (`Device::offscreen`) and offline audio mixing (`AudioDevice::offline`) allow deterministic component tests without a window or audio hardware.

## Testing

```sh
ctest --test-dir build -L smoke --output-on-failure
ctest --test-dir build -L full --output-on-failure
ctest --test-dir build --output-on-failure -j 4
```

Labels divide scope (`smoke`, `full`, `tools`) and layer (`unit`, `component`, `integration`), plus subsystem labels (`rdnx-game`, `rdnx-ui`, `rdnx-render`, `rdnx-platform`, `rdnx-app`, `audio`, `replay`, `resources`, `themes`, `settings`, etc.).

| Directory | Scope |
| --- | --- |
| `packages/*/tests/unit/` | Pure logic: judgment, chart transforms, timing, sorting, settings schema, animation sampling, transitions, and `Task` scheduling (no SDL or asset IO) |
| `packages/*/tests/component/` | Offscreen SDL rendering, VFS/resources, music package/chart/import loading, platform IO, audio playback/mixing, and UI layout/screens |
| `packages/rdnx/tests/integration/` | End-to-end app flows: pointer input to judgment, replay record/playback, theme switching, startup (including optional tutorials), settings persistence, lifecycle pause/resume, and rank stages |
| `tools/assets/` | Python regression tests: `rdnx_theme_assets`, `rdnx_asset_pack`, and `rdnx_json_schemas` |

Each C++ test links `rdnx-tests` and implements `int testMain()`. Integration tests link `rdnx-app-test-fixture` (`test::initApp`), isolating settings, SQLite databases, and external package/theme directories in temporary folders.

Synthetic test fixtures are generated in the build tree by `tools/fixtures/`: `make_app.py` builds `fixtures/app.zip` (using `Roboto-Medium.ttf` from `third_party/imgui/misc/fonts/`, synthetic charts/tutorials/themes, and synthesized WAV audio), `make_music_packages.py` builds external package/single/precedence fixtures, and `make_themes.py` / `make_resources.py` build theme and archive fixtures.
