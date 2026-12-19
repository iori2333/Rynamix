# 运行资源与打包

游戏以 `res://` URI 读取资源。URI 使用区分大小写的 UTF-8 路径，以 `/` 分隔。桌面开发模式直接挂载本地目录，发布模式与移动端通常挂载 ZIP 格式的 `resources.rpak`。设置和回放写入应用数据目录。

## 目录约定

```text
assets/v1/
  tutorial/               教程定义 tutorial.json 和音乐 tutorial.ogg
  themes/default/         解压后的默认游戏主题包
    theme.json            主题清单
    audio/
      effects/            普通打击、Chain 打击、失败音效
      music/              启动、空选曲列表和结算音乐
    icons/                界面 SVG 图标
    startup/              启动 Logo
    notes/                音符、按住态填充及多押变体
    layout/               判定线、Mixer 和进度条
    animations/           打击闪光、粒子、评级光效与结束演出时间轴
      ending/             结算场景、顶点数据和贴图
      grade/              各评级动画、徽章和共用光效贴图
      flash/              闪光动画和贴图
      hit/                打击粒子动画和贴图
    fonts/                正文和标题字体
  packages/
    index.json            空曲包索引
bundles/
  <包 ID>.zip             歌曲、媒体、段位及装扮
```

`assets/v1/` 保存游戏公共资源，`bundles/` 保存本机外部曲包。两个目录的内容由本地素材提供。 [素材工具](../tools/README.md) · [音乐包格式](music-packages.md)

