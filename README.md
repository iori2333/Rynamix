# Rynamix

English | [简体中文](README.zh-CN.md)

Rynamix is an unofficial recreation of C4Cat's three-lane rhythm game Dynamix, designed for landscape phones and tablets and also playable on desktop. It implements song and rank selection, three-lane gameplay, judgment and scoring, input replays, home-screen decorations, and in-game ZIP import/deletion for music packages, standalone songs, and themes. The core is written in C++23 with SDL3, and the UI is built on `rdnx-ui`.

Rights to the original game and its official assets belong to their respective owners. This repository contains only source code, schemas, and asset generation/packaging tools. Local runtime assets live under `assets/v1/`. See [Asset Tools](tools/README.md).

## Building

Initialize submodules from the repository root. Desktop builds require a C++23 compiler, CMake 3.24+, Ninja, and Python 3. By default, builds verify formatting with the host `clang-format` before compiling; see [Source Layout and Formatting](docs/development.md#source-layout-and-formatting).

```sh
git submodule update --init
git -C third_party/sdl3_ttf submodule update --init --depth 1 -- external/freetype
git -C third_party/sdl3_image submodule update --init --depth 1 -- external/jpeg external/libwebp

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Before running, generate the built-in default theme and package index into `assets/v1/` if not already present:

```sh
python -m tools.assets.generate
```

| Platform | Build & Run |
| --- | --- |
| Windows / Linux | Run `build/bin/rdnx.exe` or `build/bin/rdnx` |
| Android | Configure the Android SDK, then run `./gradlew :app:assembleDebug` inside `android/` (`gradlew.bat` on Windows) |
| HarmonyOS | Configure DevEco Studio and signing on Windows, then run `bash harmonyos/build.sh` from the repository root |

See [Build & Architecture](docs/development.md) for SDK versions, build outputs, installation, and testing commands.

## Project Structure

| Path | Contents |
| --- | --- |
| `desktop/` | Desktop entry point and command-line flags |
| `packages/rdnx/` | Shared mobile entry (`rdnx-app`), application flow, theme/song/rank/decoration loaders, media playback control, scene coordination, and page state/action handlers |
| `packages/rdnx-game/` | Chart transforms, gameplay session simulation, input recording/replay, judgment lines, playfield and note rendering, hit effects, and ending presentations |
| `packages/rdnx-ui/` | [UI components and layout](docs/development.md#ui-components-and-layout), menu pages, SVG icons and typography, grade/decoration animations, gameplay HUD and pause overlay, background blending, and scene transitions |
| `packages/rdnx-render/` | Logical canvas, images and fonts, animation sampling, particles, batched rendering, hardware video playback/upload, frame pacing, offscreen compositing, audio decoding/mixing, and the SDL3 backend |
| `packages/rdnx-platform/` | Platform windowing, virtual filesystem (`Vfs`), lifecycle, background task runner (`Task`), package/theme discovery, and platform video decoders |
| `packages/rdnx*/tests/` | Unit and component tests per package; full application integration tests live in `packages/rdnx/tests/integration/` |
| `packages/rdnx-tests/` | Shared test support library (entry point, assertions, temp directories, bounded waits, and `rdnx_test` CTest registration) |
| `android/`, `harmonyos/` | Mobile application projects |
| `schemas/v1/` | Versioned Draft 2020-12 [JSON Schemas](docs/resources.md#json-schemas) for all runtime and package manifests |
| `third_party/`, `cmake/` | Third-party dependencies and CMake modules |
| `tools/` | [Default theme generator, resource/package packers, and test fixture builders](tools/README.md) |
| `docs/` | [Documentation](docs/README.md) |
