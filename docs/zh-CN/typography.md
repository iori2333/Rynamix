# 界面字号与文字配色

[English](../typography.md) | 简体中文

全局字号与文字颜色由 [ui::Style](../../packages/rdnx-ui/include/dnx/ui/style.h) 统一管理，单位为 `1920 × 1080` 逻辑设计单位。界面使用 7 档固定字号预设与 8 种语义文字颜色。

## 七档字号

| 预设（`TextSize`） | 大小 | 典型用途 |
| --- | ---: | --- |
| `Small` | 18 | 紧凑选项值、筛选计数、难度卡标签 |
| `Caption` | 24 | 歌曲列表副行、装扮缩图名称、选项分组名、段位等级、缺曲提示、筛选/排序/元数据标签、模式摘要、HUD 难度与教程提示 |
| `Body` | 30 | 默认正文、设置项、歌曲与段位列表主行、装扮分区标题、段位关卡曲名、回放判定详情、角色修正百分比 |
| `Heading` | 36 | 开始游玩、继续等主操作按钮 |
| `Title` | 48 | 设置/装扮/结算页标题、HUD 曲名、难度卡等级与最佳成绩数字 |
| `Display` | 60 | 选曲与段位详情主标题 |
| `Score` | 120 | 成绩页主分数 |

超长曲名、段位名与最佳成绩卡按可用宽度等比缩小；游玩中分数和连击按数字格高度乘 `0.98` 计算（默认约 `94.44`），不新增字号档位。

## 文字颜色预设

| 预设 | 色值 | 用途 |
| --- | --- | --- |
| `primary` | `#EDF7FB` | 主文字（标题、列表主行、主分数、活动标签） |
| `muted` | `#97B2C0` | 次要信息（作者、副行、选项说明、分隔符、Cleared 状态） |
| `disabled` | `#708A9C` | 禁用控件与不可用难度卡 |
| `accent` | `#95EDEF` | 选中高亮、主操作强调、段位等级、Fixed 模式标记 |
| `gold` | `#FFDD99` | Perfect、All Perfect、Auto 与回放标识 |
| `success` | `#8FEDAC` | Good、Full Combo |
| `warning` | `#FF8596` | Miss、Failed、Strict、Bleed、缺曲提示与负面角色修正 |
| `onLight` | `#062A35` | 浅色强调按钮（开始游玩、继续）及浅色启动背景上的深色图文 |

业务色由各自数据源管理：

- 难度色由 [difficultyTint](../../packages/rdnx/src/game/gameplay_hud.cpp) 统一分配：`BASIC`/`CASUAL` `#66DE9C`、`NORMAL` `#63B8FF`、`HARD` `#FF6F7D`、`MEGA` `#C48FFF`，其余 `#B8C2CF`。
- 游玩 HUD 的分数、连击、曲名、副标题和图标色读取[主题 `hud.colors`](themes.md#hud-配色)；普通谱面难度仍使用系统难度色。
- 最佳成绩卡数字颜色取自对应评级动画（`textWhiteMix`）。

## 成绩页规格

[成绩页](../../packages/rdnx-ui/src/screens/results.cpp)（单曲与段位共用）使用当前主题的 `fonts.text`（正文）与 `fonts.title`（标题，缺字自动回退至正文），面板尺寸与排版由系统控制。

| 元素 | 字体 | 字号 | 颜色 |
| --- | --- | ---: | --- |
| 页眉（「演奏结算」） | 正文 | 48 | `primary` |
| 曲名 / 段位名 | 正文 | 60 | `primary`（超宽 1290 时等比缩小） |
| 作者 / 曲包 / 选中关卡曲名 | 正文 | 24 | `muted` |
| 难度与等级 | 标题 | 30 | 系统难度色 |
| 段位等级 | 标题 | 30 | `accent` |
| Failed / All Perfect / Full Combo / Cleared | 标题 | 48 / 48 / 36 / 36 | `warning` / `gold` / `success` / `muted` |
| Score 标签与分数 | 标题 | 24 / 120 | `primary` |
| Perfect / Good / Miss 标签 | 标题 | 24 | `gold` / `success` / `warning` |
| 三项判定计数 | 标题 | 48 | `primary` |
| Combo 标签与总数分母 | 标题 | 24 | `muted` |
| 最高连击数 | 标题 | 48 | `primary` |
| 底部模式摘要 | 标题 | 24 | Auto 与回放 `gold`；Mirror/Narrow/分隔符 `muted`；Fixed `accent`；Bleed 与 Strict `warning` |
| 重试 / 继续按钮 | 正文 | 30 / 36 | `primary` / `accent` 底配 `onLight` |
| 段位分曲菜单 | 正文 | 30 | 选择菜单 `primary` |

面板底色 `#07101B91`，页眉分隔线 `#CCEBF72D`，面板内分隔线 `#CCEBF723`，分数旁竖线使用 `accent`。

## 控件与新增文字规范

- 多行换行使用 `Label`，单行省略且激活/悬停滚动使用 `MarqueeLabel`，单行自动缩小完整显示使用 `FittedLabel`。
- 自绘文字时，测量与绘制使用同一个通过 `style.font(role)` 或 `style.titleFont(role)` 获取的 `render::FontView`。
- 单行对齐参考 [TextLine](../../packages/rdnx-ui/include/dnx/ui/typography.h) 以字形顶部与基线居中并预留字母下伸部裁剪空间；多行块使用固定行高避免内容变动引起抖动。
- `ModeLabels` 统一排版游玩 HUD（右对齐正文）与结算底栏（左对齐标题）的模式标记；`StatGroup` 以等分列宽和 `42` 逻辑像素行中心间距排版判定计数与角色修正。
