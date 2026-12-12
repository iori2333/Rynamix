# 游玩主题包

主题格式 v1 通过 `theme.json` 的 `resources` 对象声明素材。文件名与目录可自定，游戏只加载已声明的资源。准备好资源后，可在 `assets/v1/themes/default/theme.json` 查看完整键名。

**全局配置**位于 `assets/v1/data/hud/`。所有主题共用 `layout.json` 的场地几何和视觉锚点、`background.json` 的节拍光晕、`side_cue.json` 的侧轨提示。主题声明对应旧键也会被忽略。`animations/flash.json` 仍由主题提供。

## 安装和切换

把主题目录或 ZIP 放在 `themes/` 第一层，重启游戏，在 **设置 → 显示 → 游玩主题** 选择。选择会保存到设置文件的 `gameplayTheme` 字段，游玩资源在下次进入游玩时生效。字体和评级徽章也用于其他页面，切换后会同步更新。增删主题或修改文件后需要重新启动。

桌面开发版默认扫描仓库下的 `themes/`。构建时可设置 `RDNX_THEMES_DIR`，启动时可用 `--themes DIR` 临时覆盖。移动端扫描[应用数据目录](development.md#本地数据)下的 `themes/`。同名目录优先于 ZIP。

## 从默认外观开始

默认主题就是 `assets/v1/themes/default/` 下的完整目录包。其 ID `default` 保留给内置主题，外部同名包会被跳过。复制该目录到 `themes/my.theme/`，修改 `theme.json` 中的 `id` 为 `my.theme`，再设置名称和作者，即可制作新主题。可以同时删除不想覆盖的资源键和对应文件。

也可以在仓库根目录执行以下命令，将默认主题导出为 Classic 示例。工具只创建新文件，不覆盖已有主题。

```sh
python tools/assets/export_theme.py
```

生成的 `themes/example.classic.zip` 与默认外观相同。解压到 `themes/example.classic/` 后，可直接修改目录内的图片。若只想验证加载，可将普通 Tap 的左、中、右三张图片分别替换为对应的多押高亮图片，重启后对比普通 Tap。也可用 `--output themes/my.theme.zip` 导出另一份，再修改清单中的名称和作者。

## 最小替换示例

ZIP 根目录直接放置 `theme.json`，`id` 与目录名或去除最后一个 `.zip` 的文件名一致。清单为 UTF-8 JSON，最大 64 KiB。资源路径相对于包根目录，使用 `/` 分隔，区分大小写，不允许绝对路径和 `..`。

```json
{
  "id": "example.tap",
  "name": "Example Tap",
  "author": "Example",
  "version": "1.0.0",
  "formatVersion": 1,
  "resources": {
    "notes.tap": ["art/west.png", "art/middle.png", "art/east.png"],
    "animation.flash": "motion/light.json"
  }
}
```

`motion/light.json` 可写为 `{"duration":0.4,"mixerDuration":0.5,"endWidth":0.6}`。前两项是普通闪光和 Mixer 闪光的持续秒数，最后一项是普通闪光结束时的宽度比例。

## 资源键

| 键 | 内容 |
| --- | --- |
| `notes.*` | Tap、Chain、Hold 和多押变体，按左、中、右或左右边框排列 |
| `field.piano`、`field.side`、`field.slider` | 三段判定线和 Mixer 滑块 |
| `hud.progress` | 进度条中段、头部 |
| `effects.*`、`animation.flash`、`particles.*` | 闪光与粒子贴图、闪光参数、分类型粒子配置 |
| `ending.{ap,fc,failed}.{video,image}` | 结束演出 MP4 及视频不可用时的 PNG |
| `fonts.text`、`fonts.title` | 正文和标题字体 |
| `grade.*`、`animation.gradeO`、`animation.gradeCommon` | 评级徽章、光效贴图及粒子动画 |
| `background.video` | 可选的背景视频，仅在选择视频模式且歌曲没有 BGA 时使用。默认值为 `null` |

缺少资源时回退到默认主题。数组声明的部件按组回退。每张 PNG 的宽、高各不超过 4096 像素。参见[拼接和锚点约定](resources.md#hud-贴图目录)。

## 更新本地资源

从 `work/asset-staging/` 重新生成默认主题可用 `python tools/assets/prepare.py --theme-only`。全局 HUD 数据由完整的 `prepare.py` 流程生成。使用 `resources.rpak` 的构建需要重新打包。
