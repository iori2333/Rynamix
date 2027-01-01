# Music Packages & Songs

English | [简体中文](zh-CN/music-packages.md)

The built-in catalog index `res://packages/index.json` uses `"formatVersion": 1` and lists full `res://` URIs to built-in `package.json` manifests (empty in standard builds). All platforms load external packages, standalone songs, ranks, and decorations from their external package directory. Every manifest format has a corresponding Draft 2020-12 schema under [`schemas/v1/`](../schemas/v1/).

## Installation, Import, Reordering & Deletion

- **In-game management**: open **Settings → Packs & themes → Manage packs & themes** with dedicated **Music packs**, **Singles**, and **Themes** tabs:
  - **Import ZIP**: click **Import pack / single…** on the Music packs or Singles tab to select one or more `.zip` archives. Each archive root must contain either a valid `package.json` or standalone `song.json`; reserved namespace IDs (`packages`, `themes`, `tutorial`), invalid paths, schema errors, built-in package conflicts, and older-version downgrades are rejected with an error dialog. Re-importing an existing external package or standalone single with the **same or newer version** opens a confirmation dialog warning that overwriting may invalidate existing replays, and replaces the installed files only after confirmation. Valid archives extract into the external package directory in the background and immediately appear in the library.
  - **Drag to reorder**: drag the handle on the left of any row to reorder music packages or standalone singles independently (standalone singles stay in their own tab and sort after packages). Custom order persists in `settings.json` (`packageOrder`, `standaloneSongOrder`) and applies across song selection, rank selection, and filter menus; click **Reset order** to restore default order for the active tab.
  - **Delete**: click the delete button on any external music package or standalone single and confirm in the dialog. Built-in packages cannot be deleted.
- **Manual installation**: place package directories or `.zip` files directly inside the top level of the external package directory (`bundles/` at repo root on desktop, overridden by `RDNX_MUSIC_PACKAGES_DIR` or `--packages DIR`; app data `music-packages/` on mobile) and restart. Directories take precedence over `.zip` archives with the same name.

## Package Manifest (`package.json`)

Schema: [`schemas/v1/package.schema.json`](../schemas/v1/package.schema.json).

```text
example.music-pack.zip
  package.json
  songs/example.song/song.json
  songs/example.song/maps/example-normal.json
  songs/example.song/audio/example-track.ogg
  songs/example.song/audio/example-preview.ogg
  songs/example.song/example-cover.png
```

```json
{
  "formatVersion": 1,
  "id": "example.music-pack",
  "name": "Example Pack",
  "author": "Example Author",
  "version": 1,
  "songs": ["example.song"]
}
```

All six fields above are required (`formatVersion` must be `1`). An external package's `id` must match its directory name or `.zip` filename stem and be unique across loaded packages. Each entry in `songs` resolves to `songs/<song-id>/song.json`. Optional fields: `ranks` (array of rank IDs) and `decorations` (see [Home Decorations](decorations.md)).

## Song Manifest (`song.json`)

Schema: [`schemas/v1/song.schema.json`](../schemas/v1/song.schema.json).

```json
{
  "formatVersion": 1,
  "id": "example.song",
  "name": "Example Song",
  "author": "Example Artist",
  "version": 1,
  "genre": "Electronic",
  "cover": "example-cover.png",
  "audio": "audio/example-track.ogg",
  "preview": "audio/example-preview.ogg",
  "bpm": 150,
  "duration": 120.0,
  "charts": [
    {"id": "example.song.normal", "file": "maps/example-normal.json", "difficulty": "NORMAL", "level": 6}
  ]
}
```

`formatVersion` must be `1`, `version` must be a positive integer (`>= 1`), and `charts` must be non-empty. Default song order follows the `songs` array order in `package.json` combined with the user's package order (standalone singles follow packages in their own customizable order). Media paths resolve relative to the song directory (covers support PNG, JPEG, and WebP; durations are in seconds).

`cover`, `audio`, `preview`, `bpm`, `duration`, and optional `bga` each accept either a single scalar value (shared across all charts) or an array of length 1 or `charts.length` (indexed per chart). `bga` entries are `{file, loop?}` objects or `null` (retaining BGA category while displaying cover art); `file` may use `package:bga/<filename>` to share a package-level video. Song-level decorations may be declared in optional `decorations`. See [BGA Video](bga.md) and [Home Decorations](decorations.md).

## Rank Course Manifest (`rank.json`)

