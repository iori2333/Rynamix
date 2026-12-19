# BGA Video

English | [简体中文](zh-CN/bga.md)

Songs can display background video during gameplay synchronized to song audio time, cropped with aspect-fill to 16:9. When Background is set to Video and the selected chart has no playable video, the cover image is shown instead. Windows, Android, and HarmonyOS use their native platform hardware decoders; silent HEVC Main 10 MP4 is recommended, and resolution/container details do not need to be declared in `song.json`.

## Referencing Video in `song.json`

Specify `file` inside `song.json`'s `bga` object (schema: [`schemas/v1/song.schema.json`](../schemas/v1/song.schema.json)). Plain relative paths resolve from the song directory; `package:bga/<filename>` resolves from the package root so multiple songs can share one video file with independent loop points.

```json
{
  "bga": {
    "file": "package:bga/example.mp4",
    "loop": { "start": 12.5, "end": 36.5 }
  }
}
```

A single object or 1-element array applies to all difficulties; a multi-element array must match `charts.length` by index. Example with cover-only, play-once, and looped video across three charts:

```json
{
  "bga": [
    null,
    { "file": "bga/background.webm" },
    { "file": "bga/background.webm", "loop": { "start": 2, "end": 10 } }
  ]
}
```

Omitting `bga` excludes the song from the BGA filter category. Setting `"bga": null` (or `null` for an individual difficulty) keeps the song in the BGA category while displaying cover art. See [Song Manifest](music-packages.md#song-manifest-songjson).

## Loop Intervals

`loop` is optional; when omitted, the video plays once and holds its final frame. When present, `start` and `end` are numeric timestamps in seconds satisfying `0 <= start < end` within the video duration. Playback runs from `0` to `end`, then loops `[start, end)`. Pause holds the current frame, Retry restarts from `0`, and live ending presentations freeze the frame. Place a keyframe at `start` when encoding for seamless looping.
