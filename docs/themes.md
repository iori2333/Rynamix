# 游戏主题包

主题格式 v1 在 `theme.json` 顶层分为 `audio`、`icons`、`startup`、`notes`、`layout`、`hud`、`fonts` 和 `animations`。只需填写要替换的分组和资源。文件名与目录可自定，游戏只加载已声明的资源。准备好资源后，可在 `assets/v1/themes/default/theme.json` 查看默认主题的声明。

**场地布局**由 `rdnx-game` 在 1920 × 1080 逻辑画布上固定。主题的 `layout` 分组指定贴图，判定线本体的厚度决定侧线、遮罩和辅助线的截止位置。节拍光晕、侧轨提示和[音符状态切换](animations.md#音符状态)由系统控制。歌曲 BGA 由曲目提供，主题不参与视频选项和播放。普通闪光和 Mixer 闪光仍由主题提供。

## 安装和切换

把主题目录或 ZIP 放在 `themes/` 第一层，重启游戏，在 **设置 → 显示 → 主题** 选择。选择会保存到设置文件的 `gameplayTheme` 字段。字体、图标和音效在下一帧切换。当前音乐继续播放，下次加载对应音乐时使用新主题。游玩贴图和演出在下次进入游玩时更新，启动 Logo 在下次启动时更新。在游戏外手动增删主题或修改文件后需要重新启动。

也可以在 **设置 → 显示 → 主题** 的下拉菜单顶部选择“导入主题包…”，通过系统文件选择器选择主题 `.zip` 压缩包。主题包根目录必须包含合法的 `theme.json`，ID 不得为保留的 `default` 或与已安装主题重复；校验失败或导入失败会在弹窗中说明原因。通过校验的压缩包会在后台解压到主题目录下以主题 ID 命名的文件夹，并立即出现在主题列表中。主题包只接受 `.zip` 压缩包，不能通过主题入口导入曲包。

在主题下拉菜单中**长按**已安装的外部主题可弹出删除确认框；确认后会从设备移除对应文件，若删除的是当前激活主题会自动切回默认主题并立即刷新界面。内置默认主题不可删除。

桌面开发版默认扫描仓库下的 `themes/`。构建时可设置 `RDNX_THEMES_DIR`，启动时可用 `--themes DIR` 临时覆盖。移动端扫描[应用数据目录](development.md#本地数据)下的 `themes/`。同名目录优先于 ZIP。

## 从默认外观开始

默认主题就是 `assets/v1/themes/default/` 下的完整目录包。其 ID `default` 保留给内置主题，外部同名包会被跳过。复制该目录到 `themes/my.theme/`，修改 `theme.json` 中的 `id` 为 `my.theme`，再设置名称和作者，即可制作新主题。可以同时删除不想覆盖的资源键和对应文件。

也可以在仓库根目录执行以下命令，将默认主题导出为 Classic 示例。工具只创建新文件，不覆盖已有主题。

```sh
python tools/assets/export_theme.py
```

生成的 `themes/example.classic.zip` 与默认主题的外观和音频相同。解压到 `themes/example.classic/` 后，可直接修改目录内的图片。若只想验证加载，可将普通 Tap 的左、中、右三张图片分别替换为对应的多押高亮图片，重启后对比普通 Tap。也可用 `--output themes/my.theme.zip` 导出另一份，再修改清单中的名称和作者。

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

`motion/light.json` 只替换普通闪光，可按判定指定尺寸和偏移，再用 `scaleX` 和 `opacity` 控制宽度和透明度。可从 `assets/v1/themes/default/animations/flash/normal.json` 开始修改，多份动画可通过 [`_base` 继承公共字段](animations.md#继承与覆盖)。

## 分组与部件

下表用点号表示嵌套层级，JSON 中每一级都写成对象。部件按名称读取，字段顺序不影响渲染。

| 对象路径 | 字段 |
| --- | --- |
| `audio.effects` | `hit` 普通打击、`chain` 连锁打击、`failed` 游玩失败 |
| `audio.music` | `startup` 启动、`empty` 空选曲列表、`result` 普通结算、`rankPass` 和 `rankFail` 段位结算 |
| `icons` | `settings`、`close`、`back`、`forward`、`retry`、`replay`、`play`、`pause`、`sort`、`narrow`、`mirror`、`character`、`bleed`、`accel`、`auto`、`background`、`chevronUp`、`chevronDown`、`rank`、`songs` |
| `startup` | `logo` 启动页 PNG |
| `notes.tap` | `normal`、`chord` 各含 `left`、`body`、`right` |
| `notes.chain` | `normal` 含 `left`、`body`、`right`，`emblem` 指向单张贴图 |
| `notes.hold` | `head`、`headChord`、`tail` 各含 `left`、`body`、`right`。两组边轨 `rails`、`railsChord` 各含 `left`、`right`。`pattern` 含 `normal`、`holding` 两张填充贴图。`chordFill` 指向多押高亮贴图 |
| `layout.piano` | 底轨判定线的 `core` 和可选的 `glow` 各含 `left`、`body`、`right` |
| `layout.side` | 侧轨判定线的 `core` 和可选的 `glow` 各含 `bottom`、`body`、`top`，其中 `bottom` 靠近底轨 |
| `layout.progress` | 进度条的 `core` 和可选的 `glow` 各含 `body`、`head` |
| `layout.slider` | Mixer 滑块的 `body` 和 `frame` |
| [`hud.colors`](#hud-配色) | 游玩界面的文字、图标、遮罩和底部节拍光配色，按字段覆盖 |
| `fonts` | `text`、`title` 分别为正文和标题字体 |
| `animations.flash` | `normal`、`mixer` |
| [`animations.hit`](animations.md#打击粒子) | `perfect`、`good`、`hold`、`mixer` |
| `animations.ending` | `ap`、`fc`、`failed` 三种[实时结算演出](animations.md#实时结算演出) |
| `animations.grade` | `O`、`Y`、`X`、`S`、`A`、`B`、`C`、`D`、`E`、`F` 各自的徽章及粒子动画 |

动画按入口整体替换。贴图和顶点文件由[动画定义](animations.md#动画资源)引用，不能在清单中单独覆盖。任一必需素材缺失时，整项动画回退到默认主题。拼接贴图缺少任一部件或图片损坏时，整组回退。每张 PNG 的宽、高各不超过 4096 像素。参见[拼接和锚点约定](resources.md#hud-贴图目录)。

## 音频、图标和启动画面

可以单独替换任意一项。以下字段可以合并到包含主题元数据的 `theme.json` 中。

```json
{
  "audio": {
    "effects": { "hit": "samples/tap.ogg" },
    "music": { "result": "music/score.ogg" }
  },
  "icons": { "rank": "symbols/cup.svg" },
  "startup": { "logo": "brand.png" }
}
```

音效在选定主题后预加载，背景音乐按需读取。建议使用 Ogg Vorbis，打击音应去掉开头的静音。播放时机、循环、淡入淡出和音量由应用控制。段位正常结算时，S、X、Y、O 级播放 `rankPass`，其余播放 `rankFail`。游玩中失败使用 `effects.failed`。歌曲、试听、段位预览和教程音乐由各自的内容提供。

图标使用透明背景的白色 SVG，设置合适的 `viewBox`，控件按状态着色。界面按显示尺寸缓存图标纹理。启动页在白色背景上居中绘制 Logo，按宽 840 个逻辑单位等比缩放。外部主题缺少某项资源或解码失败时，仅该项回退到默认主题。

## HUD 配色

在 `theme.json` 的 `hud.colors` 中填入 `#RRGGBBAA`，最后两位表示不透明度，`00` 全透明，`FF` 完全不透明。下面是默认主题的配色。外部主题只需写想改的字段，游戏对缺失或无效的颜色逐项沿用默认值。

```json
{
  "hud": {
    "colors": {
      "score": "#FFFFFFFF",
      "combo": "#FFFFFFFF",
      "title": "#EFF7FBFF",
      "subtitle": "#A3BCC9FF",
      "icon": "#EFF7FBFF",
      "topGradient": "#00000090",
      "healthGradient": "#D2182660",
      "pauseOverlay": "#00000091",
      "apGlow": "#50E5F4FF",
      "fcGlow": "#8FEDACFF",
      "missGlow": "#B45C75FF"
    }
  }
}
```

- `score` 和 `combo` 分别控制分数和连击数字。
- `title` 用于曲名或教学标题。`subtitle` 只用于教学提示，普通谱面的难度仍采用系统难度色。
- `icon` 用于暂停、继续、返回和重试图标。`pauseOverlay` 控制暂停遮罩。遮罩、返回和重试图标的不透明度会乘以当前暂停淡入进度。
- `topGradient` 和 `healthGradient` 分别指定顶部底色和血量渐变的起始颜色，向下渐隐。
- `apGlow`、`fcGlow`、`missGlow` 控制底部判定线上方的节拍光。开局和全 Perfect 时用 `apGlow`，有 Good 且没有 Miss 时用 `fcGlow`，出现 Miss 后用 `missGlow`。关闭 AP/FC 提示时始终用 `apGlow`。不透明度与系统节拍渐变相乘，`00` 可隐藏对应状态的节拍光。判定线本身的光晕仍由 `layout.piano.glow` 提供。

底部模式摘要使用系统颜色。文字排版、渐变尺寸、小节辅助线、暂停时序和按钮触控范围均由系统控制。

## 判定线和 Mixer 滑块

底轨、侧轨和进度条各自整组加载。替换其中任意一组时须提供完整本体 `core`。省略 `glow` 就只画本体，无需透明占位图。若声明光晕，则须提供该层全部部件。缺件、图片损坏或同层高度不一致时，该组整体回退到默认主题，其他组不受影响。

默认判定线只有白色本体，底轨高 7，侧轨高 5。每个像素对应一个游玩设计单位。两侧共用贴图，运行时旋转和镜像。可选光晕和本体共用判定中心，每层各用三张等高的水平 PNG。

本体的高度包含透明留边，制作时应裁到希望遮罩截止的位置。侧轨判定线、侧边遮罩和纵向小节辅助线止于底轨本体上缘，横向辅助线止于侧轨本体内缘。光晕尺寸不影响这些交界。建议让光晕的内侧颜色延伸到本体下方，避免缩放时露出背景。加载主题时先将光晕与本体拼接合成为完整判定线，左右侧轨共用一张纹理。绘制时先画两侧再画底轨。

`layout.slider.frame` 和 `layout.slider.body` 指向两张等大的透明 PNG。两层都按完整画布绘制在同一个滑块范围内，可自由安排图案。绘制顺序为打击闪光、外框、打击粒子、本体。左侧自动镜像。切分两层时可保留透明像素的原始 RGB，减轻线性过滤造成的暗边。缺图、损坏或画布尺寸不一致时两层一起回退。以上设置不改变判定位置、触摸范围或滑块行程。

## 顶部进度条

`layout.progress` 默认只有白色本体，高 5，头部宽 45，在进度点处直角收尾。进度条和判定线使用相同的[整组加载规则](#判定线和-mixer-滑块)。若提供光晕，两层均贴齐画面顶端，先画光晕再画本体。每层的 `body` 和 `head` 必须等高。

两层的 `head` 可用不同宽度，均以水平中心对准实际进度。`body` 从左边缘拉伸到同层头部左缘。超出画面的部分在两端裁切。两个头部宽度不同时，较窄一层的中段末列延伸至其头部左缘。

## 音符尺寸和 Hold 样式

音符的逻辑宽度由谱面和轨道决定。左右端、边轨和 Chain 中心图案的尺寸来自 PNG，包含透明留边。三段拼接使用相同的图片高度，左右端宽度可不同。中段拉伸到两个接缝之间。窄音符的端部可以重叠，中段宽度为负时反向绘制。超过谱面宽度的部分在音符局部坐标内裁切，左右侧轨同样适用。

音符贴图的 1 像素对应 1920 × 1080 游玩坐标系中的 1 个设计单位。例如 40 × 48 的 Tap 端部直接按 40 × 48 绘制。中段的宽度和边轨的长度由拼接位置决定。以下 Hold 样式字段均可省略，可与原有贴图路径一起填写。

| 字段 | 默认值 | 含义与范围 |
| --- | --- | --- |
| `notes.hold.tailPivot` | `0.3` | 尾部锚点从贴图顶边向下计算的比例，0 至 1 |
| `notes.hold.patternLength` | `180` | 内部纹理沿长条方向重复一次的长度，1 至 65536 |
| `notes.hold.patternOpacity` | `0.5` | 内部纹理透明度，0 至 1 |
| `notes.hold.chordLength` | `180` | 从头部中心算起的多押高亮长度，0 至 65536 |

Hold 头部命中时，内部填充从 `notes.hold.pattern.normal` 切换到 `notes.hold.pattern.holding`。两张贴图共用 `patternLength` 和 `patternOpacity`。中断时保留按住态贴图，整条 Hold 一起淡出。替换填充时需同时提供两张贴图，缺失或损坏时整组使用默认填充。

加载外部主题时，无效数值按字段回退。三段贴图高度不一致时整组回退。打包和导出工具会检查这些字段的格式与范围。

## 更新本地资源

修改判定线或进度条生成代码后，运行 `python -m tools.assets.generate.hud_strips` 重绘现有默认主题的对应贴图。从 `work/asset-staging/` 重新生成完整默认主题可用 `python -m tools.assets.generate`。仅重绘现有默认主题的音符可用 `python -m tools.assets.generate --notes-only`。仅更新动画和默认主题清单可用 `python -m tools.assets.generate --animations-only`。原版 Dynamix 主题可用 `python -m tools.extract.generate_dynamix` 提取。使用 `resources.rpak` 的构建需要重新打包。
