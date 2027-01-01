# 音乐包与单曲格式

[English](../music-packages.md) | 简体中文

内置索引 `res://packages/index.json` 使用 `"formatVersion": 1`，通过 `packages` 数组列出内置曲包清单的完整 `res://` URI（标准构建为空）。各平台均从外部曲包目录加载外部曲包、独立单曲、段位与装扮。所有清单格式均在 [`schemas/v1/`](../../schemas/v1/) 提供 Draft 2020-12 Schema。

## 安装、导入、重排与删除

- **游戏内统一管理**：打开 **设置 → 曲包与主题 → 管理曲包与主题**，分别提供「曲包」、「单曲」与「主题包」三个独立页签：
  - **导入 ZIP**：在「曲包」或「单曲」页签点击底部「导入曲包 / 单曲…」，可一次选择多个 `.zip`。压缩包根目录须为合法 `package.json` 或独立单曲 `song.json`；保留命名空间（`packages`、`themes`、`tutorial`）、非法路径、Schema 错误、内置曲包冲突及低版本降级会在弹窗中报错。导入已安装外部曲包或独立单曲的**同版本或更新版本**时，会弹窗提示覆盖安装可能导致已有回放（Replay）失效，经确认后再执行覆盖。通过校验的包会在后台解压到外部曲包目录并立即加入曲库。
  - **拖拽重排**：按住列表项左侧手柄上下拖拽，即可在各自页签中独立调整曲包顺序或独立单曲顺序（独立单曲排在曲包之后，不与曲包混排）。自定义顺序保存在 `settings.json`（`packageOrder`、`standaloneSongOrder`），实时生效于选曲默认排序、选曲筛选与段位筛选；可随时点击「恢复默认排序」单独重置当前页签顺序。
  - **删除**：点击外部曲包或独立单曲右侧删除按钮并在确认弹窗中确认即可移除。内置曲包不可删除。
- **手动安装**：将目录或 `.zip` 放入外部曲包目录第一层（桌面默认为仓库根目录 `bundles/`，可用 `RDNX_MUSIC_PACKAGES_DIR` 或 `--packages DIR` 覆盖；移动端位于应用数据目录 `music-packages/`）并重启。同名目录优先于 `.zip`。

## 曲包清单（`package.json`）

