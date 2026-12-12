# 动画定义

每个主题动画文件只描述一个片段。合并后的片段有正数时长 `duration`、可选的循环开关 `loop` 和一组具名数值轨道 `tracks`。例如 `animations.flash.normal` 可以指向下面这个文件。

```json
{
  "textures": {
    "perfect": "textures/perfect.png",
    "good": "textures/good.png",
    "miss": "textures/miss.png"
  },
  "referenceWidth": 310,
  "pivot": [0.5, 1],
  "padYOffset": -148.1469,
  "judgments": {
    "perfect": {"size": [538, 881], "pianoYOffset": 101.0942, "padXOffset": 99.8942},
    "good": {"size": [542, 810], "pianoYOffset": 101.3239, "padXOffset": 101.8822},
    "miss": {"size": [470, 326], "pianoYOffset": 103.1969, "padXOffset": 100.6553}
  },
  "duration": 0.4,
  "tracks": {
    "scaleX": 1,
    "opacity": {"interpolation": "easeInQuad", "keys": [[0, 1], [0.4, 0]]}
  }
}
```

示例的宽度在动画期间保持不变，0.2 秒时仍有 75% 的不透明度，0.4 秒时结束。闪光时长不影响粒子寿命。

- 普通闪光按判定选择贴图和 `judgments` 中的同名参数。宽度为 `size[0] × 音符实际宽度 / referenceWidth × scaleX`，高度为 `size[1]`。锚点 `pivot` 从贴图左上角算起，两项范围都是 0 到 1。
- 底轨锚点对准音符中心，纵向相对判定线偏移 `pianoYOffset`。右轨相对判定线横向偏移 `padXOffset`，纵向从音符下端偏移 `padYOffset × 音符实际宽度 / referenceWidth`。左轨镜像。偏移使用游玩坐标，向右、向下为正。
- `animations.flash.mixer` 使用自己的 `textures.mixer`、`size` 和 `pivot`，以及同样的两条轨道。默认尺寸为 `[385, 448]`，锚点为 `[0.5, 0.8]`。它对准 Mixer 音符中心，宽度只随 `scaleX` 变化，Miss 时不显示。

## 继承与覆盖

`_base` 指向当前文件所在目录下的基础定义。例如主题清单中 `animations.grade.A` 指向 `animations/grade/A.json`，则下面的文件会继承 `animations/grade/_common.json`，指定本级徽章并修改发射速率和大小范围上限。

```json
{
  "_base": "_common.json",
  "textures": {"badge": "textures/A.png"},
  "emission": 12,
  "tracks": {"size": {"max": 48}}
}
```

- 对象按字段递归合并，数组和标量整体替换。`null` 删除对应字段。合并完成后校验片段，必需字段不能缺失。
- 基础文件可以继续继承，每次都以引用方的目录为起点，最多包含 16 个文件。只允许本目录或子目录中的相对路径，不允许绝对路径、反斜杠、`.`、`..` 或循环引用。
- 基础文件名可以自定。清单只需声明入口，导出 ZIP 和生成资源归档时会自动收集继承链。外部主题需要自带引用的基础文件。某个入口加载失败时，只有该项回退到内置主题。
- 默认主题的十个评级各有一个文件。各级分别声明徽章和颜色，O 级还覆盖寿命、大小、渐变和发射速率。要改动所有评级，可以编辑它们共同引用的 `_common.json`。

## 动画资源

`theme.json` 的 `animations` 按目录分组，每个入口指向一个动画 JSON。下表用点号表示嵌套层级。动画文件用 `textures` 将局部名称映射到 PNG，用 `vertices` 指向可选的网格顶点文件。素材路径相对于**声明该路径的文件**。例如 `fc.json` 继承 `base/_common.json`，后者声明的 `textures/light.png` 就在 `base/textures/` 下。

