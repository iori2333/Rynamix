# Animation Definitions

English | [简体中文](zh-CN/animations.md)

Every theme animation (flashes, hit particles, grade badges, ending presentations, and startup scenes) uses a single unified **Animation Composition** schema ([`schemas/v1/animation.schema.json`](../schemas/v1/animation.schema.json)). A composition combines arbitrary layers (`group`, `sprite`, `sequence`, `fill`, `mesh`, `particles`) on one timeline, with optional `_base` cross-file inheritance, intra-file `presets`/`extends`, and context `variants`.

## Composition Structure

```json
{
  "duration": 0.4,
  "space": { "referenceWidth": 256 },
  "textures": {
    "perfect": "textures/perfect.png",
    "good": "textures/good.png",
    "miss": "textures/miss.png"
  },
  "layers": {
    "beam": {
      "type": "sprite",
      "channel": "flash",
      "texture": "perfect",
      "size": [384, 640],
      "pivot": [0.5, 0.875],
      "scaleWithWidth": true,
      "scale": [
        { "ease": "smooth", "keys": [[0, 1], [0.069, 1.09], [0.4, 0.76]] },
        1
      ],
      "opacity": { "keys": [[0, 1], [0.043, 1], [0.131, 0.66], [0.246, 0.19], [0.4, 0]] }
    }
  },
  "variants": {
    "good": { "layers": { "beam": { "texture": "good" } } },
    "miss": { "layers": { "beam": { "texture": "miss" } } }
  }
}
```

- `duration` (optional): finite clip length in seconds (`0 < duration <= 60`). Omit for continuous/unbounded compositions (such as grade badges or hit particle emitters).
- `loop` (default `false`): wraps sampling time modulo `duration`.
- `bpm` (optional): enables beat-addressed time literals like `"1b"` or `"0.5b"` (`60 / bpm * beats`).
- `space` (optional): reference coordinate metadata (`size: [w, h]`, `referenceWidth`, or `referenceSize`).
- `opacity` (optional): global clip opacity track (default `1`).
- `textures` (optional): named relative PNG paths (up to 64). Paths resolve relative to the file that declares them.
- `vertices` / `meshes` (optional): binary little-endian `float32` XY vertex buffer and mesh UV/index slices for `mesh` layers.
- `meta` (optional): host metadata such as `textWhiteMix` (`0`–`1`) or explicit `textColor` for grade summaries.

## Inheritance, Presets & Variants

- **Cross-file `_base`**: RFC 7396 JSON Merge Patch relative to the current file (up to 16 deep, safe relative paths only, no cycles). Objects merge recursively, arrays/scalars replace wholesale, and `null` deletes a key. Export and packing tools automatically traverse `_base` chains and collect referenced textures and vertex buffers.
- **Intra-file `presets` / `extends`**: Define reusable partial layer templates in top-level `presets` and apply `"extends": "<presetName>"` on any layer to avoid copy-pasting shared particle or sprite settings.
- **Context `variants`**: Named RFC 7396 merge patches applied by the host for context variations:
  - `animations.flash.normal`: `perfect`, `good`, `miss`, plus optional `pad` and `pad.<judgment>` overrides for side lanes.
  - `animations.hit.{perfect,good,hold}`: optional `pad` override for side lanes.

Any failure in an animation slot falls back to the built-in default theme for that entire slot.

## Layer Types

`layers` is a named map (1–128 entries) drawn in ascending `order` (default `0`, tie-broken by layer name). Every layer shares optional `order`, `channel`, `blend` (`"alpha"` or `"add"`), `time` (`[start, end]` active window), `pos` (`[xTrack, yTrack]`), `scale` (uniform track or `[scaleX, scaleY]`), `rotate` (clockwise degrees), `opacity`, and `color`.

| Type | Required Fields | Optional Fields |
| --- | --- | --- |
| `group` | `layers` | Hierarchical transform/opacity/color container (up to 8 levels deep) |
| `sprite` | `texture` | `size` (defaults to texture dimensions), `pivot` (default `[0.5, 0.5]`), `scaleWithWidth` |
| `sequence` | `frames` (texture key list) | `fps` (uniform frame rate) or `frame` track, `size`, `pivot`, `scaleWithWidth` |
| `fill` | — | `size` (omitted fills the entire logical viewport), `pivot`, `scaleWithWidth` |
| `mesh` | `texture`, `mesh` | Per-layer `frame` track interpolating vertex frames |
| `particles` | `texture`, `emit` | `shape`, `offset`, `life`, `speed`, `direction`, `rotate3d`, `size`, `sizeOverLife`, `angle`, `spin`, `velocity`, `worldVelocity`, `drag`, `gravity`, `speedLimit`, `tint`, `color`, `alpha` |

## Particles

All particle properties are optional with sensible defaults; omitted physics modules (`velocity`, `drag`, `speedLimit`) incur zero boilerplate and zero simulation cost. Angles (`rotate`, `direction`, `angle`, `spin`) use clockwise degrees. Coordinates use +X right, +Y down.

