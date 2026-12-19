# Home Decorations

English | [简体中文](zh-CN/decorations.md)

Open Decorations from the top-right of Song or Rank selection to equip a character, background, foreground, and title. Selections save immediately. Characters can be dragged with inertia and bounce inside their play bounds on both the preview and selection screens, carrying attached decorations with them.

## Declaring Decorations

Declare package-level decorations in `package.json`, song-level decorations in `song.json`, or rank rewards in `rank.json`:

```json
{
  "decorations": {
    "characters": ["example-character"],
    "backgrounds": ["example-background"],
    "foregrounds": ["example-foreground"],
    "titles": ["example-title"]
  }
}
```

IDs match `^[a-z0-9_-]+$`. Each ID resolves to `decorations/<slot>/<id>/decoration.json` beside the declaring manifest (schema: [`schemas/v1/decoration.schema.json`](../schemas/v1/decoration.schema.json)). `id` is required and must match the directory name; optional `name` defaults to `id`. All image paths are safe relative POSIX paths.

A minimal static decoration needs only `{"id": "example-background", "image": "example-background.png"}`. Optional `preview` sets the catalog thumbnail; `images` lists fallback images. Characters may specify `titlePosition` and `backgroundPosition` anchors (`[x, y, z]` relative to character origin, +X right, +Y down; foreground mirrors background depth). `spriteTransforms` maps image paths to affine quads `[x, y, ux, uy, vx, vy]`.

## Animations

```json
{
  "id": "example-character",
  "name": "Example Character",
  "preview": "example-thumbnail.png",
  "start": "idle",
  "actions": {
    "idle": {
      "images": ["example-idle-1.png", "example-idle-2.png"],
      "duration": 0.5,
      "tracks": {
        "frame": {"interpolation": "step", "keys": [[0, 0], [0.25, 1]]}
      },
      "loop": true,
      "edge": "hit-wall"
    },
    "hit-wall": {
      "images": ["example-hit-wall.png"],
      "duration": 0.2,
      "tracks": {"frame": 0},
      "next": "idle"
    }
  }
}
```

`frame` is an [animation track](animations.md) of 0-based integer indices into `images` (constant or `step` keyframes). Optional `start` names the initial action (or candidate list). Character playback speed scales with the currently selected song's BPM. Multi-part characters can declare back-to-front `layers`, each with its own static `image` or `actions`.

`edge`, `move`, `stop`, and `next` define transitions on wall collision, drag start, drag stop, and action completion — either as target action name(s) or `{"to": "idle", "at": 1}`.

| Field | Purpose |
| --- | --- |
| `clips` | Reusable named sprite clips (`name`, `images`, `duration`, `tracks.frame`, optional `loop`) |
| `clip`, `loop`, `speed` | Action reference to a named clip, loop toggle, and playback speed (negative reverses playback) |
| `transitions` | Ordered state or layer transitions (`to`, `at`, `when`, `blend`, `self`) |
| `when` | Conditions that must all hold: `["Collision", true]`, `["Moving", false]`, or `["Ran", "==", 2]` (`==`, `!=`, `>`, `<`) |
| `blend`, `self` | Transition blend `[duration, "seconds" | "cycles"]`; `self: false` prevents self-transitions |
| `random`, `after` | Random integer parameter ranges on entry, or post-cycle transition/trigger (`cycles`, `trigger`) |
| `additive`, `weight` | Per-layer additive blending and weight (`0`–`1`) |

## Character Effects

Characters may declare Bleed gameplay health modifiers as integer percentages relative to base values (omitted fields default to `0`; `max` must be `>= -99`):

```json
{
  "health": { "max": 25, "perfect": 20, "good": -150, "miss": -10 }
}
```

In this example, `miss: -10` reduces Miss damage to 90% of base damage, and `good: -150` turns Good recovery into half its magnitude of health loss. Modifiers apply when both **Bleed** and **Character** are enabled (see [Gameplay Options](gameplay.md#gameplay-options)).
