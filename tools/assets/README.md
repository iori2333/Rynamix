# 内置主题与资源打包

`tools/assets/` 负责内置默认主题的生成与导出，以及运行时资源归档（`resources.rpak`）、外部曲包和独立单曲 ZIP 的打包。

## 输入素材

默认主题的清单（[generate/theme.json](generate/theme.json)）与动画配置（[generate/animations/](generate/animations/)）均随仓库维护，无需手工准备外部文件；开源字体由 [generate/font_sources.py](generate/font_sources.py) 按固定 SHA-256 自动下载并缓存至 `work/fonts/`。运行前请先按[构建说明](../../README.md#构建)准备虚拟环境和 Python 依赖。

## 默认主题

```sh
python -m tools.assets.generate
```

该命令独立生成 `assets/v1/packages/index.json` 和完整的 `assets/v1/themes/default/`。`audio.effects` 由 [generate/create_hitsound.py](generate/create_hitsound.py) 直接程序化合成，`audio.music` 仅在目标文件缺失时生成 30 秒静音占位，已有文件保持不变；图标由 [generate/icons.py](generate/icons.py) 生成。生成目录由主题清单指定。

默认主题的生成脚本统一放在 [generate](generate/) 目录。仅更新某一类资源时可使用对应开关：

| 目标 | 命令 |
| --- | --- |
| 判定线与进度条 core 贴图 | `python -m tools.assets.generate.hud_strips` |
| 图标 | `python -m tools.assets.generate --icons-only` |
| 打击与失败音效 | `python -m tools.assets.generate --effects-only` |
| 背景音乐占位 | `python -m tools.assets.generate --music-only` |
| Mixer 滑块 | `python -m tools.assets.generate --slider-only` |
| Tap、Chain、Hold 及多押变体 | `python -m tools.assets.generate --notes-only` |
| 动画与默认主题清单 | `python -m tools.assets.generate --animations-only` |
| 字体 | `python -m tools.assets.generate --fonts-only` |
| 启动 Logo | `python -m tools.assets.generate --startup-only` |

各生成器职责：

- [generate/notes.py](generate/notes.py) 直接绘制所有音符贴图。Hold 普通态和按住态共用纹理图案与透明度，按住后从浅蓝切换为更深的蓝绿色。
- [generate/flashes.py](generate/flashes.py) 根据 [generate/animations/flash/](generate/animations/flash/) 下的 `normal.json` 和 `mixer.json` 绘制闪光。普通打击粒子由 [generate/animations/hit/](generate/animations/hit/) 下的四份 JSON 定义，[generate/hits.py](generate/hits.py) 绘制软边方形贴图。
- [generate/endings.py](generate/endings.py) 根据 [generate/animations/ending/](generate/animations/ending/) 下的 `success.json`、`failed.json` 生成 `ap`、`fc`、`failed` 三段实时结算演出及贴图。
- [generate/grades.py](generate/grades.py) 绘制十个评级的 512×512 徽章与柔光底贴图，并按内置的等级配色生成评级粒子动画。A–F 仅保留外框，S、X、Y、O 逐级增强粒子、密度和亮度。
- [generate/fonts.py](generate/fonts.py) 从 `work/fonts/` 缓存的 Orbitron 与 Noto Sans SC 提取子集并写入 OFL 许可证；字体源由 [generate/font_sources.py](generate/font_sources.py) 按固定 SHA-256 校验下载。
- [generate/startup.py](generate/startup.py) 用 Orbitron SemiBold 绘制 `Rynamix` 启动 Logo。
- [generate/create_hitsound.py](generate/create_hitsound.py) 合成默认主题的 Tap/Hold、Chain 与失败提示音，由 `generate/prepare.py` 直接写入主题目录（独立运行时还会输出试听 WAV 到 `work/audio-preview/`）。
- [generate/music.py](generate/music.py) 处理缺失曲目的 30 秒静音占位。
- [generate/icons.py](generate/icons.py) 程序化生成主题 SVG 图标。
- [generate/slider.py](generate/slider.py) 绘制 Mixer 滑块本体与外框。
- [generate/hud_strips.py](generate/hud_strips.py) 生成默认主题的判定线与进度条 core 贴图。

调用 `python -m tools.assets.generate --animations-only` 可重建默认主题动画和清单。

## 导出主题

```sh
python tools/assets/export_theme.py
```

该命令把默认主题导出为可编辑的 `themes/example.classic.zip`，只创建新文件，不覆盖已有主题。若只需验证加载，可将普通 Tap 的左、中、右三张图片分别替换为对应的多押高亮图片，重启后对比普通 Tap。也可用 `--output themes/my.theme.zip` 导出另一份，再修改清单中的名称和作者。主题格式和字段说明见[游戏主题包](../../docs/themes.md)。

清单校验与主题文件收集逻辑位于 [theme.py](theme.py)，供生成器、导出工具和资源打包共用。

## 曲包与单曲打包

- `python -m tools.assets.pack`：生成运行时资源归档 `resources.rpak`（CMake `pack-assets`、Android 与 HarmonyOS 均调用该入口）。
- `python -m tools.assets.music_pack --package <包 ID> --id <目标包 ID> --name "<名称>" --author "<作者>" --output <输出.zip>`：从本地曲包或曲目集合打包外部曲包 ZIP。
- `python -m tools.assets.song_pack --source <含 song.json 的目录> --output <输出.zip>`：将单个曲目目录打包为可独立导入的单曲 ZIP。
