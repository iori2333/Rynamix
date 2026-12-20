# 动画定义

[English](../animations.md) | 简体中文

每份主题动画文件描述一个片段（由 [`schemas/v1/animation.schema.json`](../../schemas/v1/animation.schema.json) 校验）。合并后的片段包含正数 `duration`、可选 `loop` 与具名数值轨道 `tracks`。示例 `animations.flash.normal`：

```json
{
  "textures": {
    "perfect": "textures/perfect.png",
    "good": "textures/good.png",
    "miss": "textures/miss.png"
  },
  "referenceWidth": 256,
  "pivot": [0.5, 0.875],
  "padYOffset": -128,
  "judgments": {
    "perfect": {"size": [384, 480], "pianoYOffset": 0, "padXOffset": 0},
    "good": {"size": [384, 360], "pianoYOffset": 0, "padXOffset": 0},
    "miss": {"size": [384, 184], "pianoYOffset": 0, "padXOffset": 0}
  },
  "duration": 0.4,
  "tracks": {
    "scaleX": {"interpolation": "smoothStep", "keys": [[0, 1], [0.069, 1.09], [0.4, 0.76]]},
    "opacity": {"keys": [[0, 1], [0.043, 1], [0.131, 0.66], [0.246, 0.19], [0.4, 0]]}
  }
}
```

- 普通闪光按判定选择贴图和 `judgments` 中对应项。绘制宽为 `size[0] × 音符宽 / referenceWidth × scaleX`，高为 `size[1]`。`pivot` 从左上角起算，范围为 `[0..1, 0..1]`。
- 底轨锚点对准音符中心并纵向偏移 `pianoYOffset`；右轨横向偏移 `padXOffset`、纵向从音符下端偏移 `padYOffset × 音符宽 / referenceWidth`（左轨镜像）。坐标轴向右、向下为正。
- `animations.flash.mixer` 使用 `textures.mixer`、`size`（默认 `[320, 584]`）、`pivot`（默认 `[0.5, 0.958904]`）以及相同的 `scaleX`/`opacity` 轨道，跟随 Mixer 滑块中心，仅随 `scaleX` 缩放宽度，Miss 不显示。

## 继承与覆盖

`_base` 指向同目录或子目录下的基础定义（按 RFC 7396 JSON Merge Patch 合并）：

```json
{
  "_base": "_common.json",
  "textures": {"badge": "textures/A.png"},
  "emission": 12,
  "tracks": {"size": {"max": 48}}
}
```

- 对象递归合并，数组与标量整体替换，`null` 删除键；合并完成后执行完整校验。
- 基础链最多 16 层，仅允许安全相对路径（禁止绝对路径、反斜杠、`.`、`..` 或循环）。
- 导出与打包工具自动遍历 `_base` 链并按各自声明文件解析贴图与顶点文件。任一槽位加载失败时仅该槽位回退到默认主题。

## 动画贴图绑定

每份动画在 `textures` 中声明 1 至 64 个命名 PNG，网格演出还可使用可选二进制 `vertices`。素材路径相对于**声明该路径的文件**解析。

| 动画槽位 | 必需贴图名 |
| --- | --- |
| `animations.flash.normal` | `perfect`、`good`、`miss` |
| `animations.flash.mixer` | `mixer` |
| `animations.hit.*` | `particle` |
| `animations.grade.*` | `badge`、`particle`，以及 `emitters.<name>.texture` 引用的自定义贴图键 |
| `animations.ending.*`、`animations.startup` | 由各图层的 `texture` 字段自定义引用 |

## 音符状态

音符接近、退场与漏击淡出由 `rdnx-game` 控制，外观由[主题音符贴图](themes.md)提供（`t` 为 `[0, 1]` 进度）：

| 状态 | 规则 |
| --- | --- |
| 底轨音符接近 | 保持不透明 |
| 侧轨 Tap / Hold 接近 | 透明度 `0.2 + 0.8 × sqrt(t)` |
| 侧轨 Chain 接近 | 透明度 `sqrt(t)` |
| Tap / Chain 退场 | 透明度 `1 − t` |
| Hold 头部命中 | 填充由 `notes.hold.pattern.normal` 切至 `holding`，完成后移除 |
| Hold 漏击 / 中断 | 保留当前填充并在 0.5 秒内线性淡出 |

## 评级徽章

结算页与成绩摘要共用 `animations.grade.{O,Y,X,S,A,B,C,D,E,F}`。默认主题由 [generate/grades.py](../../tools/assets/generate/grades.py) 生成 `animations/grade/_common.json` 与各等级覆盖：

