# Dynamix (Android) 素材提取 & 附加数据下载

对象：`assets/Dynamix_3.20.01/`（versionName 3.20.01，Unity 2022.3.62f3，IL2CPP，arm64）。

## 目录结构

```
assets/Dynamix_3.20.01/      原始 APK（base + split_config.arm64_v8a + split_UnityDataAssetPack）
assets/Dynamix_3.20.01_extracted/   提取产物（交付内容，见下）
work/dnx320/arm64/           解包后的 arm64 split（保留 libil2cpp.so，供 arm64_dis.py 用）
work/il2cpp/                 Il2CppDumper 输出（dump.cs / DummyDll / script.json）
work/cdn/                    从 CDN 下载的 bundle 与 manifest 缓存（保留，避免重复下载）
tools/extract/               提取与下载脚本
tools/il2cppdumper/          Il2CppDumper
tools/vgmstream/             vgmstream（FSB5 解码）
docs/gameplay.md             玩法 / 判定 / 计分机制
```

产物一览（全部在 `assets/Dynamix_3.20.01_extracted/` 下）：

| 路径 | 内容 | 数量 |
|---|---|---|
| `songs/` | 曲目目录 | 537 |
| | 谱面 JSON | 1806 |
| | 曲绘 PNG | 537 |
| | 完整音频 | 544（含追加难度与 Stardust 特例） |
| | 试听 | 537 |
| | 动态背景（BGA） | 88 套（603 sprite / 313 texture / 126 clip） |
| `images/` | 活动/角色美术、UI | 5395 sprite + 88 texture |
| `bgm/` | BGM 与音效 | 26 |
| `raw/` | APK 原始配置文本 | 4 |
| `logs/` | 历次提取日志 | 3 |
| `builtin_index.json` | APK 内建曲绘/试听索引 | — |
| `bga_report.json` | BGA 分类报告 | — |

APK 解包目录（`work/dnx320/datapack`、`work/dnx320/base`）和原始转储
（`work/dump/datapack`、`work/dump/data`）已清理——它们的有效内容
都由上表覆盖，且可从 `assets/*.apk` 重新解包得到。

## 一、解包 APK 内素材

原始转储只是中间产物，日常用不到。要重新生成，先解包 APK：

```bash
# 三个 split 各自解到 work/dnx320/<name>
for f in assets/Dynamix_3.20.01/*.apk; do
    n=$(basename "$f" .apk)
    mkdir -p "work/dnx320/$n" && unzip -oq "$f" -d "work/dnx320/$n"
done
```

然后：

```bash
uv venv .venv && uv pip install --python .venv/Scripts/python.exe UnityPy Pillow requests

# 图像 + 字体 + 文本（datapack，最大的一块）
.venv/Scripts/python.exe -I tools/extract/extract_assets.py \
    work/dnx320/split_UnityDataAssetPack/assets/bin/Data/datapack.unity3d work/dump/datapack \
    --types Sprite,Texture2D,TextAsset,Font

# 启动场景
.venv/Scripts/python.exe -I tools/extract/extract_assets.py \
    work/dnx320/base/assets/bin/Data/data.unity3d work/dump/data \
    --types Sprite,Texture2D,TextAsset,Font

# 音频（AudioClip 是流式 FSB5，需先从 .resource 切片再用 vgmstream 解码）
.venv/Scripts/python.exe -I tools/extract/extract_audio.py \
    work/dnx320/split_UnityDataAssetPack/assets/bin/Data/datapack.unity3d \
    work/dnx320/split_UnityDataAssetPack/assets/bin/Data work/dump/datapack/AudioClip \
    --vgmstream tools/vgmstream/vgmstream-cli.exe
```

说明：

- `datapack.unity3d` 是 UnityFS bundle，里面还有 5 个 `.resource` 外部资源文件，
  必须与 bundle 放在同一目录（脚本已按此假设）。
- 音频：`AudioClip.m_AudioData` 为空，数据在 `m_Resource`（文件 + offset + size）指向的
  `.resource` 里，每段都是独立 **FSB5** 容器（Vorbis 或 FADPCM）。
  UnityPy 自带的 pyfmodex 解不了这些 FSB，所以脚本手工切片后交给 **vgmstream**，
  再转 OGG（`--format wav` 可保留无损中间格式）。
- `Font Texture`（0×0 的内嵌图集）会被跳过，属预期行为。
- APK 内的音频只有 450 条：**424 个 `_preview_*` 试听** + 26 个 BGM/音效，
  **没有完整曲目**；完整曲目全部走 CDN，见第三节。