- **`emit`**: `burst` (one-shot count, `0`–`4096`), `rate` (particles/sec, `0`–`4096`, optionally divided by `per`), `onBeat` / `beatOffset` (periodic beat-triggered bursts), `release` (Hold post-release duration, `0`–`30` s), `prewarm` (pre-populate particles across one max life at `t = 0` without shifting beat/pulse clocks), `scaleWithWidth` (multiply count/rate by note width), `seed`.
- **`shape`**:
  - `{"type": "point"}` (default)
  - `{"type": "box", "size": [w, h]}` (or `[w, h, d]`, optional `scaleWithWidth`, `referenceWidth`, `randomDirection` in `0`–`1` for 3D box emission)
  - `{"type": "ring", "radius": [min, max], "outward": true}` (2D radial annulus)
  - `{"type": "rect", "size": [w, h], "exclude": [[x, y, w, h], ...]}` (2D field with optional clear zones)
- **Motion & Appearance**: `life` (default `1`), `speed` (default `0`), `direction` (default `[0, 360]`), `size` (default `32`), `sizeOverLife` (default `1`), `angle` (default `0`), `spin` (default `0`), `velocity` (`[vx, vy]` or `[vx, vy, vz]`), `worldVelocity`, `drag` (`0`–`1`), `gravity` (downward acceleration in logical px/s²), `speedLimit` (scalar magnitude or `[lx, ly]` axis caps), `tint` (start color or `{"between": [c1, c2]}`), `color` (over-life gradient), `alpha` (over-life opacity).

## Tracks, Colors & Procedural Expressions

Numeric tracks (`AnimationTrack`) support concise semantic forms:

- **Constant**: `1.0`
- **Random range**: `{"range": [0.36, 0.52]}` or `{"min": trackA, "max": trackB}`
- **Tween shorthand**: `{"from": 0, "to": 1, "at": [0.1, 0.36], "ease": "outCubic"}` (`at` defaults to `[0, duration]`)
- **Keyframe curve**: `{"ease": "smooth", "keys": [[0, 0], [0.25, 1, "outBack"], [1, 0]]}` (per-keyframe ease optional; `hermite` uses `[time, value, inSlope, outSlope]`)
- **Ease modes**: `linear` (default), `step`, `smooth`, `inQuad`, `outQuad`, `inOutQuad`, `inCubic`, `outCubic`, `inOutCubic`, `outBack`, `sqrt`, `hermite`
- **Envelope**: `{"fadeIn": 0.16, "fadeOut": 0.2, "peak": 0.8, "base": 0}`
- **Wave**: `{"wave": "sine" | "cosine" | "triangle", "period": "4b", "amp": 0.05, "base": 1, "phase": 0, "clock": "clip" | "local"}`
- **Rhythmic pulse**: `{"pulse": {"every": "2b", "duty": 0.32, "attack": 0.25, "amp": 0.45, "offset": 0, "stagger": 1, "base": 0, "clock": "clip" | "local"}}`
- **Composition**: `{"add": [track1, track2, ...]}` and `{"mul": [track1, track2, ...]}`

Color tracks (`ColorTrack`) accept `#RRGGBB`, `#RRGGBBAA`, `[r, g, b]`, `[r, g, b, a]`, random `{"between": [colorA, colorB]}`, or keyframed gradients `{"ease": "smooth", "stops": [[0, "#FFFCF5"], [0.26, "#85F0FF"], [1, "#38D6FA"]]}`.

## Animation Slots & Constraints

| Slot | Host Context & Constraints |
| --- | --- |
| `animations.flash.{normal,mixer}` | Anchored to judgment center (rotated/mirrored on side lanes); `loop: false`, `0 < duration <= 5`. `normal` resolves `perfect`/`good`/`miss` (+ `pad`) variants. |
| `animations.hit.{perfect,good,hold,mixer}` | Anchored to hit/hold/slider position; `perfect`/`good`/`hold` resolve `pad` variant on side lanes. |
| `animations.grade.{O..F}` | Centered in badge bounds, scaled by `bounds.w / space.referenceSize`. `meta.textColor` or first particle `tint` + `meta.textWhiteMix` drives summary text color. |
| `animations.ending.{ap,fc,failed}` | Full `1920 × 1080` canvas; `loop: false`, `0 < duration <= 15`. On failure, music fades over `failed` duration. |
| `animations.startup` | Full `1920 × 1080` canvas; `loop: true` recommended, `duration <= 60` (or continuous). |
| [Decorations](decorations.md#animations) | State-machine actions sharing unified `frames`/`fps`/`frame`/`opacity`/`blend`. |

## Note States

Note approach, exit, and miss fade are driven by `rdnx-game` while [theme note textures](themes.md) control appearance (`t` in `[0, 1]`):

| State | Rule |
| --- | --- |
| Bottom-lane approach | Fully opaque |
| Side Tap / Hold approach | Opacity `0.2 + 0.8 × sqrt(t)` |
| Side Chain approach | Opacity `sqrt(t)` |
| Tap / Chain exit | Opacity `1 − t` |
| Hold head hit | Switches fill from `notes.hold.pattern.normal` to `holding`; removed on completion |
| Hold miss / break | Keeps active fill and fades linearly to 0 over 0.5 s |

Run `python -m tools.assets.generate --animations-only` to regenerate all default theme animations and `theme.json`.
