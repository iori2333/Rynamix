# 游玩主题包

主题格式 v1 在 `theme.json` 顶层按目录分为 `notes`、`layout`、`fonts` 和 `animations`。只需填写要替换的分组和资源。文件名与目录可自定，游戏只加载已声明的资源。准备好资源后，可在 `assets/v1/themes/default/theme.json` 查看完整键名。

**全局配置**位于 `assets/v1/data/hud/`。所有主题共用 `layout.json` 的场地几何和视觉锚点、`background.json` 的节拍光晕、`side_cue.json` 的侧轨提示。歌曲 BGA 由曲目提供，主题不参与视频选项和播放。普通闪光和 Mixer 闪光仍由主题提供。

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
  "notes": {
    "tap": {
      "normal": {
        "left": "art/west.png",
        "body": "art/middle.png",
        "right": "art/east.png"
      }
    }
  },
  "animations": {
    "flash": {
      "normal": "motion/light.json"
    }
  }
}
```

`motion/light.json` 只替换普通闪光，用 `scaleX` 和 `opacity` 控制宽度和透明度。可从 `assets/v1/themes/default/animations/flash/normal.json` 开始修改，多份动画可通过 [`_base` 继承公共字段](animations.md#继承与覆盖)。

## 分组与部件

下表用点号表示嵌套层级，JSON 中每一级都写成对象。部件按名称读取，字段顺序不影响渲染。

| 对象路径 | 字段 |
| --- | --- |
| `notes.tap` | `normal`、`chord` 各含 `left`、`body`、`right` |
| `notes.chain` | `normal` 含 `left`、`body`、`right`，`emblem` 指向单张贴图 |
| `notes.hold` | `head`、`headChord`、`tail` 各含 `left`、`body`、`right`。两组边轨 `rails`、`railsChord` 各含 `left`、`right`。`pattern`、`chordFill` 分别指向单张贴图 |
| `layout.piano` | 底轨判定线的 `left`、`body`、`right` |
| `layout.side` | 侧轨判定线的 `bottom`、`body`、`top`，其中 `bottom` 靠近底轨 |
| `layout.progress` | 进度条的 `body`、`head` |
| `layout.slider` | Mixer 滑块贴图 |
| `fonts` | `text`、`title` 分别为正文和标题字体 |
| `animations.flash` | `normal`、`mixer` |
| `animations.hit` | `perfect`、`good`、`hold`、`mixer` |
| `animations.ending` | `ap`、`fc`、`failed` 三种[实时结算演出](animations.md#实时结算演出) |
| `animations.grade` | `O`、`Y`、`X`、`S`、`A`、`B`、`C`、`D`、`E`、`F` 各自的徽章及粒子动画 |

动画按入口整体替换。贴图和顶点文件由[动画定义](animations.md#动画资源)引用，不能在清单中单独覆盖。任一必需素材缺失时，整项动画回退到默认主题。拼接贴图缺少任一部件或图片损坏时，整组回退。每张 PNG 的宽、高各不超过 4096 像素。参见[拼接和锚点约定](resources.md#hud-贴图目录)。

## 更新本地资源

从 `work/asset-staging/` 重新生成默认主题可用 `python tools/assets/prepare.py --theme-only`。仅更新动画和默认主题清单可用 `python tools/assets/prepare.py --animations-only`，该命令同时写入全局光晕和侧轨提示。使用 `resources.rpak` 的构建需要重新打包。
