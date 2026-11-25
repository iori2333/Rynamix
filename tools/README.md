# Rynamix 素材工具

从仓库根目录运行文档中的命令。已具备完整的本地 `assets/v1/` 和所需 `bundles/` 时，可以直接构建游戏。只有新增或更新素材时才需要对应的提取工具。

| 任务 | 入口 |
| --- | --- |
| 从 Dynamix 3.20.01 准备歌曲、谱面和公共素材 | [3.20.01 提取流程](extract/dynamix3/README.md) |
| 从早期 Mono APK 提取谱面并与当前版本对照 | [旧版谱面工具](extract/legacy/README.md) |
| 构建本地资源、打包单曲与曲包、安装素材 | [素材与分发打包](assets/README.md) |
| 从本地场景生成和安装 BGA 视频 | [离线 BGA 工具](bga/README.md) |
| 重新生成原创打击音 | `python tools/audio/create_hitsound.py` |

原始输入、完整提取素材和转换结果放在 `work/asset-staging/`，CDN 缓存放在 `work/cdn/`。游戏公共资源与内置曲包存放在 `assets/v1/`，外部曲包存放在 `bundles/`。提取目录可保留未收录的曲目、音轨和图像。这些目录不纳入 Git。按用途更新已有资料时，优先使用增量安装脚本，避免用整套重新整理的输出覆盖已有曲包。

游戏接受的文件格式与运行行为见 [游戏文档](../docs/README.md)。
