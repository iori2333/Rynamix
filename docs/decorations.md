# 主页装扮

在选曲页右上角打开装扮页，选择人物、背景、前景和称号。右侧分类默认显示一行，每行六项。展开后可滑动查看，当前分类的标题会吸顶，点击即可收起。左侧显示装扮预览和角色效果，选择即时保存。人物可在预览和选曲页拖动，松手后随惯性移动并在各自范围内反弹。装扮随人物一同移动。

## 在清单中声明

在 `package.json` 声明包级装扮，或在 `song.json` 声明整首歌共用的装扮。各类别可省略，数组只列 ID。

以下装扮 ID 和图片文件名均为示例。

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

ID 可使用小写英文字母、数字、下划线和连字符。游戏从清单旁的 `decorations/<类别>/<ID>/decoration.json` 读取定义。定义必填 `id`，应和声明及目录一致。可选 `name` 用于显示，缺省时使用 ID。图片路径相对于定义文件，使用 `/`，每级路径必须是普通文件名或目录名。

静态装扮可以只写 `{"id": "example-background", "image": "example-background.png"}`。可选的 `preview` 用于选择列表缩略图，`images` 可列出装扮图片。人物可定义 `titlePosition` 和 `backgroundPosition` 锚点。两者均相对人物原点，X 向右、Y 向下，第三项为深度。前景使用背景锚点的平面位置，深度取相反数。`spriteTransforms` 可按图片路径指定 `[x, y, ux, uy, vx, vy]`，分别记录左上角和两条边向量，坐标 Y 向下。

## 段位称号

段位可在 `rank.json` 的 `rewards` 中声明评级门槛及装扮。达到门槛的称号加入装扮页，可按普通称号选择和保存。获得更高档位时，同时获得该段位已达到的所有低档位奖励。称号素材存放在对应段位目录内。 [段位奖励](music-packages.md#段位奖励)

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

`frame` 是[动画轨道](animations.md)，取值为 `images` 中从零开始的整数索引，可用常量或 `step` 关键帧。上例在 0.25 秒切到第二张图，0.5 秒时回到第一张。单次动作停在最后一帧。可选的 `start` 指定初始状态，也可提供候选列表。人物动作播放速度随当前曲目 BPM 调整。独立的身体与配件可使用 `layers`，按从后到前排列，每层支持自己的静态图片或动作。

`edge`、`move`、`stop` 和 `next` 分别表示撞边、开始移动、停止移动和动作结束时的切换。可直接写目标状态，或使用 `{"to":"idle","at":1}` 指定在当前周期进度处切换。

复杂动作还可使用以下字段：

| 字段 | 用途 |
| --- | --- |
| `clips` | 按 `name` 命名的片段，与内联动作使用相同的图片列表和轨道格式 |
| `clip`、`loop`、`speed` | 状态可引用同一装扮的帧组，可设循环与速度，负速度倒放 |
| `transitions` | 按顺序尝试状态或层的切换，`to` 是目标，`at` 是退出周期进度 |
| `when` | 条件须同时满足，如 `["Collision", true]`、`["Moving", false]`、`["Ran", "==", 2]` |
| `blend`、`self` | 混合长度可用 `seconds` 或 `cycles`，`self: false` 禁止切回同一状态 |
| `random`、`after` | 进入动作时取随机参数，或在候选循环次数后切换与触发事件 |
| `additive`、`weight` | 图层的附加混合和权重 |

## 角色效果

人物可声明 `"health": {"max": 25, "perfect": 20, "good": -150, "miss": -10}`。四项分别是血量上限、Perfect 回血、Good 回血与 Miss 扣血相对基础数值的整数百分比，省略时为 0。`max` 必须大于 -100。例中的 `miss: -10` 使一次 Miss 扣除基础伤害的 90%。`good: -150` 使一次 Good 扣除基础回血量的一半。

装扮页显示这些变化量。开启 Bleed 与 CHARACTER 时应用选中人物的效果，关闭 CHARACTER 时使用基础血量。 [玩法与血量](gameplay.md#游玩选项)
