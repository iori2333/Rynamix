# 动画定义

[English](../animations.md) | 简体中文

所有主题动画（判定闪光、打击/长按粒子、评级徽章、结算演出、启动页场景）统一使用同一套**动画合成定义（Animation Composition）**，由 [`schemas/v1/animation.schema.json`](../../schemas/v1/animation.schema.json) 校验。一份定义即可在同一时间轴上任意混排 `group`、`sprite`、`sequence`、`fill`、`mesh`、`particles` 图层，并支持 `_base` 跨文件继承、文件内 `presets`/`extends` 模板复用以及 `variants` 情境变体。

## 合成文档结构

```json
{
  "duration": 0.4,
  "space": { "referenceWidth": 256 },
  "textures": {
    "perfect": "textures/perfect.png",
    "good": "textures/good.png",
    "miss": "textures/miss.png"
  },
  "layers": {
    "beam": {
      "type": "sprite",
      "channel": "flash",
      "texture": "perfect",
      "size": [384, 640],
      "pivot": [0.5, 0.875],
      "scaleWithWidth": true,
      "scale": [
        { "ease": "smooth", "keys": [[0, 1], [0.069, 1.09], [0.4, 0.76]] },
        1
      ],
      "opacity": { "keys": [[0, 1], [0.043, 1], [0.131, 0.66], [0.246, 0.19], [0.4, 0]] }
    }
  },
  "variants": {
    "good": { "layers": { "beam": { "texture": "good" } } },
    "miss": { "layers": { "beam": { "texture": "miss" } } }
  }
}
```

- `duration`（可选）：有限片段时长（秒，`0 < duration <= 60`）；纯持续型动画（如评级徽章、打击粒子）可省略。
- `loop`（默认 `false`）：循环采样开关。
- `bpm`（可选）：声明后支持 `"1b"`、`"0.5b"` 等拍号时间（按 `60 / bpm × 拍数` 换算为秒）。
- `space`（可选）：参考坐标系元信息（`size: [w, h]`、`referenceWidth` 或 `referenceSize`）。
- `opacity`（可选）：全局透明度轨道（默认 `1`）。
- `textures`（可选）：最多 64 个命名 PNG 贴图，路径相对于**声明该路径的文件**解析。
- `vertices` / `meshes`（可选）：供 `mesh` 图层使用的小端 `float32` XY 顶点缓冲与 UV/索引定义。
- `meta`（可选）：宿主扩展元信息，如评级摘要文字的 `textWhiteMix`（`0`–`1`）或显式 `textColor`。

## 继承、模板与变体

- **跨文件 `_base`**：按 RFC 7396 JSON Merge Patch 合并相对路径的基础文件（最多 16 层，仅允许安全相对路径且禁止循环）。对象递归合并，数组与标量整体替换，`null` 删除键。导出与打包工具自动遍历 `_base` 链并收集贴图与顶点缓冲。
- **文件内 `presets` / `extends`**：在顶层 `presets` 声明可复用局部图层模板，任意图层通过 `"extends": "<模板名>"` 继承并覆写差异字段，避免同一文件内大段复制粘贴。
- **情境 `variants`**：宿主按上下文自动应用的具名 RFC 7396 局部补丁：
  - `animations.flash.normal`：`perfect`、`good`、`miss`，以及侧轨可选 `pad` 与 `pad.<判定>` 覆写。
  - `animations.hit.{perfect,good,hold}`：侧轨可选 `pad` 覆写。

任一槽位加载失败时仅该槽位回退到默认主题。

## 统一图层类型

`layers` 为具名映射（1–128 层），按 `order` 升序绘制（默认 `0`，同值按名称排序）。所有图层共用可选字段：`order`、`channel`、`blend`（`"alpha"` 或 `"add"`）、`time`（`[start, end]` 存活窗口）、`pos`（`[xTrack, yTrack]`）、`scale`（单一等比轨道或 `[scaleX, scaleY]`）、`rotate`（顺时针角度）、`opacity` 与 `color`。

| 类型 | 必填字段 | 说明与可选字段 |
| --- | --- | --- |
| `group` | `layers` | 层级变换与透明/染色容器（最多嵌套 8 层） |
| `sprite` | `texture` | `size`（省略时取贴图原始尺寸）、`pivot`（默认 `[0.5, 0.5]`）、`scaleWithWidth` |
| `sequence` | `frames`（贴图键列表） | `fps`（匀速帧率）或 `frame` 轨道、`size`、`pivot`、`scaleWithWidth` |
| `fill` | — | 纯色矩形或遮罩（省略 `size` 时填充整个逻辑视口）、`pivot`、`scaleWithWidth` |
| `mesh` | `texture`、`mesh` | 每层独立的 `frame` 顶点帧插值轨道 |
| `particles` | `texture`、`emit` | `shape`、`offset`、`life`、`speed`、`direction`、`rotate3d`、`size`、`sizeOverLife`、`angle`、`spin`、`velocity`、`worldVelocity`、`drag`、`gravity`、`speedLimit`、`tint`、`color`、`alpha` |

## 粒子图层