- 这个原始转储**不必保留**：曲绘/音频/试听由第三节的 `organize_songs.py` 输出到
  `assets/Dynamix_3.20.01_extracted/songs/`，美术与 UI 由第六节输出到
  `assets/Dynamix_3.20.01_extracted/images/`，BGM 由第四节输出到
  `assets/Dynamix_3.20.01_extracted/bgm/`。第一次跑完后删掉
  `work/dump/datapack`、`work/dump/data` 可省 2 GB。

## 二、下载游戏内附加数据

游戏启动时按下面的链路取热更资源，全部是公开的静态文件，无鉴权：

```
1. server_list
   http://asset.dynamix.c4-cat.com.s3-website-ap-southeast-1.amazonaws.com
     /AssetBundles/server_list032000.json
   -> { "bundle":   { "Android": "https://cdn-al.c4-cat.com/Dynamix/AssetBundles/" },
        "bundleList": { "Android": "https://cdn-al.c4-cat.com/Dynamix/List/releaseAnd032000.json" } }

2. 版本号
   https://cdn-al.c4-cat.com/Dynamix/List/releaseAnd032000.json
   -> { "version": "03200101", "min": "..." }

3. 清单（UnityFS bundle，内含 AssetBundleManifest）
   <bundle_root><version>/<Platform>/<Platform>
   即 https://cdn-al.c4-cat.com/Dynamix/AssetBundles/03200101/Android/Android
   -> 4238 个 bundle 名 + 每个的 hash 与依赖索引

4. 单个资源包
   <bundle_root><version>/<Platform>/<bundle name>
   即 https://cdn-al.c4-cat.com/Dynamix/AssetBundles/03200101/Android/_song_horloge
```

打包规则（来自 `AssetBundleManagerUI.Initialize` 的 IL）：
`SetSourceAssetBundleURL(serverURL + versionCode + "/")` 内部再 `+ GetPlatformName() + "/"`。
Android 的 `GetPlatformName()` 返回 `"Android"`（`AssetBundles.Utility.GetPlatformForAssetBundles`）。

bundle 命名：

| 前缀 | 内容 | 数量 |
|---|---|---|
| `_map_*` | 谱面数据（MonoBehaviour 序列化，无图无音） | 1828 |
| `_song_*` | 歌曲音频（AudioClip） | 544 |
| `_cover_*` | 曲绘（Sprite + 图集纹理） | 543 |
| `_preview_*` | 试听片段 | 480 |
| `_bg_*` / `_background_*` | 背景图 | 253 + 23 |
| `_front_*` | 活动/界面用图 | 142 |
| 其他 | `_char_*` 角色、`_audio_*`、`_avator_*`、UI/字体/着色器等 | 425 |

下载：

```bash
# 全部 4238 个（约数 GB）
.venv/Scripts/python.exe -I tools/extract/download_bundles.py --out work/cdn --jobs 6

# 只取某几类
.venv/Scripts/python.exe -I tools/extract/download_bundles.py --out work/cdn \
    --only _song_ --only _cover_ --jobs 6

# 只解析地址、不下载
.venv/Scripts/python.exe -I tools/extract/download_bundles.py --list
```

下载完成后用同一个 `extract_assets.py` 处理任意 bundle，例如：

```bash
.venv/Scripts/python.exe -I tools/extract/extract_assets.py \
    work/cdn/03200101_Android/_cover_startail work/cdn_assets --types Sprite,Texture2D
```

## 三、按曲目归类（推荐）

`organize_songs.py` 读取游戏内曲目表，把每首歌的曲绘、音频、试听和各难度谱面归到一个
独立文件夹，并自动补齐缺失的 CDN 包。**内建（APK）资源优先，CDN 补缺**，两者输出格式完全一致。

```bash
# 全部 562 首
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --out assets/Dynamix_3.20.01_extracted/songs --jobs 8

# 只处理匹配的曲目（匹配曲名或 song id）
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --song Cosmic --song Horloge

# 先试几首
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --limit 5

# 只保留裁切好的曲绘，不导出原始图集
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --no-textures

# 跳过音频（只要图和谱面，快很多）
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --skip-audio

# 只用 APK 内建资源 / 只用 CDN
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --no-download
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --no-builtin
```

APK 内建部分单独建索引：

```bash
.venv/Scripts/python.exe -I tools/extract/builtin_index.py   # -> assets/Dynamix_3.20.01_extracted/builtin_index.json
```

