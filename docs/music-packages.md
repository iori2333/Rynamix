# 音乐包与单曲格式

内置索引 `res://packages/index.json` 使用版本 3，通过 `packages` 数组列出内置曲包清单的完整资源 URI。外部曲包使用相同的歌曲格式，可单独安装。

## 安装与加载

将目录或 ZIP 放入外部曲包目录的第一层，重启游戏后使用选曲页的“外部”或包名筛选。桌面默认扫描仓库的 `bundles/` 或构建配置指定的 `RDNX_MUSIC_PACKAGES_DIR`。可用 `--packages DIR` 覆盖本次扫描路径。移动端使用应用数据目录中的 `music-packages/`。 [各平台的应用数据目录](development.md#本地数据)

同名目录优先于 ZIP。若包是 ZIP，`package.json` 或独立单曲的 `song.json` 放在归档根目录。歌曲和媒体使用包内的大小写敏感路径及 `/` 分隔符。

## 曲包清单

以下曲包和歌曲均为虚构示例。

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
  "id": "example.music-pack",
  "name": "示例曲包",
  "author": "示例作者",
  "version": "1.0.0",
  "songs": ["example.song"]
}
```

五个字段均为必填。外部包的 `id` 与目录名或 ZIP 去掉最后一个 `.zip` 后的文件名一致，且已加载的包不得使用相同 ID。每个 `songs` 条目对应该包下的 `songs/<歌曲 ID>/song.json`。包级装扮可通过可选的 `decorations` 声明。 [装扮格式](decorations.md)

## 歌曲清单

```json
{
  "id": "example.song",
  "name": "示例曲目",
  "author": "示例作者",
  "genre": "Electronic",
  "defaultOrder": 10,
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

`defaultOrder` 可省略，排序时使用默认的最大值，同值按歌曲 ID、包 ID 排序。曲名、作者和时长排序初次选择时采用升序，时长取第一张谱面对应的完整音频时长。

媒体路径相对于歌曲目录。封面支持 PNG、JPEG 和 WebP。时长以秒计。字段 `cover`、`audio`、`preview`、`bpm`、`duration` 和可选的 `bga` 各自支持单值或数组。单值与单元素数组由全难度共享，多元素数组须与 `charts` 等长，按相同下标选择。不同难度使用不同时长的音轨时，`audio` 和 `duration` 均可按谱面顺序提供。

`bga` 使用视频路径。空字符串保留 BGA 分类但使用封面，共享背景可通过 `package:bga/<文件名>` 引用包根目录的文件。单曲装扮可使用可选的 `decorations` 字段。 [视频规则](bga.md) · [装扮格式](decorations.md)

## 谱面 JSON

谱面含歌曲与谱面标识 `song`、`songId`、`mapId`，难度 `difficulty`、`level`，时间 `barPerMin`、`timeOffset`，侧轨类型 `leftRegion`、`rightRegion`，以及三组 `notes`、`notesLeft`、`notesRight`。难度名使用大写，如 `NORMAL` 或 `MEGA`。`BASIC` 与 `CASUAL` 表示 Casual 并归入同一个难度。

| 字段 | 语义 |
| --- | --- |
| `barPerMin` | 每分钟小节数，四拍谱面通常为 BPM ÷ 4 |
| `timeOffset` | 该谱面校准后的小节偏移，谱面时间 = 音频秒数 × barPerMin ÷ 60 + timeOffset |
| `leftRegion` / `rightRegion` | 0 隐藏、1 Mixer、2 Pad |
| `m_id` / `m_subId` | 音符 ID、同组列表内的尾节点引用，无尾时为 -1 |
| `m_type` | 0 Tap、1 Chain、2 Hold、3 Sub、4 Bar |
| `m_time` / `m_position` / `m_width` | 小节时间、连续横向位置和宽度 |

不同难度可以声明各自的 `timeOffset`。游玩和离线 BGA 渲染都使用谱面中的值。

## 独立单曲

独立单曲用同样的歌曲清单，直接把 `song.json` 和媒体放在目录或 ZIP 根目录即可。独立单曲的文件名可与歌曲 ID 不同，单曲之间的歌曲 ID 必须唯一。包内歌曲使用 `<包 ID>/<歌曲 ID>` 作为曲目键，因此可与独立单曲使用相同的原始歌曲 ID。独立单曲可在“全部”“外部”或“单曲”中查看。

需要从本地资源创建 ZIP 时可使用打包工具。 [曲包与单曲打包](../tools/assets/README.md)
