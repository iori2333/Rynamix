# 音乐包与歌曲定义

运行时目录：

```text
assets/v1/
  packages/
    index.json
    dynamix.wave-test/
    dynamix.extra/
    dynamix/
      package.json
      songs/
        _song_setfree/
          song.json
          maps/
          audio/
          cover/
          preview/
bundles/
  dynamix.package-013.zip
  dynamix.event-bundle-010.zip
  dynamix.event-unbundled.zip
  my.single.zip
```

`packages/index.json` 是启动入口，只引用三个内置包：`dynamix`（48 首）、`dynamix.wave-test`（11 首）、`dynamix.extra`（3 首）。
其他音乐包独立保存在各自目录中，打包工具按需读取对应清单。
包 ID 使用稳定标识，包名独立用于显示；`dynamix.event-unbundled` 的显示名为 `EventBundle #Next`。

## package.json

包定义包含五个必填字段，`songs` 只包含歌曲 ID。包级装扮可以通过可选的 `decorations` 节声明。 [主页面装扮数据格式](decorations.md)

```json
{
  "id": "my.music-pack",
  "name": "My Music Pack",
  "author": "Author",
  "version": "1.0.0",
  "songs": [
    "my.song"
  ]
}
```

已提取的 Dynamix 音乐包作者统一为 `Dynamix`。
每首歌存放在 `songs/<歌曲ID>/`，完整定义位于该目录的 `song.json`。

## song.json

歌曲定义包括 `id`、`name`、`author`、`genre`、`defaultOrder`、`charts`，以及 `cover`、`audio`、`preview`、`bpm`、`duration`。
`cover` 可引用 PNG、JPEG 和 WebP 文件。
媒体路径相对于歌曲目录；`charts` 中每项保留 `file`、`id`、`difficulty` 和 `level`。

五个媒体字段可以分别使用单值或数组。单值及单元素数组由全部谱面共用；多个值必须与 `charts` 等长，按下标对应。
运行时将它们归一化到每张谱面的 `ChartMedia`，封面、试听、BPM、时长和游玩音频随所选难度切换。
时长排序使用第一张谱面的时长。

可选 `bga` 指向动画 JSON，遵循单值/按难度数组规则。选曲第一组的 BGA 分类仅检查字段是否存在；`bga: ""` 表示拥有尚未接入的动态背景，仍以封面绘制。静态占位背景在外部整理时移除该字段。

`defaultOrder` 可省略，省略时按极大值排序；相同值比较歌曲 ID，跨包同歌曲 ID 时再比较包 ID。已整理的原版曲目使用 `defaultOrder = 549 - 原版 SongList.Index`，在完整曲库范围统一反转。包内 ID 列表按此值升序保存，选曲页的“默认”排序首次使用降序，保持原先显示顺序。曲名、作者和时长首次使用升序；重复选择同一方式会反转。

`sourcePackage` 不写入歌曲定义；离线分类依据保存在工具的 `package_catalog.json` 中。

歌曲附带的主页面人物、背景、前景装饰和称号使用可选的 `decorations` 节，格式见 [主页面装扮数据格式](decorations.md)。

## 外部单曲

`bundles/` 同时接受独立单曲目录和 ZIP。单曲根目录包含 `song.json`，谱面、封面、音频和试听路径相对于该根目录：

```text
my.single.zip
  song.json
  maps/chart.json
  audio/song.ogg
  cover/cover.png
```

单曲不需要 `package.json`，ZIP 文件名可独立于歌曲 ID。它使用原始歌曲 ID 作为选择与保存标识，不添加音乐包前缀，也不会出现在音乐包列表中。
单曲只参与“全部”“外部”和第一组新增的“单曲”分类；“内建”及各音乐包分类不包含它。
包内歌曲仍使用 `<package-id>/<song-id>`，因此可以与单曲使用相同的原始歌曲 ID；独立单曲之间的 ID 必须唯一。
目录优先于同名 ZIP 的规则对单曲同样生效。加载时直接挂载 ZIP，只读取元数据，播放时再读取对应资源。

从已有歌曲目录生成独立单曲 ZIP：