| 动画入口 | 定义中使用的贴图名 |
| --- | --- |
| `animations.notes.*` | 直接作用于已有音符部件，无独立贴图 |
| `animations.flash.normal` | `perfect`、`good`、`miss` |
| `animations.flash.mixer` | `mixer` |
| `animations.hit.*` | `particle` |
| `animations.grade.*` | `badge` 和 `particle`，分别绘制评级徽章和光效 |
| `animations.ending.*` | 由图层的 `texture` 字段引用，可自行命名 |

导出工具按合并后的引用收集贴图和网格。动画缺少所需素材或数据无效时，整个入口回退到默认主题，包括贴图、轨道和时长。

## 音符状态

在 `theme.json` 的 `animations.notes` 下为每个状态指定一个 JSON 路径。左右侧轨共用同一份定义。游戏负责移动、尺寸、判定、状态切换和移除时机。

| 入口 | 采样时间 | 默认效果 |
| --- | --- | --- |
| `approach.piano` | 底轨所有音符的接近进度 | 全程不透明 |
| `approach.sideTap`、`approach.sideHold` | 侧轨 Tap、Hold 的接近进度 | 透明度为 `0.2 + 0.8 × sqrt(t)` |
| `approach.sideChain` | 侧轨 Chain 的接近进度 | 透明度为 `sqrt(t)` |
| `exit` | Tap、Chain 越过判定线后的退场进度 | 线性淡出 |
| `holding` | 从 Hold 头部命中起算的秒数 | 仅内部纹理的绿色乘以 1.6 |
| `holdMiss` | 从 Hold 漏击或中断起算的秒数 | 整条 Hold 在 0.5 秒内线性淡出 |

接近和退场的 `duration` 固定为 1，按游玩进度采样。`holding` 和 `holdMiss` 的时长由主题以秒为单位指定，必须为正数。只有 `holding` 可以开启 `loop`。成功完成 Hold 后立即停止绘制。

`holdMiss` 最多播放 **1 秒**。系统按原始时间轴采样，在片段结束或达到上限时停止绘制。例如 2 秒的线性淡出只播放前 1 秒，透明度降到一半时便会截断。按住后中断时，内部纹理保持中断瞬间的效果，再与整条 Hold 的颜色和透明度相乘。

定义合并后只接受 `duration`、`loop` 和 `tracks`。至少填写一条轨道，可用 `opacity`（0 至 1）和 `color.r`、`color.g`、`color.b`（各 0 至 16）。这些值都是乘数，省略的分量为 1。可用常量或关键帧，不支持随机范围。插值结果限制在分量范围内。越界的关键帧、额外轨道或非法时长会使该入口回退到默认动画。

例如将 `animations.notes.holding` 指向下面的文件，按住时内部纹理的绿色会每秒增强再恢复一次。

```json
{
  "duration": 1,
  "loop": true,
  "tracks": {
    "color.g": {"interpolation": "smoothStep", "keys": [[0, 1], [0.5, 1.6], [1, 1]]}
  }
}
```

## 评级徽章

结算页和成绩摘要共用同一份评级动画。界面决定徽章的位置和显示尺寸。以下字段在默认主题的 `animations/grade/_common.json` 中声明，各等级可以单独覆盖。

| 字段 | 默认主题 | 作用 |
| --- | --- | --- |
| `referenceSize` | `540` | 用徽章显示尺寸除以参考尺寸，得到光效的缩放比例 |
| `glowOffset` | `[0, -33]` | 光效相对徽章中心的偏移，使用游玩坐标，随徽章等比缩放 |
| `glowScale` | `0.8` | 在上述比例基础上缩放发射区域和粒子大小，设为 0 可隐藏光效 |
| `textWhiteMix` | `0.55` | 成绩摘要文字从粒子起始色范围的中点向白色混合，0 保留原色，1 为白色 |
| `prewarm` | `true` | 显示前预先模拟一个最长粒子寿命，让首帧就有完整光效 |
| `blend` | `"add"` | 光效使用加法混合，可改为 `"alpha"`。省略时使用 `"alpha"` |