所有粒子属性均为可选并提供合理默认值；省略 `velocity`、`drag`、`speedLimit` 即关闭对应物理项，不再需要填写无用零轨或布尔开关。角度单位全局统一为顺时针**角度（deg）**，坐标轴向右、向下为正。

- **`emit`**：`burst`（单次粒子数，`0`–`4096`）、`rate`（每秒粒子数，`0`–`4096`，可选配合 `per` 表示 `rate / per`）、`onBeat` / `beatOffset`（按拍周期触发爆发）、`release`（Hold 松手后延续秒数，`0`–`30`）、`prewarm`（在 `t = 0` 时预填充一个最长寿命的粒子，不偏移节拍/脉冲时钟）、`scaleWithWidth`（按音符宽度倍增数量）、`seed`。
- **`shape`**：
  - `{"type": "point"}`（默认）
  - `{"type": "box", "size": [w, h]}`（或 `[w, h, d]`，可选 `scaleWithWidth`、`referenceWidth`、三维盒发射随机方向权重 `randomDirection` `0`–`1`）
  - `{"type": "ring", "radius": [min, max], "outward": true}`（二维环形径向发射）
  - `{"type": "rect", "size": [w, h], "exclude": [[x, y, w, h], ...]}`（支持避让区域的二维发射场）
- **运动与外观**：`life`（默认 `1`）、`speed`（默认 `0`）、`direction`（默认 `[0, 360]`）、`size`（默认 `32`）、`sizeOverLife`（默认 `1`）、`angle`（默认 `0`）、`spin`（默认 `0`）、`velocity`（`[vx, vy]` 或 `[vx, vy, vz]`）、`worldVelocity`、`drag`（`0`–`1`）、`gravity`（向下重力加速度，单位 px/s²）、`speedLimit`（标量限速或 `[lx, ly]` 分轴限速）、`tint`（起始色或 `{"between": [c1, c2]}`）、`color`（生命周期颜色渐变）、`alpha`（生命周期透明度）。

## 轨道、颜色与程序化语义

数值轨道（`AnimationTrack`）支持丰富的精简语义：

- **常量**：`1.0`
- **随机区间**：`{"range": [0.36, 0.52]}` 或 `{"min": trackA, "max": trackB}`
- **单段补间**：`{"from": 0, "to": 1, "at": [0.1, 0.36], "ease": "outCubic"}`（省略 `at` 默认 `[0, duration]`）
- **关键帧曲线**：`{"ease": "smooth", "keys": [[0, 0], [0.25, 1, "outBack"], [1, 0]]}`（支持逐段覆盖缓动；`hermite` 使用 `[time, value, inSlope, outSlope]`）
- **缓动模式**：`linear`（默认）、`step`、`smooth`、`inQuad`、`outQuad`、`inOutQuad`、`inCubic`、`outCubic`、`inOutCubic`、`outBack`、`sqrt`、`hermite`
- **淡入淡出包络**：`{"fadeIn": 0.16, "fadeOut": 0.2, "peak": 0.8, "base": 0}`
- **周期波形**：`{"wave": "sine" | "cosine" | "triangle", "period": "4b", "amp": 0.05, "base": 1, "phase": 0, "clock": "clip" | "local"}`
- **节拍脉冲**：`{"pulse": {"every": "2b", "duty": 0.32, "attack": 0.25, "amp": 0.45, "offset": 0, "stagger": 1, "base": 0, "clock": "clip" | "local"}}`
- **表达式组合**：`{"add": [track1, track2, ...]}`、`{"mul": [track1, track2, ...]}`

颜色轨道（`ColorTrack`）支持 `#RRGGBB`、`#RRGGBBAA`、`[r, g, b]`、`[r, g, b, a]`、随机插值 `{"between": [colorA, colorB]}` 以及关键帧渐变 `{"ease": "smooth", "stops": [[0, "#FFFCF5"], [0.26, "#85F0FF"], [1, "#38D6FA"]]}`。

## 槽位契约与约束

| 槽位 | 宿主上下文与约束 |
| --- | --- |
| `animations.flash.{normal,mixer}` | 锚定于音符/滑块中心（侧轨自动旋转镜像）；`loop: false`，`0 < duration <= 5`。`normal` 自动应用 `perfect`/`good`/`miss`（及 `pad`）变体。 |
| `animations.hit.{perfect,good,hold,mixer}` | 锚定于判定/长按/滑块位置；`perfect`/`good`/`hold` 在侧轨应用 `pad` 变体。 |
| `animations.grade.{O..F}` | 居中于徽章框内，按 `bounds.w / space.referenceSize` 缩放；摘要文字色取自 `meta.textColor` 或首层粒子 `tint` 与 `meta.textWhiteMix`。 |
| `animations.ending.{ap,fc,failed}` | `1920 × 1080` 画布；`loop: false`，`0 < duration <= 15`。失败时歌曲按 `failed` 时长淡出。 |
| `animations.startup` | `1920 × 1080` 画布；推荐 `loop: true`，`duration <= 60`（或无界持续）。 |
| [装扮动画](decorations.md#动画) | 状态机动作，复用统一的 `frames`/`fps`/`frame`/`opacity`/`blend`。 |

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

运行 `python -m tools.assets.generate --animations-only` 可重建默认主题全部动画与清单。