```powershell
python tools/assets/song_pack.py --source assets/v1/packages/dynamix.extra/songs/_song_playaday --output bundles/playaday.zip
```

工具只收集 `song.json` 引用的谱面及媒体，保留原始歌曲 ID。音乐包打包工具扫描混合目录时仅处理音乐包。

Set Free 的 `CMapNoteAsset.m_audio` 引用对应：

| 难度 | 音源 | 时长 |
| --- | --- | --- |
| Basic | pt1 | 108.192 秒 |
| Normal | pt2 | 111.792 秒 |
| Hard | pt3 | 109.488 秒 |

该歌曲的 `audio` 和 `duration` 使用数组，其余媒体字段使用通用单值。
提取索引中的谱面顺序为 Basic、Hard、Normal，因此数组也采用此顺序。

## 外部音乐包

桌面开发环境默认扫描根目录 `bundles/`，CMake 的 `RDNX_MUSIC_PACKAGES_DIR` 可指定其他路径，桌面相对路径以可执行文件目录为基准。Android 默认使用 SDL 用户目录中的 `music-packages`。`--packages DIR` 可指定本次启动使用的目录。
每个包以 `<package-id>.zip` 分发，或以 `<package-id>/` 目录提供，根目录包含 `package.json` 和 `songs/`。包 ID 与目录名或 ZIP 文件名去掉最后一个 `.zip` 后一致。
同名目录优先于 ZIP，只挂载选中的源，目录中缺失的文件不会从 ZIP 补读。`.zip` 结尾的目录保留完整名称作为 ID，例如 `example.zip/` 的 ID 是 `example.zip`，对应的归档是 `example.zip.zip`。
外部包使用 `res://<package-id>/` 命名空间，歌曲唯一键为 `<package-id>/<song-id>`。

选曲筛选分三组：综合选项“全部 / 内建 / 外部 / 单曲”、内建音乐包、外部音乐包。组间留出间隔，菜单可滚动。退出时保存筛选范围、包 ID、歌曲唯一键和难度 ID，启动时恢复。

```sh
python tools/assets/music_pack.py --package dynamix.package-013 --id dynamix.package-013 --name "Kplecraft Collection" --author Dynamix --output build/music-packages/dynamix.package-013.zip
build/bin/rdnx --packages build/music-packages
```

内置资源包默认包含上述三个内置音乐包和公共素材：

```sh
cmake -S . -B build -DRDNX_PACK_SONGS= "-DRDNX_BUILTIN_PACKAGES=dynamix;dynamix.wave-test;dynamix.extra"
cmake --build build --target pack-assets
```

## 分类来源

离线目录依据原始歌曲元数据和 Wiki 的曲目收录列表核对：
[曲包](https://w.atwiki.jp/dynamix2ch/pages/36.html)、
[活动包](https://w.atwiki.jp/dynamix2ch/pages/486.html)、
[Rank / Share](https://w.atwiki.jp/dynamix2ch/pages/25.html)、
[Wave Test 与特别活动](https://w.atwiki.jp/dynamix2ch/pages/37.html)。
ROG 的原始 Index 为 121，位于 Event Bundle #10 的 120 和 122 之间，本项目据此归档到 `dynamix.event-bundle-010`，不放入内置 `dynamix` 包。

所有运行时 JSON 使用 2 空格缩进。`prepare.py` 复制原素材后完成分类、ID 目录生成和格式化；原 `assets/songs` 保留原位。

外部目录打包为 ZIP：

```sh
python tools/assets/zip_bundles.py
```

原目录移至 `work/bundles-before-zip-*` 留作备份，`bundles/` 保留 ZIP 文件并由 Git 忽略。`prepare.py` 将内建素材写入 `assets/v1`，其他包写入 `bundles/` 的独立目录，之后可用上述命令生成归档。

运行时直接挂载 ZIP，启动阶段读取归档索引、包清单和歌曲定义，不整体解压或将所有 ZIP 载入内存。OGG、PNG 在 ZIP 内直接存储；播放所选音频时的解码内存独立于归档挂载。
