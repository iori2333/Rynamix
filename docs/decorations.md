# 主页面装扮数据格式

`song.json` 的可选 `decorations` 字段声明单曲附带的主页面素材，全难度共用。`package.json` 使用相同的可选字段声明整包附带的素材。人物、背景、前景装饰分别选择。称号也有独立插槽，可与前景装饰同时使用。

选曲页右上角设置按钮左侧的装扮图标可打开装扮页。左侧上方是预览区，人物和其余装扮一起拖动，松手后有惯性，在预览框内反弹。左侧下方的“角色效果”显示各项血量倍率相对基础值的百分比变化。右侧各栏每行显示六项，默认折叠为一行，点栏标题展开，滑动浏览。选择即时保存。

选曲页在界面最上层显示当前装扮，四层等比缩小。拖动人物可带着四层一起移动，松手速度取最近三次拖动采样的平均值，再按原版 `level2` 刚体的线性阻尼衰减，碰到画布边缘会反弹。拖动从人物区域开始，列表在其余区域沿用原有滑动手势。

原版 `CFP_AvatorView` 将四类预制体挂在同一容器下，角色在容器原点。`titlePosition` 和 `backgroundPosition` 来自角色预制体的 `TitlePos` 和 `BackgroundPos`。前景沿用背景的 X、Y，深度取相反数。四类装扮共用场景缩放。

```json
{
  "decorations": {
    "characters": ["traveler"],
    "backgrounds": ["night-sky"],
    "foregrounds": ["lanterns"]
  }
}
```

四个类别均可省略，`titles` 使用相同结构。各类别只列装扮 ID，使用小写英文字母、数字、连字符或下划线。默认读取清单旁的 `decorations/<类别>/<ID>/decoration.json`，其中 `id` 与清单和目录一致，`name` 用于显示。所属歌曲或曲包和类别由声明位置确定。

整包导出包含包级装扮，按歌曲挑选导出包含歌曲自身的装扮。多个曲包合并时，同一类别的包级装扮 ID 必须唯一。

## 人物血量

人物的 `decoration.json` 可写入 `"health": {"max": 25, "perfect": 20, "good": -150, "miss": -10}`。四项分别是血量上限、Perfect 回血、Good 回血和 Miss 扣血相对基础值增减的整数百分比。省略的项为零。例如 `miss: -10` 表示扣除基础伤害的 90%，`good: -150` 表示 Good 会扣除基础回血量的 50%。

整理工具从原版 `_avatorlist` 读取角色技能。通用回血加成同时计入 Perfect 和 Good，各自再叠加对应判定的专属加成。游戏选项中的 CHARACTER 默认开启。开启时，Bleed 按所选人物的上限满血开局并应用判定加成。关闭时，Bleed 使用基础血量规则。

## 图片、图层与动作

静态装扮使用 `{"id": "night-sky", "name": "夜空", "image": "art.png"}`。可选的 `preview` 用作选择列表缩略图。待制作动作定义的装扮以 `images` 列出已整理的 PNG。图片路径相对于 `decoration.json`，分隔符为 `/`。

```json
{
  "id": "traveler",
  "name": "旅人",
  "preview": "thumbnail.png",
  "actions": {
    "idle": {
      "frames": [["idle-1.png", 0.25], ["idle-2.png", 0.25]],
      "loop": true,
      "edge": { "to": "hit-wall", "at": 1 }
    },
    "hit-wall": {
      "frames": [["wall-1.png", 0.2]],
      "next": "idle"
    }
  }
}
```

- `frames` 按播放顺序列出 `[图片, 停留秒数]`。`loop` 缺省为 `false`，单次动作结束后保持最后一帧。
- 首个动作默认用 `idle`，也可用 `start` 指定动作 ID 或随机候选列表。
- `edge`、`move`、`stop` 写在当前动作里，指定撞边、开始移动和停止移动时要切换到的动作。同一次接触只触发一次撞边。直接写动作 ID 表示立即切换，写 `{"to": "动作 ID", "at": 1}` 表示等待当前周期结束。`at` 也可指定周期内的其他进度。
- `next` 指定一轮结束后自动切换到的动作，也可通过 `at` 提前切换。`to` 可写成动作列表，用于随机切换。
- 身体和配件需要各自播放时，用 `layers` 从后到前排列多个 `image` 或 `actions` 对象，每层各自计时。切帧所需的对齐和透明边距在导出图片时统一处理。

