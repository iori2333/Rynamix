# Dynamix (Android) 素材提取 & 附加数据下载

对象：`assets/Dynamix_3.20.01/`（versionName 3.20.01，Unity 2022.3.62f3，IL2CPP，arm64）。

## 目录结构

```
CMakeLists.txt              根构建入口
packages/.clang-format      LLVM 默认 C/C++ 格式
packages/                   rdnx 入口、rdnx-app 游戏实现、rdnx-platform 平台适配与测试
third_party/CMakeLists.txt   第三方依赖汇总
assets/                     原始与提取素材，保留原位
assets/v1/                  内建运行资源：images、audio、fonts、data、packages
bundles/                    外部音乐包与独立单曲 ZIP，启动时扫描，Git 忽略
assets/Dynamix_3.20.01/      原始 APK
build/bin/                  应用和测试可执行文件
work/dnx320/                原始包解包内容
work/il2cpp/                Il2CppDumper 输出与反编译数据
work/cdn/                   CDN bundle 与 manifest 缓存
tools/extract/              素材和谱面提取脚本
tools/audio/                原创打击音效生成脚本
docs/                       玩法、布局与开发说明
```

产物一览（全部在 `assets/` 下）：

| 路径 | 内容 | 数量 |
|---|---|---|
| `songs/` | 曲目目录 | 537 |
| | 谱面 JSON | 1806 |
| | 曲绘 PNG | 537 |
| | 完整音频 | 544（含追加难度与 Stardust 特例） |
| | 试听 | 537 |
| | 动态背景（BGA） | 88 套（603 sprite / 313 texture / 126 clip） |
| `images/` | 活动/角色美术、UI | 5395 sprite + 88 texture |
| `bgm/` | BGM 与原版音效 | 26 |
| `fonts/`、`hud/`、`endings/`、`audio/` | 界面字体、光效、结束动画与原创打击音 | — |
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
  `assets/songs/`，美术与 UI 由第六节输出到
  `assets/images/`，BGM 由第四节输出到
  `assets/bgm/`。第一次跑完后删掉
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
.venv/Scripts/python.exe -I tools/extract/organize_songs.py --out assets/songs --jobs 8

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
.venv/Scripts/python.exe -I tools/extract/builtin_index.py   # -> assets/builtin_index.json
```

输出结构（无论来源都一致）：

```
assets/songs/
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
assets/bgm/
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

这些不是曲目，所以不套 `assets/songs` 的目录结构，单独平铺存放。`--include-preview`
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
.venv/Scripts/python.exe -I tools/extract/classify_bga.py          # 生成 assets/bga_report.json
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
    --out assets/images
