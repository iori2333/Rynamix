# 运行资源整理与分发

这里的脚本使用本地提取产物或已经准备好的运行素材。游戏读取的目录、资源 URI 和清单格式见 [运行资源](../../docs/resources.md) 与 [音乐包格式](../../docs/music-packages.md)。

## 初始化运行目录

```sh
python tools/assets/prepare.py
python tools/assets/zip_bundles.py
```

`prepare.py` 读取 `work/asset-staging/library.json` 和公共资源清单，将原始歌曲归入 `assets/v1/packages/` 与外部曲包目录。目录和包 ID 来自 `package_catalog.json`。`zip_bundles.py` 将外部包目录生成同名 ZIP，把源目录移到 `work/bundles-before-zip-*`。已有构建使用的内置树可能包含额外歌曲和谱面。想在单独目录预演时，给 `prepare.py` 指定 `--output` 和 `--bundles`，并让 ZIP 工具扫描对应的曲包目录。

## 增量安装

| 想更新的内容 | 命令 |
| --- | --- |
| 内置和外部曲包的 BGA 元数据与视频 | `python tools/assets/install_bga.py --song <歌曲ID>` 或 `--all-ready` |
| 只更新 BGA 有无的声明 | `python tools/assets/install_bga.py --catalog-only` |
| 包级装扮 | `python tools/assets/install_package_decorations.py` |
| 单曲装扮 | `python tools/assets/install_song_decorations.py` |

增量安装以目录或 ZIP 内已有定义为基准更新对应字段。重写 ZIP 时，旧归档留在 `work/`。更新内置资源后重新构建 APK/HAP 或生成桌面 `resources.rpak`。外部 ZIP 可单独更新。

## 导出单曲、曲包或运行资源

```sh
python tools/assets/song_pack.py --source assets/v1/packages/dynamix.extra/songs/_song_playaday --output bundles/playaday.zip
python tools/assets/music_pack.py --package dynamix.package-013 --id dynamix.package-013 --name "Kplecraft Collection" --author Dynamix --output build/music-packages/dynamix.package-013.zip
cmake --build build --target pack-assets
```

`song_pack.py` 从单个歌曲定义收集依赖，包共享视频会随单曲导出。`music_pack.py` 可通过 `--package` 或 `--song` 选曲。整包导出包括包级装扮，按歌曲导出包括单曲自身的装扮。合并多个音乐包时，相同类别的包级装扮 ID 须保持唯一。`pack-assets` 输出供游戏挂载的 `build/bin/resources.rpak`，开发者也可以直接使用 `pack.py` 指定曲目。
