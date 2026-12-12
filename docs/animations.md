# 动画定义

每个主题动画文件只描述一个片段。合并后的片段有正数时长 `duration`、可选的循环开关 `loop` 和一组具名数值轨道 `tracks`。例如 `animations.flash.normal` 可以指向下面这个文件。

```json
{
  "textures": {
    "perfect": "textures/perfect.png",
    "good": "textures/good.png",
    "miss": "textures/miss.png"
  },
  "duration": 0.4,
  "tracks": {
    "scaleX": 1,
    "opacity": {"interpolation": "easeInQuad", "keys": [[0, 1], [0.4, 0]]}
  }
}
```

普通闪光保持原宽度，在 0.2 秒时仍有 75% 的不透明度，0.4 秒时结束。Mixer 闪光由 `animations.flash.mixer` 单独控制。两者的时长都不影响粒子寿命。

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
| `animations.flash.normal` | `perfect`、`good`、`miss` |
| `animations.flash.mixer` | `mixer` |
| `animations.hit.*` | `particle` |
| `animations.grade.*` | `badge` 和 `particle`，分别绘制评级徽章和光效 |
| `animations.ending.*` | 由图层的 `texture` 字段引用，可自行命名 |

导出工具按合并后的引用收集贴图和网格。动画缺少所需素材或数据无效时，整个入口回退到默认主题，包括贴图、轨道和时长。

## 采样规则

- 数字表示常量。曲线的 `keys` 至少有一项，时间须在 `[0, duration]` 内严格递增。第一帧之前和最后一帧之后保持端点值。
- 默认按 `linear` 线性插值。`step` 到达关键帧时切换，`easeInQuad` 按进度平方插值，`smoothStep` 在两端平滑起停。这四种模式用 `[时间, 值]`。
- `hermite` 使用 `[时间, 值, 入斜率, 出斜率]`，斜率以每单位时间的值变化量表示。
- 粒子可用 `{"min": 0.2, "max": 0.4}` 表示范围，两端也可以是曲线。采样使用粒子种子给出的固定比例，避免逐帧重新抽样。
- `loop` 默认关闭。循环时恰好到达片段末尾即回到零。装扮倒放从最后一帧开始，帧索引只允许常量或阶梯曲线。

## 时间单位与归属

| 来源 | 时间单位 | 必需轨道 |
| --- | --- | --- |
| 全局 `data/hud/background.json` | 谱面小节 | `pulse` 控制光晕强度 |
| 全局 `data/hud/side_cue.json` | 秒 | `line` 控制线条，`black` 达到 0.5 时启用黑色遮罩 |
| 主题 `animations.flash.{normal,mixer}` | 判定后经过的秒数 | `normal`、`mixer` 各有 `opacity`、`scaleX`，不可循环，最长 5 秒 |
| 主题 `animations.ending.{ap,fc,failed}` | 演出秒数 | `ap`、`fc`、`failed` 各有 `shade`、`opacity`，网格还需 `frame`。不可循环，最长 15 秒 |
| 主题 `animations.hit.*`、`animations.grade.*` | 归一化寿命 | 时长固定为 1，不循环，见下文 |
| [装扮](decorations.md#动画) | 动作秒数 | `frame` 指向 `images` 数组中的图片 |

粒子在出生时采样 `life`（秒）、`speed`、`size`、`rotation`。随生命进度采样 `sizeScale`、`spin`、`color.r/g/b/a`、`velocity.x/y/z`、`limit.x/y/z` 和 `magnitude`。分量各占一个键，例如 `color.r` 和 `color.g`。形状、发射速率、变换和速度限制开关保留在轨道外。修改粒子时可以复制默认主题中对应的完整文件。

全局布局、光晕和侧轨提示无法通过主题覆盖。主题动画的路径由 [theme.json](themes.md) 显式指定。

## 实时结算演出

默认主题在 `animations/ending/` 下分别提供 `ap.json`、`fc.json` 和 `failed.json`。All Perfect 与 Full Combo 继承同目录的 `_common.json`，共用 3.2 秒时间轴、背景网格和图层，只覆盖文字网格与贴图。Failed 独立使用精灵图层播放 2.4 秒。成功演出结束后仍会等待音乐播放完毕。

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
      "tracks": {"opacity": {"keys": [[0, 0], [0.36, 1]]}}
    }
  }
}
```

- `layers` 用名称标识图层，子文件可只覆盖指定图层的某个字段。按 `order` 从小到大绘制，默认值为 0，同值按图层名排序。`texture` 引用本动画的 `textures` 中的名称。`blend` 可为 `alpha`（默认）或 `add`。`color` 为 RGB 乘数，默认全白。
- 图层共用片段的秒数，可在 `tracks` 中设置 `x`、`y`、`scaleX`、`scaleY`、`rotation`（度）和 `opacity`。坐标以 1920 × 1080 的中心为原点，向右、向上为正。精灵用 `size` 指定宽高，`pivot` 从左下角起算，默认居中。
- `mesh` 图层通过 `geometry` 引用场景顶层 `meshes` 中的条目。每项包含 `uv`、三角形索引 `indices`、字节偏移 `offset` 和帧数 `frames`。动画文件中的 `vertices` 指向按帧、按 UV 顶点顺序排列的小端 float32 坐标对。片段的 `frame` 轨道给出从零开始的连续帧号，渲染器在相邻帧间线性插值。
- 更新原始素材时先运行 `python -m tools.extract.dynamix3.interface.extract_endings`，再运行 `python tools/assets/prepare.py --animations-only`。保留原装饰字体的小型大写字形。

## 生成与播放

从已有的 `work/asset-staging/` 运行 `python tools/assets/prepare.py --animations-only`，可更新全局动画、默认主题动画和清单。使用资源归档的构建还需重新打包。主题中的动画按完整片段加载。无法解析的覆盖项会回退到默认主题。

装扮提取工具直接将精灵的显示时长写入 `tracks.frame`。安装和打包工具读取同一份 `decoration.json`，不再转换动画格式。
