# 资源系统、打包与 Schema

[English](../resources.md) | 简体中文

游戏通过 `res://` URI 读取运行资源，采用区分大小写、以 `/` 分隔的 UTF-8 路径。桌面开发构建默认直接挂载 `assets/v1/`；发布版与移动端通常挂载 ZIP 格式的 `resources.rpak` 归档。用户设置与回放写入应用数据目录。

## 目录约定

```text
assets/v1/
  tutorial/               内置教程（由 python -m tools.assets.generate 生成）：tutorial.json、advanced.json、tutorial.ogg
  themes/default/         内置默认主题（由 python -m tools.assets.generate 生成）
    theme.json            主题清单（formatVersion: 1）
    audio/
      effects/            普通打击、Chain 打击、失败音效
      music/              启动、空曲库、结算与段位结算音乐
    icons/                单色 SVG 界面图标
    startup/              启动页 Logo
    notes/                Tap、Chain、Hold、按住态填充及多押变体
    layout/               判定线、Mixer 滑块和顶部进度条
    animations/           闪光、打击粒子、评级徽章与实时结算演出定义
      ending/             实时结算演出场景与贴图
      grade/              各评级动画、徽章和共用光效贴图
      flash/              普通与 Mixer 打击闪光动画与贴图
      hit/                打击粒子定义与贴图
    fonts/                正文与标题字体
  packages/
    index.json            空内置曲包索引（formatVersion: 1）
bundles/
  <包 ID>.zip             外部音乐包（歌曲、媒体、段位、装扮）
themes/
  <主题 ID>.zip           外部主题包
```

`assets/v1/` 存放公共运行资源，`bundles/` 存放本地外部曲包，`themes/` 存放外部主题包。详见[素材工具](../../tools/README.zh-CN.md)与[音乐包与单曲](music-packages.md)。

