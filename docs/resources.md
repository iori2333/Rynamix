# 资源系统

游戏资源采用 `ResourceId`，显示形式为 `res://` 加区分大小写的 UTF-8 相对路径，目录分隔符统一为 `/`。

```cpp
const auto id = ResourceId::fromUri("res://data/hud/side_cue.json");
const auto bytes = resources().read(id);
auto stream = resources().open(gameAssets / "audio" / "result.ogg");
```

`read()` 读取一个资源的字节，`open()` 返回拥有句柄的 `ResourceStream`，支持读取、长度查询和定位。
图片、字体与 JSON 使用字节接口；音乐及打击音使用 `MIX_LoadAudio_IO`。
设置文件使用平台文件接口，存储在资源命名空间之外。

## 挂载

VFS 位于 `rdnx-platform`，归档与搜索路径由 PhysicsFS 3.2.0 管理。
游戏加载代码使用同一标识符访问目录、ZIP 格式的 `.rpak` 包或 APK 内的资源包。
挂载在加载游戏资源前配置，后挂载的源具有更高优先级：

```cpp
resources().useSource("resources.rpak");
resources().mount("patch.rpak");
```

`useSource()` 替换挂载集合，`mount()` 添加目录或归档，也可指定虚拟挂载点。
`mountArchive()` 通过 SDL IO 打开归档，使 Android 可以直接访问 APK assets 内的包。
归档按资源读取，包本身无需整体解压或整体载入内存。

| 配置 | 用途 |
| --- | --- |
| `RDNX_ASSET_DIR` | 提取素材目录和打包输入，默认 `assets/v1/` |
| `RDNX_RESOURCE_SOURCE` | 默认运行资源源，开发时为素材目录；桌面相对路径基于可执行文件目录 |
| `--assets SOURCE` | 启动时替换资源源，接受目录或归档路径 |

Android 默认打开 APK assets 下的 `resources.rpak`，由 Android 实现完成 JNI 初始化与 SDL 归档挂载。
Android 的 Activity / Gradle 打包及真机验证仍待接入。

## 版本化素材目录

原有 `assets/` 内容作为整理输入，使用复制生成 `assets/v1/`：

```sh
python tools/assets/prepare.py
```

```text
assets/v1/
  images/hud/       当前使用的 HUD、音符、光效和评级图像
  images/icons/     可以直接编辑的 SVG 界面图标
  images/endings/   结束动画图像
  audio/            hit.ogg、dead.ogg、no_event.ogg、intro_loop.ogg、result.ogg
  fonts/            当前使用的两套字体
  data/             布局、校准、光效和动画数据
  packages/         按包 ID 分类，songs/<歌曲ID>/ 下存放歌曲定义和素材
    index.json      内置包索引
```

原有素材文件保持原位。整理脚本按音乐包和歌曲 ID 复制歌曲目录，按运行时清单复制公共素材，并在生成的动画 JSON 中写入图像资源 URI。
`v1` 是挂载源的版本目录，游戏内的资源 URI 不包含版本号。

界面图标的 SVG 源文件位于本地素材目录。更新时保留文件名，使用 `viewBox`、白色填充或描边和透明背景。应用读入后按显示尺寸生成纹理并缓存，界面状态通过绘制颜色控制。替换后重新启动应用，归档发行版需重新打包资源。

## 按需打包

`packages/rdnx-app/resources.json` 声明公共运行时资源入口，包括字体、场地、音符、HUD、评级、音效和结束动画。
打包工具递归读取 JSON 中的 `res://` 引用，收集依赖闭包；结束动画的贴图也通过资源 URI 引用。
曲目按曲名或 `_song_…` ID 选择，自动收集封面、试听、音乐和谱面。
包内的 `packages/index.json` 只引用所选音乐包，各包的 `package.json` 只列歌曲 ID。歌曲完整定义存放在 `songs/<ID>/song.json`。

```sh
python tools/assets/pack.py --song _song_hemisphere --song _song_LastFarewell --output build/bin/resources.rpak
build/bin/rdnx --assets build/bin/resources.rpak
```

`--song` 可重复；`--all-songs` 收集全部曲目的运行时依赖。
源目录中的未引用图片、BGA 和提取过程元数据不会因为位于 `assets/v1/` 内而自动入包。
新增公共素材时更新资源入口清单；JSON 引用与所选曲目的依赖由工具展开。

包采用标准 ZIP 容器，JSON 和字体压缩，OGG、PNG 等资源直接存储。
固定文件顺序、时间戳和权限；`resource-index.json` 记录资源 URI、字节数及 SHA-256，便于检查包内容。

也可通过 CMake 选择曲目：

```sh
cmake -S . -B build "-DRDNX_PACK_SONGS=_song_hemisphere;_song_LastFarewell"
cmake --build build --target pack-assets
```

`RDNX_PACK_SONGS` 为空时使用 `RDNX_BUILTIN_PACKAGES`，默认是 `dynamix;dynamix.wave-test;dynamix.extra`。Python 仅用于开发工具与测试，运行游戏不需要 Python。

桌面发布时设置 `-DRDNX_RESOURCE_SOURCE=resources.rpak`，将包与可执行文件一起分发。
Android 将同一个包放入 APK 的 `assets/resources.rpak`。

## 定向验证

`rdnx_resources` 验证目录/压缩包读取一致性、中文资源名、独立资源流定位、SDL 归档桥接、挂载优先级及虚拟目录。
`rdnx_asset_pack` 验证依赖收集、曲库裁剪、未引用资源排除和可重复打包。
实际运行验证使用 Hemisphere 和 Last farewell 两首歌。

音乐包结构、歌曲媒体字段及外部包用法见 [音乐包与歌曲定义](music-packages.md)。所有运行时及打包 JSON 使用 2 空格缩进。
