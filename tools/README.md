# Rynamix 素材工具

从仓库根目录运行文档中的命令。已具备完整的本地 `assets/v1/` 和所需 `bundles/` 时，可以直接构建游戏。只有新增或更新素材时才需要对应的提取工具。

干净检出后先创建 Python 虚拟环境并执行 `python -m pip install -r tools/requirements.txt`。
另行准备 `tools/assets/authored/`（主题手写输入）和 `tools/extract/ranks/`（段位定义）素材输入。这些目录由 Git 忽略。教程文案和提示时间在 [tutorial.json](extract/tutorial.json) 中维护。
提供原版 base、ARM64、UnityDataAssetPack 三个 APK，以及 Il2CppDumper、vgmstream-cli 和 FFmpeg 后，
用 `python tools/extract/bootstrap.py --help` 查看从零初始化入口。它依次解包 APK、生成类型树、下载与提取歌曲、
重建公共素材和 12 个 Wave Test 段位、生成主题、整理曲包并打包外部曲包；指定渲染器和歌曲还可生成、安装 BGA。
[完整命令与最小 E2E](extract/README.md#从零初始化和最小-e2e)

| 任务 | 入口 |
| --- | --- |
| 从 Dynamix 3.20.01 准备歌曲、谱面和公共素材 | [3.20.01 提取流程](extract/dynamix3/README.md) |
| 从早期 Mono APK 提取谱面并与当前版本对照 | [旧版谱面工具](extract/legacy/README.md) |
| 提取原版素材、整理曲包、安装装扮与打包 | [提取与曲包整理](extract/README.md) |
| 生成默认主题、导出主题 ZIP | [主题素材](assets/README.md) |
| 提取并生成原版 Dynamix 主题 | `python -m tools.extract.generate_dynamix` |
| 生成并同步各平台应用图标 | `python -m tools.app_icon` |
| 从本地场景生成和安装 BGA 视频 | [离线 BGA 工具](bga/README.md) |
| 重新生成原创打击音 | `python tools/assets/generate/create_hitsound.py` |

原始输入、完整提取素材和转换结果放在 `work/asset-staging/`，CDN 缓存放在 `work/cdn/`。游戏公共资源存放在 `assets/v1/`，所有曲包存放在 `bundles/`。内置主题位于 `assets/v1/themes/`：默认主题用 `python -m tools.assets.generate` 生成，原版 Dynamix 主题用 `python -m tools.extract.generate_dynamix` 生成。详见[游戏主题包](../docs/themes.md)。提取目录可保留未收录的曲目、音轨和图像。这些目录不纳入 Git。按用途更新已有资料时，优先使用增量安装脚本，避免用整套重新整理的输出覆盖已有曲包。

游戏接受的文件格式与运行行为见 [游戏文档](../docs/README.md)。

离线构建入口统一位于 `tools/CMakeLists.txt`：`assets/CMakeLists.txt` 注册主题生成测试，`extract/CMakeLists.txt` 提供 `pack-assets` 和打包回归，`fixtures/CMakeLists.txt` 生成测试夹具，`bga/CMakeLists.txt` 提供可选 BGA 渲染器。Android、HarmonyOS 构建脚本调用 `tools.extract.pack` 生成资源归档；游戏包负责加载和播放生成的资源。