```

输出：

```
assets/images/
├── sprites/      5395 张（活动/角色美术、UI 组件）
├── textures/     88 张散图（角色背景、法线、粒子贴图等）
└── manifest.json 按体积排序的清单
```

排除项（每项都有 `--keep-*` 开关可恢复）：

| 规则 | 数量 | 原因 |
|---|---|---|
| `_ocover_*` / `_cover_*` | 494 | 曲绘已在 `assets/songs/*/cover/`，且图上印着曲名与作者名 |
| `_name_*` / `_aname_*` / `_sort_title_*` / `_shop_words_*` / `_title_*` | 552 | 曲名、作者名、商店文案等文字图，不是美术资源 |
| `*_BackGround_*sheet*` / `_bg_*` / `bga_*` | 902 | BGA 分层素材已在 `assets/songs/*/bga/` |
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

- `tools/extract/summarize_songs.py --songs assets/songs` — 扫描所有 `song.json`，生成
  `index.json`（曲目总表）和 `report.txt`（覆盖率报告：缺曲绘/音频/试听/谱面的曲目）。
- `tools/extract/builtin_index.py` — 为 APK 内建曲绘与试听建索引（`assets/builtin_index.json`）。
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

## 九、谱面预览器

```powershell
.venv/Scripts/python.exe tools/extract/extract_calibration.py
.venv/Scripts/python.exe tools/extract/extract_side_cue.py
.venv/Scripts/python.exe tools/audio/create_hitsound.py
.venv/Scripts/python.exe tools/extract/build_library.py
.venv/Scripts/python.exe tools/assets/prepare.py
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DPython3_EXECUTABLE="$PWD/.venv/Scripts/python.exe"
cmake --build build -j 8
build/bin/rdnx.exe
```

鼠标或触摸可选择曲目、难度和开始预览；触摸拖动曲目列表滚动。
搜索框旁的排序菜单提供“默认 / 曲名 / 作者 / 时长”；默认采用原版 SongList 的 Index 顺序。首次选择一种排序按正序排列，再次选择同项切换反序，保留当前曲目、难度和试听进度。
选曲页右侧在 BPM 前显示完整曲目的 mm:ss 时长；列表与游戏选项的两行文字按实际字形高度垂直居中。
打击音使用原创 80ms 干声，Perfect / Good 的普通音符、Chain 和长条头触发，长条尾与 Miss 不触发。音效音量默认 50%，独立保存并受主音量控制；最多两路同时播放，密集触发替换最早一路。音频平均响度较初版提高约 12 dB，峰值 -0.8 dBFS，可用 `tools/audio/create_hitsound.py` 重新生成。
曲库时长由 Mutagen 读取完整音频元数据后写入索引，重建索引使用 `uv pip install --python .venv/Scripts/python.exe mutagen` 安装提取依赖。
主界面选中曲目后循环播放对应 preview 片段；切歌立即切换试听，切换难度不重启试听。
开始游戏切换到完整音乐并从头播放，返回曲库恢复试听；试听共用全局音量。
游玩画面上方直接叠加 HUD：左侧分数、中间暂停/继续按钮、右侧显示 COMBO 数量，不显示 PERFECT/GOOD/MISS 指示或计数。
分数与 COMBO 使用原版 numbers_0..9 精灵、缩放及逐位间距，不补前导零；两组分别朝左右判定线对齐并保留 32 个设计像素间距，纵向中线维持顶部 HUD 的位置。
顶部 HUD 始终绘制完整长度的黑色渐变底层（顶部不透明度 144/255），Bleed 模式在其上叠加同为 96 个设计像素高的红色血量层，以宽度表示血量，两端对称向中央收缩；顶部红色不透明度为 96/255，向下渐隐，高度为 96 个设计像素，结束位置略低于 HUD，与底部渐变光形成上下相向的结构；黑色底层和满血红色层仅向下渐隐；红色层收缩后，左右渐隐宽度随边缘内移逐渐增加，上限 64 个设计像素，低血量时随剩余宽度缩短。
显示设置提供游戏内背景透明度滑块（0% 完整显示曲绘，100% 为黑色背景，默认保留现有效果），仅影响游玩背景并复用页面切换的亮度过渡。
显示设置提供 AP/FC 提示开关，开启时底部渐变光作为累计判定指示：全 Perfect 保持原色闪烁，有 Good 且无 Miss 改为绿色闪烁，出现 Miss 后关闭该层；判定线与命中光效保持独立。关闭提示后底部保持原版颜色和闪烁节奏。
彩色特效提供较多 / 较少 / 关闭：较多保持完整粒子数量，较少保留约三分之一，关闭停止三轨命中与长条持续彩色多边形粒子；两项设置全局保存，默认提示开启、特效较多。
默认血量上限 10000，Perfect / Good / Miss 分别为 +20 / +10 / -1000；Auto 正常判定时维持满血。
只有中间按钮响应鼠标/触摸暂停，其他信息区域不响应点击。暂停时画面渐暗，中央继续按钮左右在 0.22 秒内淡入返回选曲与重试图标；恢复后两侧图标淡出并停止接收输入。返回与重试复用连续曲绘的页面切换。游戏中不能进入设置，暂停界面的返回按钮回到曲库。
设置页使用单语分段和独立滚动的选项区；右上角叉号关闭页面，右下角固定显示恢复默认按钮。
底部显示放大的曲名及专用字体的配色难度；右下角用相同专用字体纵向显示金色 L AUTO / R AUTO / LR AUTO / FULL AUTO（OFF 模式不显示）、同一行的 MIRROR / NARROW（开启时）与 SPEED，左右信息组按实际字形在底部垂直居中，不显示 BPM。
BLEED、MIRROR、NARROW、OFF / L AUTO / R AUTO / LR AUTO / FULL AUTO 与设置一起自动保存，重启后恢复；命令行只覆盖显式传入的选项。
NARROW 在 OFF / 75% / 50% 间切换，按原版规则保持中心位置并缩小三轨音符和长条头尾；开启后在游玩 HUD 和结算页面与 MIRROR 一起显示。命令行使用 `--narrow off|75|50`。
游戏选项提供 OFF / L AUTO / R AUTO / LR AUTO / FULL AUTO。OFF 使用触摸或鼠标手动判定；L / R / LR 分别自动判定左轨、右轨或两侧轨并保持其它轨道手动；FULL AUTO 全区域全 Perfect。
可用 `--auto off|l|r|lr|full` 切换手动或分区自动判定。
同帧 Fast/Slow guard 保持原版行为，即一次触摸帧略早于两个时间相近且位置重叠的音符时，后一个音符会被跳过并最终 Miss。

歌曲自然结束后进入结算，显示得分、最高连击、Perfect / Good / Miss 和 AP / FC 状态。
最后一个有效音符判定完成即播放 ALL PERFECT / FULL COMBO 动画；动画完成后若原曲仍在播放则继续等待。普通 CLEARED 仅进行场景淡出。
两种成功动画共用自绘字形网格、原版形变及光效，按实际可见字形居中；展示约 3.2 秒后停止绘制全部动画层，等待原曲期间不保留光效残影，分数、COMBO、曲名和模式等 HUD 持续显示；原曲结束后进入共用的页面过渡，再淡入结算 BGM。
BLEED 血量降到 0 时冻结当前得分，播放约 1.8 秒 FAILED 动画后淡出前景；期间音符继续下落、当前音乐继续播放，所有游玩操作锁定。
选曲进入游戏、游玩进入结算、结算重试或继续返回选曲，共用背景与前景分层过渡。
曲绘背景持续绘制，仅前景元素以 0.35 秒淡出、0.45 秒淡入；新页面先准备完整首帧，加载及首次绘制耗时不占用淡入时间。
ALL PERFECT / FULL COMBO 字形纵向缩小 20%，保持居中，增加横幅上下留白。
FAILED 淡出结束后立即结算并保持静音，不播放结算 BGM；未判定音符不补算，重试恢复满血。
命令行 `--result ap|fc|cleared|failed` 也可预览，搭配 `--direct-result` 直接打开结算。
动画素材通过 `uv pip install --python .venv/Scripts/python.exe numpy scipy` 安装提取依赖后，运行 `tools/extract/extract_endings.py` 导出。
计分沿用三项权重和原版分项截断，评级按原版严格大于阈值计算；评级采用原 grade 字母、GradeLight 光束贴图及对应粒子参数。
正常结算循环播放原 `bgm/result.ogg`，共用全局音量；鼠标或触摸可重试、返回选曲。
`--song 25 --stage 3 --shot result.png --frames 50` 可生成该谱面的完整结算预览，并可叠加 `--auto` 参数。

手动游玩达到 CLEARED、FULL COMBO 或 ALL PERFECT 后自动保存回放。每首歌的每个难度独立保留分数最高的五条，同分时保留较新的记录。选曲页的开始按钮左侧是当前难度的回放入口，列表按分数排列并显示游玩时间。曲目信息左下角显示有记录难度的评级和最高分，点击可查看 Perfect、Good、Miss 数。回放从头播放原局输入，游玩和结算分别在右下角和右上角显示 REPLAY。

设置页包含帧率、音量、全局音符流速和 AUTO 标识显示开关；隐藏标识不会关闭 Auto。
中央、左右轨道共用同一流速设置，HUD 的 SPEED 显示该流速。
音量、流速、帧率模式自动保存到 SDL_GetPrefPath 对应的 settings.json。

GUI 使用由 submodule 管理的 [Dear ImGui](https://github.com/ocornut/imgui)
及官方 SDL3 后端，采用深色背景、青色细线与原游戏字体。
设备 DPI 与布局倍率独立：DPI 来自 SDL 的窗口显示倍率与像素密度，
布局和游戏画面统一使用 1280×720 的 16:9 设计画布，在窗口安全区域内居中等比缩放，
多余区域留黑边。字号、间距、控件及触摸位置一起缩放；改变窗口分辨率不会写入或累乘 DPI 倍率。
字体图集按实际 framebuffer 密度生成。参考 SDL 的
[显示倍率](https://wiki.libsdl.org/SDL3/SDL_GetWindowDisplayScale)与
[像素密度](https://wiki.libsdl.org/SDL3/SDL_GetWindowPixelDensity)定义。

应用仅支持横屏，桌面窗口固定 16:9，移动端允许左右横屏方向。
可用 `--size 960x540` 设置窗口大小，`--fps 120` 临时指定帧率。
移动端构建工程位于 `android/` 和 `harmonyos/`。HarmonyOS 面向 API 26.0.0 的 ARM64 手机和平板，构建与真机调试步骤见 [开发文档](docs/development.md#harmonyos-手机和平板)。

实现与反编译对应关系见 [docs/layout.md](docs/layout.md)。JSON 使用由 submodule 管理的
[nlohmann/json](https://github.com/nlohmann/json)，
音频使用 SDL3_mixer，文字与控件统一使用 Dear ImGui，绘制使用 SDL3。

少量代表谱面与音频功能验证：

```powershell
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build -j 8
ctest --test-dir build -L smoke --output-on-failure
# 定向检查音乐对齐或流速时分别选择 viewer_timing / viewer_scroll
```

格式化和格式检查仅处理 `packages` 内各项目 `src`、`include` 的 C/C++ 文件：

```powershell
cmake --build build --target format
cmake --build build --target format-check
```

模块与开发命令见 [docs/development.md](docs/development.md)。

资源统一使用 `res://` 标识符，通过 VFS 读取开发目录或按需生成的资源包。
只打包运行时引用的公共素材及选定曲目，使用方式见 [资源系统](docs/resources.md)。

内置音乐包由 `assets/v1/packages/index.json` 列出，目前为 Dynamix、Wave Test 和 Dynamix Extra。外部音乐包与每谱面音源配置见 [音乐包说明](docs/music-packages.md)。

已接入 86 首歌曲的动态背景，涵盖层级时间轴、独立时钟的 Animator 循环、23 套粒子场景、判定驱动动画、透明和加法材质、Stardust 粒子、80 频谱和 Wave Test 的 11 首透视隧道，使用独立 JSON 动画数据。剩余 13 套的能力缺口、格式及静态背景过滤规则见 [BGA 数据](docs/bga.md)。