音效、界面音乐、图标和启动 Logo 都由[主题清单](themes.md#音频图标和启动画面)指定相对路径。修改默认主题后，使用归档的构建还需重新打包。

### 基础教程

`tutorial/tutorial.json`（及可选的 `tutorial/advanced.json`）保存教程谱面、标题、提示时间轴以及音乐的相对路径 `audio`。教程资源为可选项：若当前资源源中不包含对应教程文件，首次启动将直接跳过教程进入选曲界面，设置界面的对应教程按钮也会禁用不可进入。默认值为 `tutorial.ogg`，加载器和打包工具均从 JSON 所在目录解析。标题 `song` 和每条提示的 `text` 都用语言标签 `en`、`zh-Hans`、`zh-Hant`、`ja` 映射到文案。进入教程时按界面语言读取。普通歌曲谱面的 `song` 仍是字符串。

`hints` 是非空数组，每条记录包含起始小节 `bar` 和 `text`。首项从 0 开始，之后严格递增，可用小数。到达起始小节时立即切换，最后一条保持到结束。负偏移期间显示首条提示，跳转和重试时按当前小节重新取值。

### HUD 贴图目录

以下路径相对于[游戏主题包](themes.md)根目录。内置默认主题位于 `assets/v1/themes/default/`，与外部主题共用清单格式、相对路径和贴图加载流程。下表列出默认主题的文件名，外部主题可在 `theme.json` 中指定静态资源和动画入口路径。动画贴图路径写在动画文件中。PNG 的分辨率可以自行选择，画面中的接缝和相对锚点需要对齐。

| 子目录 | 内容 |
| --- | --- |
| `notes/tap/`、`notes/chain/`、`notes/hold/` | 各类音符部件及同类多押变体 |
| `animations/*/textures/` | 由各动画定义引用的闪光、粒子、评级和结算贴图 |
| `layout/piano/`、`layout/side/` | 底轨和侧轨的判定线本体 |
| `layout/slider/` | Mixer 滑块本体和外框 |
| `layout/progress/` | 进度条本体 |

### 判定线与进度条贴图

| 子目录 | 文件名 | 绘制规则 |
| --- | --- | --- |
| `layout/piano/core/` | `left.png`、`body.png`、`right.png` | 端部使用 PNG 原始尺寸，中段沿水平方向拉伸。 |
| `layout/side/core/` | `bottom.png`、`body.png`、`top.png` | 以水平 PNG 制作，运行时旋转为侧轨。`bottom` 位于靠近底轨的一端，PNG 上侧朝向游玩区域。两侧共用贴图并镜像。 |
| `layout/progress/core/` | `body.png`、`head.png` | [进度条](themes.md#顶部进度条)贴齐画面顶端，中段拉伸到头部左缘，头部中心随进度移动。 |

判定线和进度条的 `body` 可用窄截面贴图。[判定线本体](themes.md#判定线和-mixer-滑块)的 PNG 高度决定遮罩和小节辅助线的边界。默认主题只提供 `core`。其他主题可按相同的部件名声明完整的 `glow` 层，加载时与本体合成。合成结果仅保存在内存中，切换主题时重建。

### 音符与 Mixer 滑块贴图

`note-tap-*`、`note-chain-*` 和 `note-hold-*` 分别位于 `notes/tap/`、`notes/chain/` 和 `notes/hold/`。Mixer 的两张贴图位于 `layout/slider/`。

音符 PNG 按底轨朝向制作，左右为音符宽度方向，Hold 的尾部在头部上方。侧轨使用同一套贴图并由游戏旋转或镜像。三段拼接要求高度相同。端部使用 PNG 原始尺寸，详见[音符尺寸和 Hold 样式](themes.md#音符尺寸和-hold-样式)。

| 文件名 | 拼接规则 |
| --- | --- |
| `note-tap-{left,body,right}.png` | 中段沿音符宽度拉伸，与左右端拼接。 |
| `note-chain-{left,body,right}.png` | 中段沿音符宽度拉伸，与左右端拼接。 |
| `note-chain-emblem.png` | 居中覆盖 Chain。开启中间图案时中段在图案两侧分别拉伸，关闭时中段贯穿两端。 |
| `note-hold-head-{left,body,right}.png` | 头部以判定端为中心，中段沿宽度拉伸。 |
| `note-hold-tail-{left,body,right}.png` | 中段沿宽度拉伸。尾端锚点由 `notes.hold.tailPivot` 控制。 |
| `note-hold-rail-{left,right}.png` | 从头部高度的一半处开始拉伸，连接到尾部底边。 |
| `note-hold-pattern.png`、`note-hold-pattern-holding.png` | 普通和按住态填充。左右各缩进对应边轨宽度的一半，纵向重复平铺，上下边缘需无缝衔接。 |
| `note-tap-{left,body,right}-chord.png`、`note-hold-head-{left,body,right}-chord.png` | 异侧多押时替换 Tap 或 Hold 头部，接缝和锚点与对应的普通部件对齐。 |
| `note-hold-rail-{left,right}-chord.png`、`note-hold-fill-chord.png` | 在靠近头部的区域替换侧边和填充，高亮沿长条方向淡出，与普通侧边及填充衔接。 |
| `frame.png`、`body.png` | 外框和本体共用画布尺寸与中心。左侧滑块由游戏镜像，两层之间绘制打击粒子。 |

## 生成 resources.rpak

`packages/rdnx/resources.json` 声明 `themes/default/theme.json` 为必选公共资源入口，并将 `tutorial/tutorial.json`、`tutorial/advanced.json` 声明为可选入口（仅在源文件存在时打包）。`tools/assets/pack.py` 展开 JSON 中的 `res://` 引用，并收集选定曲目的封面、音乐、试听、谱面、视频与装扮资源。归档中的内置索引按所选内容重建。资源归档采用固定文件顺序和元数据，`resource-index.json` 记录 URI、长度及 SHA-256。音频、图片等已压缩素材按打包规则直接存储。

桌面 `pack-assets`、Android 的 `packageResources` 和 HarmonyOS 的 `harmonyos/build.sh` 均使用 `--core-only` 生成公共资源和空曲包索引。曲包从 `bundles/` 单独分发。移动端加载 `resources.rpak`，Android 从生成的 assets 目录打包，HarmonyOS 从 `entry/src/main/resources/rawfile/` 打包。仅重新链接原生库不会更新已有的移动端资源归档。

以下命令生成桌面的默认内置资源包。

```sh
cmake --build build --target pack-assets
```

也可以只打包指定曲目。将命令里的 `example.song` 换成自己的歌曲 ID。

```sh
python -m tools.assets.pack --bundles bundles --song example.song --output build/bin/resources.rpak
build/bin/rdnx --assets resources.rpak --packages build/empty-packages
```

`--song` 可重复，也可用 `--package` 选包或用 `--all-songs` 收集全部曲目。纯公共素材使用 `--core-only`。手动把曲目放入归档时，外部目录应避免再次加载同 ID 的曲包。

| 配置 | 行为 |
| --- | --- |
| `RDNX_ASSET_DIR` | CMake 资源打包输入，默认 `assets/v1/` |
| `RDNX_RESOURCE_SOURCE` | 编译时默认资源源，桌面默认开发目录，移动端默认 `resources.rpak` |
| `--assets SOURCE` | 覆盖本次运行的资源源，接受目录或归档 |

桌面部署可以配置 `-DRDNX_RESOURCE_SOURCE=resources.rpak`，把归档放在可执行文件旁。APK 从 `assets/resources.rpak`、HAP 从 `rawfile/resources.rpak` 读取内置归档。两种移动端都可通过独立曲包目录增量安装外部歌曲。 [移动端构建](development.md) · [音乐包安装](music-packages.md#安装与加载)

## 虚拟文件系统

`rdnx-platform` 用 PhysicsFS 管理目录和归档。`useSource()` 重置挂载集合，`mount()` 追加源，后挂载源优先。`mountArchive()` 支持从 SDL IO 挂载归档。外部包以包 ID 为命名空间，避免不同包内的同名媒体互相覆盖。归档中的资源按需读取。

以下资源名均为示例。

```cpp
const auto id = ResourceId::fromUri("res://themes/default/theme.json");
const auto bytes = resources().read(id);
auto stream = resources().open(ResourceId::fromUri("res://tutorial/tutorial.ogg"));
```

`read()` 适合图片、字体和 JSON。`open()` 返回支持读取和定位的资源流，音频可通过 `MIX_LoadAudio_IO` 使用。资源 IO、挂载和依赖收集的定向测试为 `rdnx_resources`、`rdnx_theme_assets`、`rdnx_asset_pack` 与 `rdnx_json_schemas`。

## JSON Schema

仓库根目录的 [`schemas/v1/`](../schemas/v1/) 按格式版本提供 JSON Schema（Draft 2020-12）定义，用于编辑器自动补全、校验和自动化测试。各模式通过 Draft 2020-12 的 `allOf` + `unevaluatedProperties: false` 复用公共基类（如 `versionedDocument`、`chartCore`、`particleBase` 等），允许顶层可选的 `$schema` 字段，且已在 `.vscode/settings.json` 中自动按文件路径关联。

| Schema 文件 | 对应资源文件 |
| --- | --- |
| `schemas/v1/common.schema.json` | 公共定义（文档基类、相对路径、`res://` URI、装扮声明、评级、颜色与动画轨道等） |
| `schemas/v1/resources.schema.json` | `packages/rdnx/resources.json`（打包资源入口清单） |
| `schemas/v1/resource-index.schema.json` | `resource-index.json`（资源归档与曲包校验索引） |
| `schemas/v1/packages-index.schema.json` | `packages/index.json`（内置曲包索引） |
| `schemas/v1/package.schema.json` | `package.json`（曲包清单） |
| `schemas/v1/song.schema.json` | `song.json`（歌曲清单） |
| `schemas/v1/rank.schema.json` | `rank.json`（段位清单） |
| `schemas/v1/decoration.schema.json` | `decoration.json`（装扮清单与状态机动画） |
| `schemas/v1/chart.schema.json` | `maps/*.json`（游玩谱面） |
| `schemas/v1/tutorial.schema.json` | `tutorial/*.json`（交互式教程谱面与提示，继承 `chartCore`） |
| `schemas/v1/theme.schema.json` | `theme.json`（主题包清单） |
| `schemas/v1/animation.schema.json` | `animations/**/*.json`（闪光、粒子、评级徽章、结算演出及 `_base` 补丁） |