输出结构（无论来源都一致）：

```
assets/Dynamix_3.20.01_extracted/songs/
└── Cosmic Pulse [_song_CosmicPulse]/
    ├── song.json                     曲名 / 作者 / BPM / 曲风 / 难度表 / 来源
    ├── cover/_ocover_CosmicPulse.png 裁切好的曲绘（1024×576）
    ├── textures/sactx-....png        原始图集（--no-textures 可跳过）
    ├── audio/Cosmic Pulse 155.ogg    完整曲目
    ├── preview/_preview_....ogg      试听片段
    └── maps/
        ├── B__map_CosmicPulse_B.json BASIC  Lv.4
        ├── N__map_CosmicPulse_N.json NORMAL Lv.7
        ├── H__map_CosmicPulse_H.json HARD   Lv.10
        └── M__map_CosmicPulse_M.json MEGA   Lv.14
```

关键实现细节：

- 曲目元数据来自 `_songlist` bundle 的 `SongList.m_list.Songs`，562 条记录，
  每条含 `id` / `Name` / `Author` / `BPM` / `Genre` / `Maps`（含 `id`、`level`、`combo`）。
- **APK 与 CDN 的命名规则不同**，匹配前要归一化：
  `_ocover_Desert Rose` ↔ `_cover_Desert_Rose`、
  `_ocover__p1_80` ↔ `_cover_80`、`_preview_SushiTornado` ↔ `_preview_sushitornado`。
  规则见 `organize_songs.norm()`：去前缀、去 `_pN_` 活动段、去掉所有非字母数字、转小写。
- APK 自带 **490 张曲绘 + 424 个试听**，但**没有完整曲目音频**，完整曲一律走 CDN。
- **CDN 上的 bundle 名是 song id 的小写形式**：`_map_CosmicPulse_H` → `_map_cosmicpulse_h`。
- 谱面 bundle 的 MonoBehaviour 可完整解析 `m_notes`（音符 id/类型/时间/位置/宽度）、
  `m_barPerMin`、`m_timeOffset`、左右区域，导出为可直接读的 JSON。
- 曲目音频的 FSB 有 3 种存放位置，脚本都处理：内嵌 `m_AudioData`、
  `archive:/CAB-xxx/CAB-xxx.resource`（bundle 内部）、外部 `.resource` 文件。
- **完整音轨不一定在 `_song_<id>` 里**，脚本按以下顺序回退：
  `_song_<id>` → 追加难度条目（如 `_song_axis_2`，它带着完整音轨）→
  `_audio_<id>` → `_wavetest_s1c1`（内置曲 Stardust 的音轨放在这个教学关包里）。
  只接受非 `_preview_` 的 clip，避免把 15 秒试听当成完整曲目。
- **读 datapack 的 `resources.resource` 不能用 UnityPy 的 `get_resource_data`**：
  它对该文件的 `get_cab` 返回 None，会退化成读到错误字节。脚本改为按
  `m_Offset` 直接 seek 文件（见 `_read_streamed()`）。
- `song.json` 的 `sources.cover` / `sources.preview` 记录每个资源来自 `builtin:` 还是 `cdn:`。

## 四、BGM 与音效

游戏自身的背景音乐和界面音效（非曲目）在 APK datapack 里，共 26 条，导出为平铺目录：

```bash
.venv/Scripts/python.exe -I tools/extract/extract_bgm.py
```

```
assets/Dynamix_3.20.01_extracted/bgm/
├── index.json                清单（时长、文件名）
├── intro_Loop able.ogg       标题/开场循环  118s
├── Calibration157.ogg        校准          118s
├── 1022_SHOP.ogg             商店          100s
├── result.ogg                结算           82s
├── tutorial6.ogg             教程           71s
├── DNX_noEVENT.ogg           无活动提示      70s
├── _BGM_WaveTestResult*.ogg  Wave Test 结算
└── DNX_*.ogg                 按钮/选择/奖励等短音效
```

这些不是曲目，所以不套 `assets/Dynamix_3.20.01_extracted/songs` 的目录结构，单独平铺存放。`--include-preview`
可以把 424 个曲目试听也一并导出。

另外确认过：CDN 上除歌曲包外没有其它音频，`common` 里的 `D_hits_the_wall`
与 APK 中同名文件是同一个音效（其流式数据在 CDN 上缺失，APK 版是完整的）。

## 五、动态背景（BGA）