原版 3.20.01 把移动状态传给 Animator 的 `Moving` 布尔值，并在启用碰撞事件的预制体上触发 `Collision`。`_avator_RabiRibi` 的身体和缎带分别使用 Animator 的两个层。身体撞边切入受击动作，缎带层同时定义了全局碰撞切换和带周期条件的状态切换。`_char_Ragnarok` 通过独立随机状态在三个动作之间切换。制作定义时以原始动作控制器和关键帧为依据。

松手速度超过原版的 1000 场景单位每秒时进入移动状态，减速到阈值以下时退出。碰撞信号在 Animator 切换消费前保留，所有层在同一帧可以读取同一个信号。带退出时间的切换在经过对应进度时判断。循环状态的 `at: 0` 在下一轮开头判断。

## 素材整理

```powershell
.venv/Scripts/python.exe tools/extract/organize_decorations.py
.venv/Scripts/python.exe tools/assets/install_package_decorations.py
.venv/Scripts/python.exe tools/assets/install_song_decorations.py
```

整理工具读取本地缓存的 `_avatorlist`，按装扮 ID 关联曲目，再沿原预制体和动画片段的引用找到图片。关联优先使用已核对的旧 ID 对照和同名 ID，其次使用忽略标点的唯一候选。输出目录为 `assets/songs/<曲目>/decorations/<类别>/<装扮 ID>/`，仅在 `assets/v1` 中存在的曲目使用其内置曲目目录。

单曲安装工具按曲包和歌曲 ID 匹配现有内置目录或外部 ZIP，更新 `song.json` 的 `decorations` 及其引用的素材，保留谱面和 BGA 等现有字段。外部 ZIP 的原件备份到 `work/`。

包级素材先导出到 `assets/package-decorations/<包 ID>/`，安装工具更新内置曲包目录或外部 ZIP 中的 `package.json` 和对应素材。整理工具的 `--packages-only` 只处理包级素材。节庆、独立商店和默认装扮归入 `dynamix`，段位称号归入 `dynamix.wave-test`。已确认联动归属的装扮随相应联动包分发。

逐曲关联依据装扮名称、原始预制体 ID 和历史奖励表交叉核对。原版活动包中的 `SongIds` 和 `AvatorIds` 分别记录包内曲目、装扮，可以核对所属包。归属待定的装扮保留在单独索引。 [历史曲目与装扮表快照](https://archive.org/details/miraheze-wiki-dynamixwiki-20261005)

已提取的动作分组保存在 `clips`，包括原动作名 `name`、采样率 `sampleRate` 和引用的 `images`。可解出的精灵关键帧以 `frames` 记录原换帧顺序和停留时间。`events` 记录原预制体启用的场景事件。`CAvatorBehavior.Update` 在选曲时以曲目 BPM ÷ 180 设置角色 Animator 的速度。

导入的 Animator 状态同样写在 `actions`。每层的 `start` 是默认状态，状态用 `clip` 引用同一装扮的原始动作名。逐帧时序转换后可用 `frames` 表达。原版的循环和非默认播放速度分别写成 `loop` 和 `speed`，负速度从最后一帧倒放，倍速取其绝对值。

- 状态上的 `transitions` 从该状态生效，层上的 `transitions` 从任意状态生效。按原有顺序记录目标 `to`、可选退出进度 `at`、条件 `when` 和混合长度 `blend`。`blend` 的单位为 `seconds` 或 `cycles`。`self: false` 禁止从目标状态切回自己。
- `when` 同时满足才切换。`["Collision", true]` 检查撞边触发器，`["Moving", true]` 与 `["Moving", false]` 对应移动状态。数值条件使用 `["Ran", "==", 2]` 这样的三元组。
- `random` 在进入状态时为指定参数取包含两端的随机整数。`after.cycles` 保留原版候选循环次数，选中次数后执行 `to` 指定的直接切换，或发出 `trigger` 指定的触发器。原控制器若引用了不存在的状态，直接切换无效。
- 多层控制器按原顺序保存到 `layers`。有额外混合设置时，使用 `additive` 和 `weight`。

`work/decorations-source-details.json` 集中保存原始预制体引用、枢轴和裁切偏移。`spriteTransforms` 按图片路径记录 `[x, y, ux, uy, vx, vy]`，即左上角和两条边的向量，Y 向下，单位为预制体场景单位。导出时依据精灵的像素密度、枢轴、裁切偏移和绘制节点的静态变换计算。含 `frames` 的动作按定义时长播放，只有 `clips.images` 的动作按现有列表顺序和采样率预览。Wave Test 的展示图由 `_parts_wavetesttitle` 的段位章和评级饰件按原层级合成，选择栏仍使用原缩略图。