音频、图标、字体和启动 Logo 均由 [theme.json](themes.md#音频图标与启动-logo) 指定相对路径。修改默认主题后，使用归档的构建需重新打包 `resources.rpak`。

### 基础教程

`tutorial/tutorial.json`（及可选的 `tutorial/advanced.json`）定义交互式教程谱面、本地化标题、定时提示和相对 `audio` 路径（默认 `tutorial.ogg`）。教程资源为**可选项**：当资源源不含对应教程文件时，首次启动直接跳过教程进入选曲，设置页对应教程按钮禁用。

`song` 与每条提示的 `text` 均以 BCP 47 语言标签（`en`、`zh-Hans`、`zh-Hant`、`ja`）映射非空文案；`hints` 为非空 `{bar, text}` 数组，首项 `bar` 为 `0` 且后续严格递增。

### HUD 与音符贴图目录

以下路径均相对于[主题包](themes.md)根目录。内置默认主题（`assets/v1/themes/default/`）与外部主题使用完全一致的清单格式和加载规则。

| 子目录 | 内容 |
| --- | --- |
| `notes/tap/`、`notes/chain/`、`notes/hold/` | 各类音符部件及异侧多押变体 |
| `animations/*/textures/` | 动画定义引用的贴图 |
| `layout/piano/`、`layout/side/` | 底轨与侧轨判定线 `core`（及可选 `glow`）贴图 |
| `layout/slider/` | Mixer 滑块 `body` 与 `frame` 图层 |
| `layout/progress/` | 顶部进度条 `core`（及可选 `glow`）贴图 |

判定线与进度条规则：

| 子目录 | 文件名 | 绘制规则 |
| --- | --- | --- |
| `layout/piano/core/` | `left.png`、`body.png`、`right.png` | 端部使用 PNG 原始尺寸，`body` 水平拉伸。 |
| `layout/side/core/` | `bottom.png`、`body.png`、`top.png` | 水平制作、运行时旋转与镜像；`bottom` 靠近底轨，PNG 顶边朝向场地。 |
| `layout/progress/core/` | `body.png`、`head.png` | 贴齐画布顶端，`body` 从左缘拉伸至 `head` 左缘。 |

音符与 Mixer 滑块规则（`notes/` 下 `note-tap-*`、`note-chain-*`、`note-hold-*` 与 `layout/slider/` 下 `body.png`/`frame.png`）：

- 音符 PNG 统一按底轨朝向制作（水平宽度方向、Hold 尾部在头部上方），侧轨自动旋转和镜像。
- 三段拼接（`left`、`body`、`right`）高度必须一致。
- `note-chain-emblem.png` 在开启 Chain 图案时居中覆盖于 Chain。
- `note-hold-pattern.png` 与 `note-hold-pattern-holding.png` 在边轨间纵向无缝平铺；`note-hold-rail-*-chord.png` 与 `note-hold-fill-chord.png` 用于头部附近的多押高亮。
- `layout/slider/body.png` 与 `frame.png` 必须具备相同画布尺寸。

## 生成 `resources.rpak`

[packages/rdnx/resources.json](../../packages/rdnx/resources.json)（`formatVersion: 1`）声明 `res://themes/default/theme.json` 为必选入口，并将 `res://tutorial/tutorial.json`、`res://tutorial/advanced.json` 声明为可选入口（源文件存在时打包）。`tools/assets/pack.py` 展开全部 `res://` 与相对引用、重建 `packages/index.json`，并输出确定性 ZIP 及 `resource-index.json`（`formatVersion: 1`，记录 URI、字节数与 SHA-256）。音频、图片、视频等已压缩素材直接存储。

桌面 `pack-assets`、Android `packageResources` 与 HarmonyOS `harmonyos/build.sh` 均执行 `--core-only` 打包公共资源与空曲包索引。

```sh
cmake --build build --target pack-assets
```

也可按需打包指定曲目或曲包：

```sh
python -m tools.assets.pack --bundles bundles --song example.song --output build/bin/resources.rpak
build/bin/rdnx --assets resources.rpak --packages build/empty-packages
```

支持的选择参数：`--song`（可重复）、`--package`（可重复）、`--all-songs` 或 `--core-only`。

| 配置 | 行为 |
| --- | --- |
| `RDNX_ASSET_DIR` | CMake `pack-assets` 输入目录（默认 `assets/v1/`） |
| `RDNX_RESOURCE_SOURCE` | 编译期默认资源源（桌面为 `assets/v1/`，移动端为 `resources.rpak`） |
| `--assets SOURCE` | 运行期命令行覆盖，支持目录或归档 |

## 虚拟文件系统

`rdnx-platform` 基于 PhysicsFS 挂载目录与归档：`useSource()` 重置挂载集合，`mount()` 追加源（后挂载优先），`mountArchive()` 从 SDL IO 流挂载归档。外部曲包以其包 ID 为命名空间，避免同名媒体冲突。

```cpp
const auto id = ResourceId::fromUri("res://themes/default/theme.json");
const auto bytes = resources().read(id);
auto stream = resources().open(ResourceId::fromUri("res://tutorial/tutorial.ogg"));
```

`read()` 用于 JSON、图片和字体，`open()` 用于流式音频。相关测试：`rdnx_resources`、`rdnx_theme_assets`、`rdnx_asset_pack`、`rdnx_json_schemas`。

## JSON Schema

版本化 JSON Schema（Draft 2020-12）位于 [`schemas/v1/`](../../schemas/v1/)，用于编辑器自动补全、静态校验和自动化测试（`rdnx_json_schemas`）。各模式通过 Draft 2020-12 的 `allOf` + `unevaluatedProperties: false` 复用公共基类（如 `versionedDocument`、`packageHeader`、`chartCore`、`particleBase`），允许顶层可选 `$schema` 字段，并已在 `.vscode/settings.json` 中自动按文件路径关联。

| Schema 文件 | 对应资源文件 |
| --- | --- |
| `schemas/v1/common.schema.json` | 公共基类（`document`、`versionedDocument`、`packageHeader`）、路径、`res://` URI、装扮、评级、颜色与动画轨道 |
| `schemas/v1/resources.schema.json` | `packages/rdnx/resources.json`（运行资源打包入口清单） |
| `schemas/v1/resource-index.schema.json` | `resource-index.json`（归档与曲包完整性索引） |
| `schemas/v1/packages-index.schema.json` | `packages/index.json`（内置曲包索引） |
| `schemas/v1/package.schema.json` | `package.json`（曲包清单） |
| `schemas/v1/song.schema.json` | `song.json`（歌曲清单） |
| `schemas/v1/rank.schema.json` | `rank.json`（段位清单） |
| `schemas/v1/decoration.schema.json` | `decoration.json`（装扮清单与状态机动画） |
| `schemas/v1/chart.schema.json` | `maps/*.json`（游玩谱面） |
| `schemas/v1/tutorial.schema.json` | `tutorial/*.json`（交互式教程谱面与提示，继承 `chartCore`） |
| `schemas/v1/theme.schema.json` | `theme.json`（主题包清单） |
| `schemas/v1/animation.schema.json` | `animations/**/*.json`（闪光、粒子、评级徽章、结算演出与 `_base` 补丁） |
