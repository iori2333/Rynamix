# 主页装扮

[English](../decorations.md) | 简体中文

从选曲或段位页右上角打开装扮页，可装备人物、背景、前景与称号，选择即时保存。人物可在预览与选曲/段位页拖动并随惯性反弹，其余装扮随人物联动。

## 在清单中声明

可在 `package.json` 声明包级装扮、`song.json` 声明单曲装扮，或在 `rank.json` 的 `rewards` 中声明段位奖励装扮：

```json
{
  "decorations": {
    "characters": ["example-character"],
    "backgrounds": ["example-background"],
    "foregrounds": ["example-foreground"],
    "titles": ["example-title"]
  }
}
```

装扮 ID 须匹配 `^[a-z0-9_-]+$`，在声明清单旁按 `decorations/<类别>/<ID>/decoration.json` 解析（Schema：[`schemas/v1/decoration.schema.json`](../../schemas/v1/decoration.schema.json)）。`id` 必填且与目录一致，可选 `name` 缺省回退到 `id`。图片路径为安全相对 POSIX 路径。

最简静态装扮只需 `{"id": "example-background", "image": "example-background.png"}`。可选 `preview` 指定缩略图，`images` 列出静态/回退图片。人物可定义 `titlePosition` 与 `backgroundPosition` 锚点（相对人物原点的 `[x, y, z]`，X 向右、Y 向下；前景取背景深度相反数）；`spriteTransforms` 按图片路径指定仿射四边形 `[x, y, ux, uy, vx, vy]`。

## 动画

```json
{
  "id": "example-character",
  "name": "示例人物",
  "preview": "example-thumbnail.png",
  "start": "idle",
  "actions": {
    "idle": {
      "images": ["example-idle-1.png", "example-idle-2.png"],
      "duration": 0.5,
      "tracks": {
        "frame": {"interpolation": "step", "keys": [[0, 0], [0.25, 1]]}
      },
      "loop": true,
      "edge": "hit-wall"
    },
    "hit-wall": {
      "images": ["example-hit-wall.png"],
      "duration": 0.2,
      "tracks": {"frame": 0},
      "next": "idle"
    }
  }
}
```

`frame` 是指向 `images` 的 0 起始整数索引[动画轨道](animations.md)（常量或 `step` 关键帧）。可选 `start` 指定初始动作（或候选列表）。人物动作播放速率随当前选中曲目 BPM 缩放。多部件人物可通过从后向前的 `layers` 数组组合多个静态图或动作层。

`edge`、`move`、`stop` 与 `next` 分别在撞边、开始拖动、停止拖动与动作结束时触发切换，可直接写目标状态名（或列表）或 `{"to": "idle", "at": 1}`。

| 字段 | 用途 |
| --- | --- |
| `clips` | 可复用具名帧片段（`name`、`images`、`duration`、`tracks.frame`、可选 `loop`） |
| `clip`、`loop`、`speed` | 引用具名片段、循环开关与播放速度（负值倒放） |
| `transitions` | 按顺序评估的状态或图层切换列表（`to`、`at`、`when`、`blend`、`self`） |
| `when` | 须全部满足的条件：`["Collision", true]`、`["Moving", false]` 或 `["Ran", "==", 2]`（支持 `==`、`!=`、`>`、`<`） |
| `blend`、`self` | 过渡融合 `[时长, "seconds" | "cycles"]`；`self: false` 禁止切回自身 |
| `random`、`after` | 入态随机整数参数范围，或在候选循环次数后切换/触发事件（`cycles`、`trigger`） |
| `additive`、`weight` | 图层附加混合开关与权重（`0`–`1`） |

## 角色效果

人物可在 `health` 中声明相对基础血量值的整数百分比修正（省略默认 `0`，`max` 须 `>= -99`）：

```json
{
  "health": { "max": 25, "perfect": 20, "good": -150, "miss": -10 }
}
```

例中 `miss: -10` 使 Miss 扣血降至基础伤害的 90%，`good: -150` 使 Good 从回血变为扣除基础回血量的一半。同时开启 **Bleed** 与 **Character** 时生效（详见[游玩选项](gameplay.md#游玩选项)）。
