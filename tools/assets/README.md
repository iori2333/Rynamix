# 内置主题生成与导出

`tools/assets/` 只负责内置游戏主题（默认主题和原版 Dynamix 主题）的生成与导出，不处理曲包、教程或 BGA。原版游戏/CDN 素材提取和曲包整理见 [tools/extract](../extract/README.md)，BGA 视频转换、渲染与安装见 [tools/bga](../bga/README.md)。

## 输入素材

主题脚本从 `work/asset-staging/` 读取原版提取结果，原始 APK 提取步骤见 [Dynamix 3.20.01 提取流程](../extract/dynamix3/README.md)。另外需要以下不入库的手写输入：

- `tools/assets/authored/themes/default/`：默认主题的 `theme.json`、闪光/粒子/结演动画定义和结演时间轴。
- `tools/assets/authored/images/hud/notes/`：Dynamix 主题的多押音符覆盖贴图。

这些路径已加入 `.gitignore`。默认主题的图标唯一来源是 [generate_default/icons](generate_default/icons/)。运行前请先按[构建说明](../../README.md#构建)准备虚拟环境和 Python 依赖。

## 默认主题

```sh
python tools/assets/prepare.py
```

该命令从提取目录和 `authored/` 生成完整的 `assets/v1/themes/default/`。`audio.effects` 从 `work/asset-staging/audio/` 复制原版打击音效，`audio.music` 仅在目标文件缺失时生成 30 秒静音占位，已有文件保持不变；图标从 [generate_default/icons](generate_default/icons/) 复制。生成目录由主题清单指定。

默认主题的生成脚本统一放在 [generate_default](generate_default/) 目录。仅更新某一类资源时可使用对应开关：

| 目标 | 命令 |
| --- | --- |
| 判定线与进度条 core 贴图 | `python -m tools.assets.generate_default.hud_strips` |
| 图标 | `python tools/assets/prepare.py --icons-only` |
| 背景音乐占位 | `python tools/assets/prepare.py --music-only` |
| Mixer 滑块 | `python tools/assets/prepare.py --slider-only` |
| Tap、Chain、Hold 及多押变体 | `python tools/assets/prepare.py --notes-only` |
| 动画与默认主题清单 | `python tools/assets/prepare.py --animations-only` |
| 字体 | `python tools/assets/prepare.py --fonts-only` |
| 启动 Logo | `python tools/assets/prepare.py --startup-only` |

各生成器职责：

- [generate_default/notes.py](generate_default/notes.py) 直接绘制所有音符贴图。Hold 普通态和按住态共用纹理图案与透明度，按住后从浅蓝切换为更深的蓝绿色。
- [generate_default/flashes.py](generate_default/flashes.py) 根据 `authored/themes/default/animations/flash/` 下的 `normal.json` 和 `mixer.json` 绘制闪光。普通打击粒子由 `authored/themes/default/animations/hit/` 下的四份 JSON 定义，[generate_default/hits.py](generate_default/hits.py) 绘制软边方形贴图。
- [generate_default/endings.py](generate_default/endings.py) 根据 `authored/themes/default/animations/ending/` 下的 `success.json`、`failed.json` 生成 `ap`、`fc`、`failed` 三段实时结算演出及贴图。
- [generate_default/grades.py](generate_default/grades.py) 绘制十个评级的 512×512 徽章与柔光底贴图，并读取 `work/asset-staging/hud/grade/` 的等级配色生成评级粒子动画。A–F 仅保留外框，S、X、Y、O 逐级增强粒子、密度和亮度。
- [generate_default/fonts.py](generate_default/fonts.py) 从 `work/fonts/` 缓存的 Orbitron 与 Noto Sans SC 提取子集并写入 OFL 许可证；字体源由 [generate_default/font_sources.py](generate_default/font_sources.py) 按固定 SHA-256 校验下载。
- [generate_default/startup.py](generate_default/startup.py) 用 Orbitron SemiBold 绘制 `Rynamix` 启动 Logo。
- [generate_default/create_hitsound.py](generate_default/create_hitsound.py) 生成默认主题的 Tap/Hold、Chain 与失败提示音，只写入 `work/asset-staging/audio/`；由 `prepare.py` 复制到主题目录。
- [generate_default/music.py](generate_default/music.py) 处理缺失曲目的 30 秒静音占位。
- [generate_default/icons.py](generate_default/icons.py) 复制主题 SVG 图标。
- [generate_default/slider.py](generate_default/slider.py) 绘制 Mixer 滑块本体与外框。
- [generate_default/hud_strips.py](generate_default/hud_strips.py) 生成默认主题的判定线与进度条 core 贴图。

调用 `python tools/assets/prepare.py --animations-only` 可重建默认主题动画和清单。

## 原版 Dynamix 主题

```sh
python tools/assets/prepare.py --dynamix-only
# 或
python -m tools.assets.generate_dynamix
```

脚本从 `work/asset-staging/` 和 `authored/` 生成完整的 `assets/v1/themes/dynamix/`：判定线、进度条和滑块层由 [generate_dynamix/layout.py](generate_dynamix/layout.py) 重绘；音符优先使用 `authored/images/hud/notes/` 的多押覆盖，Hold 按住态贴图由普通态的绿色通道乘以 1.6 生成；闪光、粒子、评级和结束演出由提取数据转换并从 `authored/themes/default/animations/ending/` 读取结演时间轴；字体、启动图、音乐和失败音效从提取目录复制。主题清单由 [generate_dynamix/theme.py](generate_dynamix/theme.py) 生成。运行该脚本前需先完成原版素材提取（见 [提取流程](../extract/dynamix3/README.md)）。

## 导出主题

```sh
python tools/assets/export_theme.py
```

该命令把默认主题导出为可编辑的 `themes/example.classic.zip`，只创建新文件，不覆盖已有主题。若只需验证加载，可将普通 Tap 的左、中、右三张图片分别替换为对应的多押高亮图片，重启后对比普通 Tap。也可用 `--output themes/my.theme.zip` 导出另一份，再修改清单中的名称和作者。主题格式和字段说明见[游戏主题包](../../docs/themes.md)。

清单校验与主题文件收集逻辑位于 [theme.py](theme.py)，供生成器、导出工具和资源打包共用。