Schema：[`schemas/v1/package.schema.json`](../../schemas/v1/package.schema.json)。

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
  "name": "示例曲包",
  "author": "示例作者",
  "version": 1,
  "songs": ["example.song"]
}
```

以上六个字段均必填（`formatVersion` 为 `1`）。外部包 `id` 须与目录名或 `.zip` 主名一致且全局唯一；`songs` 中每项对应 `songs/<歌曲 ID>/song.json`。可选字段：`ranks`（段位 ID 数组）与 `decorations`（详见[主页装扮](decorations.md)）。

## 歌曲清单（`song.json`）

Schema：[`schemas/v1/song.schema.json`](../../schemas/v1/song.schema.json)。

```json
{
  "formatVersion": 1,
  "id": "example.song",
  "name": "示例曲目",
  "author": "示例作者",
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

`formatVersion` 须为 `1`，`version` 须为正整数（`>= 1`），`charts` 必须非空。默认排序完全取决于 `package.json` 中 `songs` 数组的声明顺序与用户指定的曲包顺序（独立单曲在曲包之后按各自自定义顺序排列）。媒体路径相对于歌曲目录（封面支持 PNG/JPEG/WebP，时长单位为秒）。

`cover`、`audio`、`preview`、`bpm`、`duration` 与可选 `bga` 各自支持单值（全难度共享）或长度为 1 或 `charts.length` 的数组（按谱面下标取值）。`bga` 条目为 `{file, loop?}` 或 `null`（保留 BGA 分类并显示封面）；`file` 可用 `package:bga/<文件名>` 共享包级视频。单曲装扮可声明于可选 `decorations`。详见 [BGA 视频](bga.md)与[主页装扮](decorations.md)。

## 段位清单（`rank.json`）

Schema：[`schemas/v1/rank.schema.json`](../../schemas/v1/rank.schema.json)。

曲包可在 `package.json` 增加可选 `ranks` 数组，每项对应 `ranks/<段位 ID>/rank.json`（纯段位包仍保留必填 `"songs": []`）。

```json
{
  "formatVersion": 1,
  "id": "example.rank",
  "name": "示例段位",
  "author": "示例作者",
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

| 字段 | 语义 |
| --- | --- |
| `formatVersion` | 必填（`1`），独立于曲包发布版本 |
| `id`、`name` | 必填，`id` 须与段位目录名一致 |
| `cover`、`preview` | 必填；普通相对路径相对于段位目录，`package:<路径>` 相对于所属包根目录 |
| `author`、`level` | 可选元数据（`level >= 0`）；段位顺序遵循 `package.json` 中 `ranks` 数组顺序与用户曲包顺序 |
| `stages` | 必填非空有序 `{packageId, songId, chartId}` 数组（允许重复引用同曲或同谱面） |

加载完所有内置与外部曲包后解析段位引用。缺失依赖的段位仍保留在列表中（禁用开始并标注缺失关卡）；`formatVersion` 不符或 `id` 不一致的段位会被跳过并记录错误。

### 段位奖励

`rank.json` 可声明可选 `rewards`，按各关均分评级解锁装扮（`grade` 省略、`null` 或 `""` 表示任意评级通关，否则为 `F`–`O`）。手动通关时所有达到门槛的奖励一同解锁（Bleed 失败与回放不发放奖励）。奖励 `decorations` 相对于段位目录解析（`ranks/<段位 ID>/decorations/<类别>/<ID>/decoration.json`），解锁记录保存在 `settings.json`（`unlockedDecorations`）。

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

## 谱面 JSON

Schema：[`schemas/v1/chart.schema.json`](../../schemas/v1/chart.schema.json)。

谱面含 `song`、`songId`、`mapId`、`difficulty`（大写；`BASIC` 与 `CASUAL` 归为 Casual）、`level`、`barPerMin`、`timeOffset` 及三组音符数组 `notes`、`notesLeft`、`notesRight`（以及可选的兼容字段 `leftRegion`、`rightRegion` 与元数据 `combo`、`internalName`、`appendedVia`）。

| 字段 | 语义 |
| --- | --- |
| `barPerMin` | 每分钟小节数（四拍谱面通常为 `BPM / 4`） |
| `timeOffset` | 校准小节偏移：`chartBar = audioSec × barPerMin / 60 + timeOffset` |
| `leftRegion` / `rightRegion` | 可选（`0` 隐藏、`1` Mixer、`2` Pad、`3` Auto；省略时默认为 `Auto`）。显式 `Mixer` 仅允许 `Chain`；显式 `Pad` 允许 `Tap`/`Hold`/`Chain`（其中 `Chain` 按中轨 Piano 点按/滑动规则判定）；`Auto` 根据首键自动推断初始形态（无音符则为 `None`），并在谱面中随 `Chain`/`Tap`/`Hold` 平滑切换且跨段保留滑块位置。 |
| `m_id` / `m_subId` | 音符 ID 及同轨尾节点引用（无尾为 `-1`） |
| `m_type` | `0` Tap、`1` Chain、`2` Hold、`3` Sub、`4` Bar |
| `m_time` / `m_position` / `m_width` | 小节时间、连续横向位置与宽度 |

## 独立单曲

独立单曲直接把 `song.json`（含 `"formatVersion": 1`）与媒体放在目录或 `.zip` 根目录。目录/ZIP 名称不必与 `id` 相同，但独立单曲之间 `id` 必须唯一（包内歌曲使用 `<包 ID>/<歌曲 ID>` 曲目键，不与独立单曲冲突）。打包工具详见[归档、曲包与单曲打包](../../tools/assets/README.zh-CN.md#归档曲包与单曲打包)。
