# 音乐包与单曲格式

内置索引 `res://packages/index.json` 使用 `formatVersion` 1，通过 `packages` 数组列出内置曲包清单的完整资源 URI。标准构建的索引为空。各平台均从外部目录加载曲包，歌曲和段位可以一起打包。

## 安装与加载

将目录或 ZIP 放入外部曲包目录的第一层，重启游戏后使用选曲页的“外部”或包名筛选。桌面默认扫描仓库的 `bundles/` 或构建配置指定的 `RDNX_MUSIC_PACKAGES_DIR`。可用 `--packages DIR` 覆盖本次扫描路径。移动端使用应用数据目录中的 `music-packages/`。 [各平台的应用数据目录](development.md#本地数据)

同名目录优先于 ZIP。若包是 ZIP，`package.json` 或独立单曲的 `song.json` 放在归档根目录。歌曲和媒体使用包内的大小写敏感路径及 `/` 分隔符。

游戏内也可直接导入曲包和独立单曲：选曲或段位页的筛选下拉菜单顶部有“导入曲包 / 单曲…”入口，可通过系统文件选择器一次选择多个 `.zip` 压缩包。压缩包根目录必须是合法曲包（`package.json`）或独立单曲（`song.json`），曲包 ID 不得使用保留目录名（如 `packages`、`themes`、`tutorial`）或非法路径字符，压缩包类型不符、清单无效或与已安装曲包/单曲冲突时会在弹窗中报告原因。通过校验的压缩包会在后台解压到外部曲包目录下以曲包 ID（独立单曲为歌曲 ID）命名的文件夹，并立即加入曲库。

游戏内也支持删除外部内容：在选曲或段位页的筛选下拉菜单中**长按**外部曲包可删除该曲包；在选曲列表中**长按**独立单曲可删除该单曲。删除确认后会从设备移除对应文件并立即刷新曲库。内建曲包不可删除。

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
  "formatVersion": 1,
  "id": "example.music-pack",
  "name": "示例曲包",
  "author": "示例作者",
  "version": "1.0.0",
  "songs": ["example.song"]
}
```

六个字段均为必填（`formatVersion` 为 1）。外部包的 `id` 与目录名或 ZIP 去掉最后一个 `.zip` 后的文件名一致，且已加载的包不得使用相同 ID。每个 `songs` 条目对应该包下的 `songs/<歌曲 ID>/song.json`。包级装扮可通过可选的 `decorations` 声明。 [装扮格式](decorations.md)

## 歌曲清单

```json
{
  "formatVersion": 1,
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

`charts` 必须是非空数组，每项对应一张谱面。`defaultOrder` 可省略，排序时使用默认的最大值，同值按歌曲 ID、包 ID 排序。曲名、作者和时长排序初次选择时采用升序，时长取第一张谱面对应的完整音频时长。

媒体路径相对于歌曲目录。封面支持 PNG、JPEG 和 WebP。时长以秒计。字段 `cover`、`audio`、`preview`、`bpm`、`duration` 和可选的 `bga` 各自支持单值或数组。单值与单元素数组由全难度共享，多元素数组须与 `charts` 等长，按相同下标选择。不同难度使用不同时长的音轨时，`audio` 和 `duration` 均可按谱面顺序提供。

`bga` 使用含有 `file` 和可选 `loop` 的对象。`null` 保留 BGA 分类并显示封面。`file` 可通过 `package:bga/<文件名>` 引用包根目录的共享文件。单曲装扮可使用可选的 `decorations` 字段。 [视频规则](bga.md) · [装扮格式](decorations.md)

## 段位清单

曲包可在 `package.json` 增加可选的 `ranks` 字符串数组，成员为包内唯一的段位 ID。每个 ID 对应 `ranks/<段位 ID>/rank.json`，目录名与清单的 `id` 完全一致。段位键为 `<包 ID>/<段位 ID>`，在段位集合中解析。段位与歌曲可以在同一个包内并存。纯段位包保留必填的 `"songs": []`。例如 Wave Test 包可以在 `ranks` 声明 `_wavetest_s1c1` 至 `_wavetest_s1c12`，每个 ID 使用独立目录。

```text
example.music-pack.zip
  package.json
  preview/shared.ogg
  ranks/example.rank/rank.json
  ranks/example.rank/cover.png
```

在这个示例的 `package.json` 中加入 `"ranks": ["example.rank"]`。

```json
{
  "formatVersion": 1,
  "id": "example.rank",
  "name": "示例段位",
  "author": "示例作者",
  "defaultOrder": 10,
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
| `formatVersion` | 必填。段位清单格式版本，独立于曲包发布版本 |
| `id`、`name` | 必填。段位标识与显示名称 |
| `cover`、`preview` | 必填。单个资源路径，分别用于选段封面和试听。普通路径相对于段位目录，`package:<路径>` 相对于段位所属包的根目录，可供同包段位共享 |
| `author` | 可选。段位编排作者 |
| `defaultOrder` | 可选。包内默认顺序，省略时排在最后，同值按段位 ID 决定顺序 |
| `level` | 可选。段位显示等级，由内容作者指定 |
| `stages` | 必填。非空的有序关卡数组，允许重复引用同一首歌或同一张谱面 |

每关的 `packageId` 和 `songId` 引用已安装包中的歌曲，同包引用也写完整包 ID。`chartId` 对应目标 `song.json` 中一项 `charts[].id`，用于选中具体谱面。每关的谱面、完整音频、背景和时序均沿用目标歌曲的资源与既有难度选择逻辑。段位自有媒体只有用于展示的封面和试听。

加载完当前可用的内置包与外部包后，再按 ID 解析段位引用。缺少包、歌曲或指定谱面时，保留段位的展示信息并标为不可开始，同时指出缺失的关卡及引用。段位顺序和关卡顺序独立，游玩依照 `stages` 的数组顺序。

加载器只接受 `formatVersion` 为 1 的段位。版本不符或段位 ID 与清单不一致时，加载器跳过该段位并记录错误。

### 段位奖励

`rank.json` 可声明按评级发放的装扮奖励。评级门槛包含该评级，使用段位内各关均分评定。所有达到门槛的奖励都会获得，重复通关会保留此前获得的奖励。`grade` 省略、为 `null` 或空字符串时，表示任意评级通关即可获得。Bleed 失败会直接跳过奖励处理。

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

奖励中的 `decorations` 复用装扮声明格式，路径从当前段位目录解析。例如第一项位于 `ranks/<段位 ID>/decorations/titles/example-title-1/decoration.json`，图片相对于装扮定义。包级和歌曲级装扮声明沿用原有解析方式。

Wave Test 的 12 个段位各有四档称号，通关、A、S、X 分别对应素材后缀 1、2、3、4。达到 X、Y 或 O 时获得四档称号。手动通关后奖励加入装扮列表，回放和失败结果不会发放奖励。获得记录保存在设置的 `unlockedDecorations` 中，启动时也会根据已有段位最高成绩补发，移除回放记录后仍保留已获得称号。

## 谱面 JSON

谱面含歌曲与谱面标识 `song`、`songId`、`mapId`，难度 `difficulty`、`level`，时间 `barPerMin`、`timeOffset`，侧轨类型 `leftRegion`、`rightRegion`，以及三组音符数组 `notes`、`notesLeft`、`notesRight`。没有音符的轨道使用 `[]`。难度名使用大写，如 `NORMAL` 或 `MEGA`。`BASIC` 与 `CASUAL` 表示 Casual 并归入同一个难度。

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

需要从本地资源创建 ZIP 时可使用打包工具。 [资源与曲包打包](../tools/assets/README.md#曲包与单曲打包)
