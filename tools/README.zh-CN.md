# Rynamix 素材工具

[English](README.md) | 简体中文

从仓库根目录运行文档中的命令。已具备完整的本地 `assets/v1/`（以及所需的外部 `bundles/`）时，可以直接构建并运行游戏。

干净检出后，先创建 Python 虚拟环境并执行 `python -m pip install -r tools/requirements.txt`，再执行 `python -m tools.assets.generate` 即可生成完整的默认主题素材与空曲包索引。

| 任务 | 入口 |
| --- | --- |
| 生成默认主题、导出主题 ZIP、打包 `resources.rpak` / 曲包 / 独立单曲 | [内置主题与资源打包](assets/README.zh-CN.md) |
| 生成并同步各平台应用图标 | `python -m tools.app_icon` |
| 重新生成默认主题打击与失败音效 | `python -m tools.assets.generate --effects-only` |

游戏公共资源与内置默认主题存放在 `assets/v1/`（`assets/v1/themes/default/` 由 `python -m tools.assets.generate` 生成），外部曲包存放在 `bundles/`，外部主题包存放在 `themes/`。这些目录不纳入 Git。

游戏接受的文件格式、JSON Schema 与运行行为见[项目文档](../docs/zh-CN/README.md)。

离线工具的构建入口统一位于 `tools/CMakeLists.txt`：`tools/assets/CMakeLists.txt` 提供 `pack-assets` 目标以及 `rdnx_theme_assets`、`rdnx_asset_pack`、`rdnx_json_schemas` 回归测试，`tools/fixtures/CMakeLists.txt` 生成测试夹具。桌面 `pack-assets`、Android Gradle 和 HarmonyOS `build.sh` 均调用 `tools.assets.pack` 生成 `resources.rpak`。