## 打击粒子

发射器的 `position`、`offset` 和速度分量使用向右、向下为正的坐标轴。`transform.rotation` 为四元数，粒子自身的 `rotation` 和 `spin` 轨道分别使用弧度和弧度每秒，顺时针为正。

在 `animations.hit` 引用的各份 JSON 中设置发射参数。Perfect、Good、Mixer 用 `burst` 指定单次粒子数，Hold 用 `emission` 指定每秒粒子数。两者均可填 0 至 4096。可选的 `scaleWithWidth` 默认为 `false`，开启后将数量乘以谱面的 `note.width`。单次数量向下取整。数量和速率在缩放后仍以 4096 为上限，每条 Hold 最多绘制最近的 4096 个粒子。玩家的粒子精度设置仍然生效。

| 默认动画 | 底轨 | 侧轨 | 随宽度变化 |
| --- | --- | --- | --- |
| Perfect、Good | 每次 20 | 每次 10 | 是 |
| Mixer | — | 每次 20 | 否 |
| Hold | 每秒 30 | 每秒 15 | 是 |

Perfect、Good 的可选字段 `referenceWidth` 独立于闪光。填入后，发射位置沿音符宽度方向按 `音符实际宽度 / referenceWidth` 缩放，省略时保持原分布。默认主题两者均为 310。`scaleWithWidth` 只控制数量。

底轨和 Mixer 在 `transform` 中填写 `position`、四元数 `rotation` 和可选的 `offset`。侧轨在 `pad` 中直接填写这组变换，还可以分别覆盖顶层发射参数。`position` 参与发射器的局部缩放，`offset` 使用游玩坐标单位，默认 `[0, 0]`，左轨会镜像横向偏移。例如默认 Hold 在底轨使用 `offset: [-37, 0]`，不同宽度的音符都会向左偏移 37 个单位。

Hold 的 `releaseDuration` 指定断连后继续发射和显示的秒数，范围为 0 至 30，省略时为 0。默认主题设为 0.5。成功完成 Hold 时立即停止。

## 采样规则

- 数字表示常量。曲线的 `keys` 至少有一项，时间须在 `[0, duration]` 内严格递增。第一帧之前和最后一帧之后保持端点值。
- 默认按 `linear` 线性插值。`step` 到达关键帧时切换，`easeInQuad` 按进度平方插值，`sqrt` 按进度的平方根插值，`smoothStep` 在两端平滑起停。这些模式用 `[时间, 值]`。
- `hermite` 使用 `[时间, 值, 入斜率, 出斜率]`，斜率以每单位时间的值变化量表示。
- 粒子可用 `{"min": 0.2, "max": 0.4}` 表示范围，两端也可以是曲线。采样使用粒子种子给出的固定比例，避免逐帧重新抽样。
- `loop` 默认关闭。循环时恰好到达片段末尾即回到零。装扮倒放从最后一帧开始，帧索引只允许常量或阶梯曲线。

## 时间单位与归属