Schema: [`schemas/v1/rank.schema.json`](../schemas/v1/rank.schema.json).

Packages may declare an optional `ranks` array of unique rank IDs, each resolving to `ranks/<rank-id>/rank.json` (pure rank packs still keep required `"songs": []`).

```json
{
  "formatVersion": 1,
  "id": "example.rank",
  "name": "Example Rank",
  "author": "Example Author",
  "level": 6,
  "cover": "cover.png",
  "preview": "package:preview/shared.ogg",
  "stages": [
    {
      "packageId": "example.base-pack",
      "songId": "example.first-song",
      "chartId": "example.first-song.normal"
    },
    {
      "packageId": "example.music-pack",
      "songId": "example.song",
      "chartId": "example.song.normal"
    }
  ]
}
```

| Field | Semantics |
| --- | --- |
| `formatVersion` | Required (`1`), independent of package release version |
| `id`, `name` | Required; `id` must match the rank directory name |
| `cover`, `preview` | Required; plain relative paths resolve from the rank directory, while `package:<path>` resolves from the package root |
| `author`, `level` | Optional metadata (`level >= 0`); rank order follows the `ranks` array in `package.json` and the user's package order |
| `stages` | Required non-empty ordered array of `{packageId, songId, chartId}` references (repeated songs/charts allowed) |

Rank references resolve after all built-in and external packages load. Ranks with missing dependencies remain visible in the list (with Start disabled and missing stages noted). Ranks with unsupported `formatVersion` or mismatched `id` are skipped with an error log.

### Rank Rewards

`rank.json` may declare optional `rewards` unlocking decorations by average stage grade (`grade` omitted, `null`, or `""` unlocks on any clear; otherwise any valid grade `F`–`O`). All thresholds up to the achieved grade unlock together on manual clear (Bleed failure and replays do not grant rewards). Reward `decorations` resolve relative to the rank directory (`ranks/<rank-id>/decorations/<slot>/<id>/decoration.json`). Unlocked IDs persist in `settings.json` (`unlockedDecorations`).

```json
{
  "rewards": [
    {"grade": null, "decorations": {"titles": ["example-title-1"]}},
    {"grade": "A", "decorations": {"titles": ["example-title-2"]}},
    {"grade": "S", "decorations": {"titles": ["example-title-3"]}},
    {"grade": "X", "decorations": {"titles": ["example-title-4"]}}
  ]
}
```

## Chart JSON

Schema: [`schemas/v1/chart.schema.json`](../schemas/v1/chart.schema.json).

Charts contain `song`, `songId`, `mapId`, `difficulty` (uppercase; `BASIC` and `CASUAL` share the Casual difficulty), `level`, `barPerMin`, `timeOffset`, and three note arrays `notes`, `notesLeft`, `notesRight` (plus optional legacy `leftRegion`, `rightRegion`, `combo`, `internalName`, `appendedVia`).

| Field | Semantics |
| --- | --- |
| `barPerMin` | Bars per minute (typically `BPM / 4`) |
| `timeOffset` | Calibrated bar offset: `chartBar = audioSec × barPerMin / 60 + timeOffset` |
| `leftRegion` / `rightRegion` | Optional (`0` None, `1` Mixer, `2` Pad, `3` Auto; omitted defaults to `Auto`). Explicit `Mixer` only accepts `Chain`; explicit `Pad` accepts `Tap`/`Hold`/`Chain` (`Chain` judged with Piano press/slide rules); `Auto` infers the initial mode from the first note (`None` if empty) and smoothly switches between `Mixer` (`Chain`) and `Pad` (`Tap`/`Hold`) mid-chart while preserving slider position. |
| `m_id` / `m_subId` | Note ID and linked tail note ID in the same lane (`-1` if none) |
| `m_type` | `0` Tap, `1` Chain, `2` Hold, `3` Sub, `4` Bar |
| `m_time` / `m_position` / `m_width` | Timestamp in bars, continuous lateral position, and width |

## Standalone Songs

A standalone song places `song.json` (with `"formatVersion": 1`) and its media directly at the root of a directory or `.zip` archive. Directory/ZIP names may differ from `id`, but standalone song IDs must be unique among standalone songs (packaged songs use `<package-id>/<song-id>` keys so they never collide with standalone songs). See [Packing Archives, Packages & Standalone Songs](../tools/assets/README.md#packing-archives-packages--standalone-songs).