| 字段 | 默认值 | 作用 |
| --- | --- | --- |
| `referenceSize` | `540` | 徽章显示尺寸除以 `referenceSize` 缩放粒子光效 |
| `glowOffset` | `[0, 0]` | 光效相对徽章中心的偏移（游玩坐标，随徽章等比缩放） |
| `glowScale` | `0.8` | 额外缩放发射区域与粒子大小，`0` 隐藏光效 |
| `textWhiteMix` | `0.55` | 摘要文字由粒子起始色中点向白色混合比例（`0`–`1`） |
| `prewarm` | `true` | 显示前预模拟一个最长寿命，使首帧即呈现完整光效 |
| `blend` | `"add"` | `"add"` 或 `"alpha"`（省略默认 `"alpha"`） |
| `emitters` | `{"motes": ...}` | 可选的附加粒子层映射（最多 16 层），每层包含 `texture`、`emission` 及粒子轨道/变换/形状字段（支持可选二维环形径向发射 `emitRadius: [min, max]`，在 XY 平面内纯向外发射），可选覆写 `order`（默认 `0`，`< 0` 在主层下方绘制）、`glowOffset`、`glowScale`、`prewarm`、`blend`、`startColor` 与 `startColorMinimum`（省略时继承徽章主层） |

## 打击粒子

发射器 `position`、`offset` 与速度向右、向下为正；`transform.rotation` 为四元数 `[x, y, z, w]`；`rotation` 与 `spin` 轨道单位为弧度与弧度/秒（顺时针为正）。

Perfect、Good、Mixer 用 `burst`（单次粒子数，`0`–`4096`），Hold 用 `emission`（每秒粒子数，`0`–`4096`）及可选 `releaseDuration`（`0`–`30` 秒，默认 `0`，默认主题 `0.5`）。可选 `scaleWithWidth`（默认 `false`）将数量乘以音符宽度（仍以 4096 为上限）。Perfect 和 Good 还支持可选 `referenceWidth`（`>= 1`，默认 `310`）沿宽度缩放发射范围。

底轨与 Mixer 变换位于 `transform`（`position`、`rotation`、可选 `offset`）；侧轨覆写位于 `pad`（相同变换字段及可选发射参数）。可选的 `emitters` 支持最多 16 个附加粒子层（每层通过 `texture` 引用 `textures` 键，并支持可选 `order`、`pad`、`startColor`/`startColorMinimum`、`referenceWidth`、`releaseDuration`，省略时继承主层）。默认打击粒子定义位于 [tools/assets/generate/animations/hit/](../../tools/assets/generate/animations/hit/)，贴图由 [generate/hits.py](../../tools/assets/generate/hits.py) 生成。

## 曲线采样规则

- 裸数字表示常量轨道。曲线对象要求非空 `keys`，时间在 `[0, duration]` 内严格递增，超出端点时钳位到首尾值。
- 插值模式：`linear`（默认）、`step`、`easeInQuad`、`sqrt`、`smoothStep` 使用 `[time, value]`，`hermite` 使用 `[time, value, inSlope, outSlope]`。
- 粒子轨道额外支持 `{"min": curve, "max": curve}`，按粒子种子固定抽样比例。
- `loop` 默认 `false`；装扮 `frame` 轨道仅支持非负整数常量或 `step` 曲线。

## 时间单位与必需轨道

| 来源 | 时间单位 | 约束与必需轨道 |
| --- | --- | --- |
| `animations.flash.{normal,mixer}` | 判定后秒数 | `scaleX`、`opacity`；`loop: false`，`0 < duration <= 5` |
| `animations.ending.{ap,fc,failed}` | 演出秒数 | `shade`、`opacity`（含网格图层时需 `frame`）；`loop: false`，`0 < duration <= 15` |
| `animations.startup` | 启动页秒数 | `shade`、`opacity`（含网格图层时需 `frame`）；支持 `loop: true`，`0 < duration <= 60` |
| `animations.hit.*`、`animations.grade.*` | 归一化寿命 | `duration: 1`、`loop: false`；需 `life`、`speed`、`size`、`rotation`、`sizeScale`、`spin`、`magnitude`、`velocity.{x,y,z}`、`limit.{x,y,z}`、`color.{r,g,b,a}` |
| [装扮动画](decorations.md#动画) | 动作秒数 | 索引 `images` 的 `frame` 轨道 |

## 实时结算演出

默认主题的 `animations/ending/{ap,fc,failed}.json` 由 [generate/endings.py](../../tools/assets/generate/endings.py) 基于 [tools/assets/generate/animations/ending/](../../tools/assets/generate/animations/ending/) 生成（`ap`/`fc` 3.2 秒，`failed` 2.4 秒）。失败时歌曲按 `failed` 时长淡出；AP/FC 演出结束后等待音乐播放完毕。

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

- `layers` 为具名对象（最多 128 层），按 `order` 升序绘制（默认 `0`，同值按名称排序）。每层支持 `blend`（`alpha`/`add`）、RGB `color` 乘数与画布坐标 `tracks`（`x`、`y`、`scaleX`、`scaleY`、顺时针角度 `rotation`、`opacity`）。
- `sprite` 图层需正尺寸 `size` 与可选 `pivot`（默认 `[0.5, 0.5]`）。
- `mesh` 图层通过 `geometry` 引用顶层 `meshes`（`uv`、三角形 `indices`、8 字节对齐 `offset` 和 `frames`），顶点取自小端 `float32` 坐标文件 `vertices`，按片段 `frame` 轨道插值。

运行 `python -m tools.assets.generate --animations-only` 可重建默认主题全部动画与清单。
