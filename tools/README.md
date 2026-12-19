# Rynamix 素材工具

从仓库根目录运行文档中的命令。已具备完整的本地 `assets/v1/` 和所需 `bundles/` 时，可以直接构建游戏。

干净检出后先创建 Python 虚拟环境并执行 `python -m pip install -r tools/requirements.txt`，即可直接运行 `python -m tools.assets.generate` 生成完整默认主题素材。

| 任务 | 入口 |
| --- | --- |
| 生成默认主题、导出主题 ZIP、打包曲包与 `resources.rpak` | [主题与资源打包](assets/README.md) |
| 生成并同步各平台应用图标 | `python -m tools.app_icon` |
| 重新生成默认主题打击与失败音效 | `python -m tools.assets.generate --effects-only` |

游戏公共资源与内置默认主题存放在 `assets/v1/`（`assets/v1/themes/default/` 由 `python -m tools.assets.generate` 生成），外部曲包存放在 `bundles/`，外部主题包存放在 `themes/`。这些目录不纳入 Git。

游戏接受的文件格式与运行行为见 [游戏文档](../docs/README.md)。

离线构建入口统一位于 `tools/CMakeLists.txt`：`assets/CMakeLists.txt` 提供 `pack-assets` 目标及主题生成、打包回归测试，`fixtures/CMakeLists.txt` 生成测试夹具。Android、HarmonyOS 构建脚本调用 `tools.assets.pack` 生成资源归档；游戏包负责加载和播放生成的资源。
