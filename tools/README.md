# Rynamix 素材工具

从仓库根目录运行文档中的命令。已具备完整的本地 `assets/v1/` 和所需 `bundles/` 时，可以直接构建游戏。只有新增或更新素材时才需要对应的提取工具。

干净检出后先创建 Python 虚拟环境并执行 `python -m pip install -r tools/requirements.txt`。
另行准备 `tools/assets/authored/` 和 `tools/assets/ranks/` 素材输入。这些目录由 Git 忽略。教程文案和提示时间在 [tutorial.json](assets/tutorial.json) 中维护。
提供原版 base、ARM64、UnityDataAssetPack 三个 APK，以及 Il2CppDumper、vgmstream-cli 和 FFmpeg 后，
用 `python tools/assets/bootstrap.py --help` 查看从零初始化入口。它依次解包 APK、生成类型树、下载与提取歌曲、
重建公共资源和 12 个 Wave Test 段位、整理运行目录并打包外部曲包；指定渲染器和歌曲还可生成、安装 BGA。
[完整命令与最小 E2E](assets/README.md#从零初始化和最小-e2e)

| 任务 | 入口 |
| --- | --- |
| 从 Dynamix 3.20.01 准备歌曲、谱面和公共素材 | [3.20.01 提取流程](extract/dynamix3/README.md) |
| 从早期 Mono APK 提取谱面并与当前版本对照 | [旧版谱面工具](extract/legacy/README.md) |
| 构建本地资源、打包单曲与曲包、安装素材 | [素材与分发打包](assets/README.md) |
| 从本地场景生成和安装 BGA 视频 | [离线 BGA 工具](bga/README.md) |
| 重新生成原创打击音 | `python tools/audio/create_hitsound.py` |

原始输入、完整提取素材和转换结果放在 `work/asset-staging/`，CDN 缓存放在 `work/cdn/`。游戏公共资源与内置曲包存放在 `assets/v1/`，外部曲包存放在 `bundles/`。默认游戏主题位于 `assets/v1/themes/default/`，可用 `python tools/assets/prepare.py --theme-only` 单独生成。详见[游戏主题包](../docs/themes.md)。提取目录可保留未收录的曲目、音轨和图像。这些目录不纳入 Git。按用途更新已有资料时，优先使用增量安装脚本，避免用整套重新整理的输出覆盖已有曲包。

游戏接受的文件格式与运行行为见 [游戏文档](../docs/README.md)。

离线构建入口统一位于 `tools/CMakeLists.txt`：`assets/CMakeLists.txt` 提供 `pack-assets`、打包回归和资源夹具生成，
`bga/CMakeLists.txt` 提供可选 BGA 渲染器。Android、HarmonyOS 构建脚本调用这里的工具；游戏包负责加载和播放生成的资源。
