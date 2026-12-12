# 运行资源与打包

游戏以 `res://` URI 读取资源。URI 使用区分大小写的 UTF-8 路径，以 `/` 分隔。桌面开发模式直接挂载本地目录，发布模式与移动端通常挂载 ZIP 格式的 `resources.rpak`。设置和回放写入应用数据目录。

## 目录约定

```text
assets/v1/
  audio/                  公共音乐和音效
  data/                   教程数据
    hud/                  全局 layout.json、background.json、side_cue.json
  images/
    icons/                SVG 图标
    startup/              启动画面
  themes/default/         解压后的默认游玩主题包
    theme.json            主题清单
    notes/                音符及多押变体
    layout/               判定线、Mixer 和进度条
    animations/           打击闪光、粒子、评级光效与结束演出时间轴
      ending/             结算场景、顶点数据和贴图
      grade/              各评级动画、徽章和共用光效贴图
      flash/              闪光动画和贴图
      hit/                打击粒子动画和贴图
    fonts/                正文和标题字体
  packages/
    index.json            内置曲包索引
    <包 ID>/
      package.json
      songs/<歌曲 ID>/     谱面、媒体及单曲装扮
```

`assets/v1/` 保存游戏公共资源与内置曲包，`bundles/` 保存本机外部曲包。两个目录的内容由本地素材提供。 [素材工具](../tools/README.md) · [音乐包格式](music-packages.md)

图标从 `images/icons/` 的 SVG 加载。替换图标时保留文件名，使用合适的 `viewBox` 和透明背景。界面从白色图形生成纹理并按控件状态着色。替换后重新启动游戏，使用归档的构建还需重新打包。

### HUD 贴图目录

以下路径相对于[游玩主题包](themes.md)根目录。内置默认主题位于 `assets/v1/themes/default/`，与外部主题共用清单格式、相对路径和贴图加载流程。下表列出默认主题的文件名，外部主题可在 `theme.json` 中指定静态资源和动画入口路径。动画贴图路径写在动画文件中。PNG 的分辨率可以自行选择，画面中的接缝和相对锚点需要对齐。

| 子目录 | 内容 |
| --- | --- |
| `notes/tap/`、`notes/chain/`、`notes/hold/` | 各类音符部件及同类多押变体 |
| `animations/*/textures/` | 由各动画定义引用的闪光、粒子、评级和结算贴图 |
| `layout/piano/`、`layout/side/` | 底轨和侧轨的判定线部件 |
| `layout/` | Mixer 滑块 |
| `layout/progress/` | 进度条中段和头部 |

### 判定线与进度条贴图

| 子目录 | 文件名 | 绘制规则 |
| --- | --- | --- |
| `layout/piano/` | `judgment-piano-{start,body,end}.png` | 分别用于底部判定线的左端、中段和右端。端部按线条厚度等比缩放，中段沿水平方向拉伸。 |
| `layout/side/` | `judgment-side-{start,body,end}.png` | 以水平 PNG 制作，运行时旋转为侧轨。`start` 位于靠近底轨的一端，PNG 上侧朝向游玩区域。两侧共用贴图并镜像。 |
| `layout/progress/` | `progress-body.png`、`progress-head.png` | 中段沿已完成长度拉伸。头部随进度移动，头部左缘与中段衔接。 |

判定线和进度条的 `body` 可用窄截面贴图。侧轨在底部判定线核心的上缘截止，替换底部贴图时按默认素材的相对位置对齐该上缘。

### 音符与 Mixer 滑块贴图

`note-tap-*`、`note-chain-*` 和 `note-hold-*` 分别位于 `notes/tap/`、`notes/chain/` 和 `notes/hold/`。`mixer-slider.png` 位于 `layout/`。

音符 PNG 按底轨朝向制作，左右为音符宽度方向，Hold 的尾部在头部上方。侧轨使用同一套贴图并由游戏旋转或镜像。用默认素材作为对齐参考，保留接缝和透明留边。

| 文件名 | 拼接规则 |
| --- | --- |
| `note-tap-{left,body,right}.png` | 中段沿音符宽度拉伸，与左右端拼接。 |
| `note-chain-{left,body,right}.png` | 中段沿音符宽度拉伸，与左右端拼接。 |
| `note-chain-emblem.png` | 居中覆盖 Chain。开启中间图案时中段在图案两侧分别拉伸，关闭时中段贯穿两端。 |
| `note-hold-head-{left,body,right}.png` | 头部以判定端为中心，中段沿宽度拉伸。 |
| `note-hold-tail-{left,body,right}.png` | 中段沿宽度拉伸。尾端锚点沿用默认贴图中的相对位置。 |
| `note-hold-rail-{left,right}.png` | 沿长条长度拉伸，连接头尾两端。 |
| `note-hold-pattern.png` | 横向铺满内部填充区，纵向重复平铺，上下边缘需无缝衔接。 |
| `note-tap-{left,body,right}-chord.png`、`note-hold-head-{left,body,right}-chord.png` | 异侧多押时替换 Tap 或 Hold 头部，接缝和锚点与对应的普通部件对齐。 |
| `note-hold-rail-{left,right}-chord.png`、`note-hold-fill-chord.png` | 在靠近头部的区域替换侧边和填充，高亮沿长条方向淡出，与普通侧边及填充衔接。 |
| `mixer-slider.png` | 游戏按默认贴图中的相对边界切分本体与外围光晕，两层分别绘制。替换时对照默认贴图对齐本体边界，左侧滑块由游戏镜像。 |

## 生成 resources.rpak

`packages/rdnx-app/resources.json` 声明公共资源入口。`tools/assets/pack.py` 展开 JSON 中的 `res://` 引用，并收集选定曲目的封面、音乐、试听、谱面、视频与装扮资源。归档中的内置索引按所选内容重建。资源归档采用固定文件顺序和元数据，`resource-index.json` 记录 URI、长度及 SHA-256。音频、图片等已压缩素材按打包规则直接存储。

生成默认的内置资源包：

```sh
cmake --build build --target pack-assets
```

也可以只打包指定曲目。将命令里的 `example.song` 换成自己的歌曲 ID。

```sh
python tools/assets/pack.py --song example.song --output build/bin/resources.rpak
build/bin/rdnx --assets resources.rpak
```

`--song` 可重复，也可用 `--package` 选包或用 `--all-songs` 收集全部曲目。纯公共素材使用 `--core-only`。从 CMake 配置选包时使用 `RDNX_BUILTIN_PACKAGES`，按歌曲筛选时使用 `RDNX_PACK_SONGS`，多个 ID 用分号分隔。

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
const auto id = ResourceId::fromUri("res://data/example-config.json");
const auto bytes = resources().read(id);
auto stream = resources().open(ResourceId::fromUri("res://audio/example-track.ogg"));
```

`read()` 适合图片、字体和 JSON。`open()` 返回支持读取和定位的资源流，音频可通过 `MIX_LoadAudio_IO` 使用。资源 IO、挂载和依赖收集的定向测试为 `rdnx_resources` 与 `rdnx_asset_pack`。
