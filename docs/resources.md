# 运行资源与打包

游戏以 `res://` URI 读取资源。URI 使用区分大小写的 UTF-8 路径，以 `/` 分隔。桌面开发模式直接挂载本地目录，发布模式与移动端通常挂载 ZIP 格式的 `resources.rpak`。设置和回放写入应用数据目录。

## 目录约定

```text
assets/v1/
  audio/                  公共音乐和音效
  data/                   布局、校准、教程与动画数据
  fonts/                  界面和游玩字体
  images/
    hud/                  音符、HUD、光效与评级图像
    icons/                SVG 图标
    endings/              结束演出用图
  packages/
    index.json            内置曲包索引
    <包 ID>/
      package.json
      songs/<歌曲 ID>/     谱面、媒体及单曲装扮
```

`assets/v1/` 保存游戏公共资源与内置曲包，`bundles/` 保存本机外部曲包。两个目录的内容由本地素材提供。 [素材工具](../tools/README.md) · [音乐包格式](music-packages.md)

图标从 `images/icons/` 的 SVG 加载。替换图标时保留文件名，使用合适的 `viewBox` 和透明背景。界面从白色图形生成纹理并按控件状态着色。替换后重新启动游戏，使用归档的构建还需重新打包。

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
