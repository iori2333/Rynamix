# 运行资源整理与分发

这里的脚本使用本地提取产物或已经准备好的运行素材。游戏读取的目录、资源 URI 和清单格式见 [运行资源](../../docs/resources.md) 与 [音乐包格式](../../docs/music-packages.md)。

## 从零初始化和最小 E2E

在干净 clone 中初始化 [构建依赖](../../README.md#构建)，创建并激活 Python 虚拟环境，然后安装统一依赖：

```sh
python -m pip install -r tools/requirements.txt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRDNX_BUILD_BGA_TOOL=ON
cmake --build build
```

以下独立素材输入不随仓库分发，运行前需要另行提供到指定位置：

- `tools/assets/authored/images/icons/` 存放 20 张 SVG 图标（含段位 `rank.svg` 和选曲 `songs.svg`）。
- `tools/assets/authored/themes/default/` 存放默认主题的 `theme.json` 和 `animations/` 下的手写动画定义。
- `tools/assets/ranks/dynamix.wave-test/`：12 个段位定义及奖励声明。

这些路径已加入 `.gitignore`，后续再完善分发方式。

[教程定义](tutorial.json) 随代码维护，包含四语标题、提示文案、起始小节及校准偏移。已有 `work/asset-staging/tutorial.json` 和 `work/asset-staging/bgm/tutorial.ogg` 时，执行 `python tools/assets/prepare.py --tutorial-only` 即可单独更新[运行时教程](../../docs/resources.md#基础教程)。

`python tools/assets/prepare.py --theme-only` 会生成完整默认主题。`theme.json` 的 `audio.effects` 和 `audio.music` 从提取目录的 `audio/` 和 `bgm/` 中按用途选取音频，`startup.logo` 使用 `images/sprites/name.png`，`icons` 的文件路径相对于 `tools/assets/authored/images/`。生成目录由主题清单指定。用 `python tools/assets/export_theme.py` 可导出完整示例 ZIP。

默认主题的 Tap、Chain、Hold 及多押变体由 [generate_notes.py](generate_notes.py) 直接绘制。完整准备和 `--theme-only` 都会按清单生成这些贴图。已有 `assets/v1/themes/default/theme.json` 时，执行 `python tools/assets/prepare.py --notes-only` 可仅重绘其中声明的音符，无需提取素材。Hold 普通态和按住态共用纹理图案与透明度，按住后从金色切换为薄荷绿。

默认主题的闪光由 `tools/assets/authored/themes/default/animations/flash/` 下的 `normal.json` 和 `mixer.json` 定义。[generate_flashes.py](generate_flashes.py) 根据两份定义中的尺寸、锚点和贴图引用绘制四种闪光。运行 `python tools/assets/prepare.py --animations-only` 可重建主题动画。

准备 FFmpeg（含 libx265）、vgmstream-cli 和 Il2CppDumper。APK 目录须包含 `base.apk`、
`split_config.arm64_v8a.apk`、`split_UnityDataAssetPack.apk`。以下命令在仓库根目录执行；Windows 的渲染器加 `.exe`：

```sh
python tools/assets/bootstrap.py --apk-dir APK_DIRECTORY --il2cppdumper IL2CPPDUMPER --vgmstream VGMSTREAM --song _song_Stardust --song _song_Nanohemu --song _song_playaday --renderer build/bin/rdnx-render-bga --bga-song _song_Surrealism --bga-preview-seconds 2 --bga-fps 30
cmake --build build --target pack-assets
ctest --test-dir build --output-on-failure --parallel 4
python -m tools.extract.dynamix3.library.test_download_bundles
python -m tools.bga.test_video
```

这个最小流程只下载指定歌曲、12 个段位引用的歌曲和相应共享依赖，使用完整公共资源清单，用 2 秒 Surrealism BGA 短片验证渲染、安装与打包，
以及三套完整结束演出，不需要已有 `assets/v1`、`bundles` 或 CDN 缓存。省略 `--song` 时提取整个曲库。
`--bga-song` 可以重复指定；未指定的 BGA 不出片。省略 `--bga-preview-seconds` 时生成完整视频。
短片清单会标记 `previewSeconds`，随后正常出片时自动重渲染，不会把验证短片作为完整视频复用。下载失败会中止流程。
Il2CppDumper 在临时副本中关闭按键等待，不修改原工具配置。

CTest 使用生成的测试归档验证挂载，无需真实素材。只验证构建时可使用[无素材构建](../../docs/development.md#无素材构建)。
原始素材版本的完整 BGA profile 回归仍需下载对应曲目的源缓存，见 [BGA 工具](../bga/README.md)。

## 初始化运行目录

```sh
python tools/assets/prepare.py
python tools/assets/zip_bundles.py
```

`prepare.py` 读取 `work/asset-staging/library.json` 和公共资源清单，将公共资源写入 `assets/v1/`，将全部曲包写入 `bundles/`。目录和包 ID 来自 `package_catalog.json`。`zip_bundles.py` 将外部包目录生成同名 ZIP，把源目录移到 `work/bundles-before-zip-*`。想在单独目录预演时，给 `prepare.py` 指定 `--output` 和 `--bundles`，并让 ZIP 工具扫描对应的曲包目录。

`prepare.py` 从 `authored/` 读取手写素材，不从已有运行目录反向读取。
`work/asset-staging/rank-packages/<包ID>/ranks.json` 声明待安装的段位，资源位于同级 `ranks/` 和 `preview/`。
重新整理已有曲包时保留其 `ranks` 与 `decorations`；有新段位提取结果时使用新的段位清单。

## 增量安装

| 想更新的内容 | 命令 |
| --- | --- |
| 曲包的 BGA 元数据与视频 | `python tools/assets/install_bga.py --song <歌曲ID>` 或 `--all-ready` |
| 只更新 BGA 有无的声明 | `python tools/assets/install_bga.py --catalog-only` |
| 包级装扮 | `python tools/assets/install_package_decorations.py` |
| 单曲装扮 | `python tools/assets/install_song_decorations.py` |

增量安装以目录或 ZIP 内已有定义为基准更新对应字段。重写 ZIP 时，旧归档留在 `work/`。更新内置资源后重新构建 APK/HAP 或生成桌面 `resources.rpak`。所有平台的曲包均通过[外部 ZIP 单独安装](../../docs/development.md#本地数据)。

## 导出单曲、曲包或运行资源

```sh
python tools/assets/song_pack.py --source bundles/dynamix.extra/songs/_song_playaday --output bundles/playaday.zip
python tools/assets/music_pack.py --package dynamix.package-013 --id dynamix.package-013 --name "Kplecraft Collection" --author Dynamix --output build/music-packages/dynamix.package-013.zip
cmake --build build --target pack-assets
```

`song_pack.py` 从解压后的单个歌曲目录收集依赖，包共享视频会随单曲导出。`music_pack.py` 可通过 `--package` 或 `--song` 选曲。整包导出包括包级装扮、段位、段位媒体与奖励，按歌曲导出只保留单曲自身的资源。合并时须保证歌曲 ID、段位 ID 和同类包级装扮 ID 各自唯一。段位中指向本次导出歌曲的引用会改用输出包 ID，其余跨包引用保持原样。

`pack-assets` 输出供游戏挂载的 `build/bin/resources.rpak`，开发者也可以直接使用 `pack.py` 指定曲目。