**88 首**曲目有真实的动态背景。它**不是图片序列**：`_song_*` 包里带一段小型 Unity
场景（`BGA_<曲名>` 根节点 + 数十到两百多个 GameObject），由 `CMP_BGAnim` /
`CBGA_*` / `DNX_RabiBGAMainController` 等脚本跟随音频和打谱状态驱动。多数渲染器
共用一张 1×1 白贴图 + 自定义材质，所以无法压成静态图。

```bash
.venv/Scripts/python.exe -I tools/extract/extract_bga.py
.venv/Scripts/python.exe -I tools/extract/extract_bga.py --song azuresnowland
.venv/Scripts/python.exe -I tools/extract/extract_bga.py --dry-run
```

输出到对应歌曲目录下：

```
bga/
├── scene.json    GameObject/Transform 层级、渲染器、控制器字段、动画曲线
├── sprites/      场景实际用到的 sprite（按图集精确裁剪）
├── textures/     图集与散图
└── clips/        动画片段曲线（JSON）
```

三个必须处理的技术点：

- **贴图不在歌曲包里**。谱面的 `m_GPBackground` 指向 `m_FileID: 1`，经
  AssetBundleManifest 依赖链解析后落在共享包 `common`。不带上它，sprite 全部
  解析失败，场景结构也就没有意义。
- **SpriteAtlas 的 `m_RenderDataMap` 用 (GUID, 名称哈希) 作 key，不是索引**。
  必须按位置与 `m_PackedSprites` 对齐才能取到正确纹理和源矩形；否则 UnityPy 会
  回退到猜测的 rect，把 1024×1024 的 `Rabi_AzureSnowLandBG` 导出成 32×32 的占位图。
- **不能用 GameObject 数量判断有没有 BGA**。Stardust 的背景只有 4 个对象，
  按数量过滤会漏掉；应按「有 `BGA_*` 命名或背景控制器脚本」判定。

### 无效 BGA（占位场景）

有 3 首包的 `BGA_*` 场景只有一个 SpriteRenderer 指向本曲曲绘、`CMP_BGAnim`
字段全空、无动画无粒子——开发者没做完就搁置了，游戏内表现为静止曲绘，等同于没有
BGA。已识别并移除：

| 曲目 | 场景 |
|---|---|
| Hemisphere | 2 GO / 1 渲染器 / `_ocover_hemisphere` |
| Play A Day | 2 GO / 1 渲染器 / `_ocover_playaday` |
| 夜奏流 | 2 GO / 1 渲染器 / `_ocover__p4_NightRains` |

```bash
.venv/Scripts/python.exe -I tools/extract/classify_bga.py          # 生成 assets/Dynamix_3.20.01_extracted/bga_report.json
.venv/Scripts/python.exe -I tools/extract/classify_bga.py --remove  # 删除占位场景
```

判据是硬条件全部成立：渲染的 sprite 全是曲绘、无 AnimationClip、
无 ParticleSystem（按 bundle 对象类型核对，不靠 GameObject 命名）、控制器字段全空。
带粒子的 Stardust / Moonlight of Sand Castle 不算占位——它们确实会动。

`song.json` 里有 `background` 字段记录场景规模、控制器和素材计数；
被移除的标记为 `{"type": "none"}`。

## 六、图像素材（活动/角色美术 + UI）

只导出值得单独保留的美术资源，剔除已经在别处交付或没有价值的部分：

```bash
.venv/Scripts/python.exe -I tools/extract/extract_images.py \
    --bundle work/dnx320/split_UnityDataAssetPack/assets/bin/Data/datapack.unity3d \
    --out assets/Dynamix_3.20.01_extracted/images
```

输出：

```
assets/Dynamix_3.20.01_extracted/images/
├── sprites/      5395 张（活动/角色美术、UI 组件）
├── textures/     88 张散图（角色背景、法线、粒子贴图等）
└── manifest.json 按体积排序的清单
```

排除项（每项都有 `--keep-*` 开关可恢复）：

| 规则 | 数量 | 原因 |
|---|---|---|
| `_ocover_*` / `_cover_*` | 494 | 曲绘已在 `assets/Dynamix_3.20.01_extracted/songs/*/cover/`，且图上印着曲名与作者名 |
| `_name_*` / `_aname_*` / `_sort_title_*` / `_shop_words_*` / `_title_*` | 552 | 曲名、作者名、商店文案等文字图，不是美术资源 |
| `*_BackGround_*sheet*` / `_bg_*` / `bga_*` | 902 | BGA 分层素材已在 `assets/Dynamix_3.20.01_extracted/songs/*/bga/` |
| `sactx-*` 图集页 | 1255 | 裁剪用中间产物 |
| 小于 48px | 511 | 占位色块、1px 遮罩 |
| `Font Texture` | 3 | 内嵌字体图集，无数据 |