| 来源 | 时间单位 | 必需轨道 |
| --- | --- | --- |
| 全局 `data/hud/background.json` | 谱面小节 | `pulse` 控制光晕强度 |
| 全局 `data/hud/side_cue.json` | 秒 | `line` 控制线条，`black` 达到 0.5 时启用黑色遮罩 |
| 主题 [`animations.notes.*`](#音符状态) | 接近和退场用进度，按住和 Miss 用秒 | 透明度和 RGB 乘数至少填写一项 |
| 主题 `animations.flash.{normal,mixer}` | 判定后经过的秒数 | `normal`、`mixer` 各有 `opacity`、`scaleX`，不可循环，最长 5 秒 |
| 主题 `animations.ending.{ap,fc,failed}` | 演出秒数 | `ap`、`fc`、`failed` 各有 `shade`、`opacity`，网格还需 `frame`。不可循环，最长 15 秒 |
| 主题 `animations.hit.*`、`animations.grade.*` | 归一化寿命 | 时长固定为 1，不循环，见下文 |
| [装扮](decorations.md#动画) | 动作秒数 | `frame` 指向 `images` 数组中的图片 |

粒子在出生时采样 `life`（秒）、`speed`、`size`、`rotation`。随生命进度采样 `sizeScale`、`spin`、`color.r/g/b/a`、`velocity.x/y/z`、`limit.x/y/z` 和 `magnitude`。分量各占一个键，例如 `color.r` 和 `color.g`。形状、发射速率、变换和速度限制开关保留在轨道外。修改粒子时可以复制默认主题中对应的完整文件。

判定线的画布坐标、背景光晕和侧轨提示由系统控制。主题动画的路径由 [theme.json](themes.md) 显式指定。

## 实时结算演出

默认主题在 `animations/ending/` 下分别提供 `ap.json`、`fc.json` 和 `failed.json`。All Perfect 与 Full Combo 继承同目录的 `_common.json`，共用 3.2 秒时间轴、背景网格和图层，只覆盖文字网格与贴图。Failed 独立使用精灵图层播放 2.4 秒。成功演出结束后仍会等待音乐播放完毕。

失败时，歌曲按实际加载的 `failed` 动画时长淡出。歌曲若已进入曲尾淡出，则继续原有淡出。歌曲先结束时，演出继续播放至片段结束，再进入成绩页。失败提示音独立播放。

下面是一个独立的失败演出文件。在主题清单的 `animations` → `ending` 对象中用 `failed` 引用它。

```json
{
  "duration": 2.4,
  "textures": {"title": "art/failed.png"},
  "tracks": {
    "shade": 0.76,
    "opacity": {"interpolation": "smoothStep", "keys": [[1.85, 1], [2.4, 0]]}
  },
  "layers": {
    "title": {
      "type": "sprite",
      "texture": "title",
      "size": [400, 80],
      "color": [1, 0.46, 0.54],
      "tracks": {"x": 960, "y": 540, "opacity": {"keys": [[0, 0], [0.36, 1]]}}
    }
  }
}
```

- `layers` 用名称标识图层，子文件可只覆盖指定图层的某个字段。按 `order` 从小到大绘制，默认值为 0，同值按图层名排序。`texture` 引用本动画的 `textures` 中的名称。`blend` 可为 `alpha`（默认）或 `add`。`color` 为 RGB 乘数，默认全白。
- 图层共用片段的秒数，可在 `tracks` 中设置 `x`、`y`、`scaleX`、`scaleY`、`rotation`（度，顺时针为正）和 `opacity`。坐标以 1920 × 1080 画布的左上角为原点，向右、向下为正。精灵用 `size` 指定宽高，`pivot` 从左上角起算，默认居中。
- `mesh` 图层通过 `geometry` 引用场景顶层 `meshes` 中的条目。每项包含 `uv`、三角形索引 `indices`、字节偏移 `offset` 和帧数 `frames`。动画文件中的 `vertices` 指向按帧、按 UV 顶点顺序排列的小端 float32 坐标对。片段的 `frame` 轨道给出从零开始的连续帧号，渲染器在相邻帧间线性插值。
- 更新原始素材时先运行 `python -m tools.extract.dynamix3.interface.extract_endings`，再运行 `python tools/assets/prepare.py --animations-only`。保留原装饰字体的小型大写字形。

## 生成与播放

从已有的 `work/asset-staging/` 运行 `python tools/assets/prepare.py --animations-only`，可更新全局动画、默认主题动画和清单。使用资源归档的构建还需重新打包。主题中的动画按完整片段加载。无法解析的覆盖项会回退到默认主题。

装扮提取工具直接将精灵的显示时长写入 `tracks.frame`。安装和打包工具读取同一份 `decoration.json`，不再转换动画格式。