两个实现要点：

- **`path_id` 只在单个序列化文件内唯一**，跨文件会撞车（同一个 id 在一个文件里
  是 `GraphicsSettings`、在另一个里是 `Texture2D`）。图集裁剪必须按
  `(文件名, path_id)` 定位，否则取到错误对象、裁剪静默失败。
- BGA 分层素材的后缀拼写不统一（`spritesheet` / `spriesheet` / `spritsheet`），
  匹配要放宽；但 `*Character_BackGround` 属于角色美术，必须保留 —— 只排除
  background + sheet 的组合形式。

## 七、辅助脚本

- `tools/extract/summarize_songs.py --songs assets/Dynamix_3.20.01_extracted/songs` — 扫描所有 `song.json`，生成
  `index.json`（曲目总表）和 `report.txt`（覆盖率报告：缺曲绘/音频/试听/谱面的曲目）。
- `tools/extract/builtin_index.py` — 为 APK 内建曲绘与试听建索引（`assets/Dynamix_3.20.01_extracted/builtin_index.json`）。
- `tools/extract/inventory.py <bundle>` — 统计对象类型、大小、名字，排查用。
- `tools/extract/extract_bga.py` — 单独重跑动态背景提取（`--song`、`--dry-run`、`--limit`）。
- `tools/extract/extract_bgm.py` — 单独重跑 BGM/音效提取（`--include-preview` 含曲目试听）。
- `tools/extract/classify_bga.py` — 识别占位 BGA 场景，`--remove` 删除。
- `tools/extract/extract_images.py` — 导出活动/角色美术与 UI，自动过滤曲绘、文字、BGA 分层。
- `tools/extract/arm64_dis.py <libil2cpp.so> <script.json> <va> [条数]` — 轻量 ARM64 反汇编，
  会把 `adrp/ldr` 指向的字面量标注成字符串或方法名，用来定位 IL2CPP 里的常量。
  需要先跑 Il2CppDumper 生成 `script.json`。

## 七·五、玩法 / 判定 / 计分

从 IL2CPP 反汇编还原的完整机制说明见 [`docs/gameplay.md`](docs/gameplay.md)。要点：

- 谱面 `m_time` 的单位是**小节**，不是秒；`barPerMin = BPM / 4`。
- 难度实为 5 档（BASIC / NORMAL / HARD / MEGA / GIGA）。判定窗口只分三套，
  **HARD、MEGA、GIGA 共用一套**。
- 判定窗口是 `CMapPlayer` 的静态字段，值以**小节**计，因此实际容错时间
  随 BPM 线性收缩：300 BPM 的 Perfect 窗口只有 31 ms，96 BPM 是 98 ms。
- 计分（三项相加）：
  `score = (Perfect × 920000 + Good × 552000 + 连击峰值 × 80000) / 总音符`。
  全 Perfect + 不断连 = **1,000,000**（标准满分），全 Good + 不断连 = **632,000**。
- 评级门槛是整数百分比：O 需要满分，X > 95%，S > 90%，A > 80%……全部可达。

## 八、重新分析 IL2CPP（可选）

`global-metadata.dat` 在 `base.apk` 里，需要时先解包：

```bash
unzip -oq assets/Dynamix_3.20.01/base.apk 'assets/bin/Data/Managed/Metadata/*' -d work/dnx320/base

tools/il2cppdumper/Il2CppDumper.exe \
    work/dnx320/arm64/lib/arm64-v8a/libil2cpp.so \
    work/dnx320/base/assets/bin/Data/Managed/Metadata/global-metadata.dat \
    work/il2cpp/out
```

注意：Il2CppDumper 会把 `dump.cs`、`DummyDll/`、`script.json` 等写到 **exe 所在目录**，
不是命令行里给的那个输出目录（该参数只影响部分产物），跑完需要手动移动。

## 已知限制

- 素材版权归 C4Cat 所有，仅用于个人研究/学习。
- vgmstream 只输出 WAV，脚本额外调用 `ffmpeg` 转 OGG（需在 PATH 中）。
- 存档类数据（成绩、解锁进度）不在 CDN 上，存于本地 `DNXSAVE_*` 和 `dynamix-server.c4-cat.com`。
