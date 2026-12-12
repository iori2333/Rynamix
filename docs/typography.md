# 界面字号与文字配色

全局字号和颜色在 [ui.h](../packages/rdnx-app/include/dnx/ui.h) 的 `ui::type` 与 `ui::ink` 中定义。以下对照以 `37a9e68` 为调整前版本，单位为 1920 × 1080 画布的设计单位。固定字号从 17 档收敛到 7 档，其中成绩页从 10 档收敛到 6 档。

## 成绩页逐项对照

[成绩页](../packages/rdnx-app/src/game/stage_results.cpp)与段位成绩共用布局。下表中“正文”和“标题”对应主题已有的 `fonts.text` 和 `fonts.title` 字体文件，标题字体缺字时使用正文补字。字号、配色、面板位置和大小由系统管理，主题清单没有成绩面板样式字段。

| 位置 | 字体 | 原字号 → 现字号 | 原文字色 → 现用色 |
| --- | --- | --- | --- |
| 顶部“演奏结算” | 正文 | 36 → 36 | `#EDF7FB` → 主色 |
| 曲名、段位名 | 正文 | 54 → 60 | `#EDF7FB` → 主色，超出 1290 宽度时缩小 |
| 作者、曲包、选中关卡曲名 | 正文 | 27 → 24 | `#97B2C0` → 次色 |
| 难度和等级 | 标题 | 33 → 30 | 沿用难度色 |
| Rank 等级 | 标题 | 33 → 30 | `#95EDEF` → 强调色 |
| Failed | 标题 | 54 → 48 | `#FF788D` → 警示红，同 Miss |
| All Perfect | 标题 | 54 → 48 | `#FFDC91` → 金色，同 Perfect |
| Full Combo | 标题 | 36 → 36 | `#99F2CB` → 成功绿，同 Good |
| Cleared | 标题 | 36 → 36 | `#97B2C0` → 次色 |
| Score 标签 | 标题 | 22.5 → 24 | `#EDF7FB` → 主色 |
| 分数、段位总分 | 标题 | 123 → 120 | `#EDF7FB` → 主色 |
| Perfect、Good、Miss 标签 | 标题 | 22.5 → 24 | 金色、成功绿、警示红，沿用判定色 |
| 三项判定计数 | 标题 | 52.5 → 48 | `#EDF7FB` → 主色 |
| Combo 标签、总数分母 | 标题 | 24、21 → 24 | `#97B2C0` → 次色 |
| 最高连击 | 标题 | 48 → 48 | `#EDF7FB` → 主色 |
| 底部模式摘要 | 标题 | 24 → 24 | Auto 和回放用金色，Mirror、Narrow 和分隔符用次色，Fixed 用强调色，Bleed 和 Strict 用警示红 |
| 重试、继续 | 正文 | 33 → 30 | 主色、强调色 |
| 段位关卡弹窗 | 正文 | 24 → 24 | `#DBF2F5`、`#92ECEB` → 主色、强调色 |

面板底色 `#07101B91`、页头分隔线 `#CCEBF72D`、面板内分隔线 `#CCEBF723` 保持原样，末两位为透明度。分数旁的竖线使用强调色。评级徽章继续读取评级动画，面板上的分数使用主色。

## 七档字号

| 预设 | 大小 | 其他页面的归并情况 |
| --- | ---: | --- |
| `small` | 18 | 选项值 15、筛选计数 18、难度卡名称 19.5 |
| `caption` | 24 | 歌曲列表副行、装扮缩略图名称和选项分组名 21，段位列表等级、缺曲提示和装扮效果标签 22.5，筛选、排序、元数据和模式摘要 24，HUD 难度和教学提示 27 |
| `body` | 30 | 装扮分区、段位关卡曲名 27，默认正文、设置项、歌曲和段位列表主行 30，回放判定详情和装扮百分比 33 |
| `heading` | 36 | 开始游玩按钮 36 |
| `title` | 48 | HUD 曲名 42、难度卡等级和最佳成绩数字 45、设置和装扮页标题 48 |
| `display` | 60 | 选曲、段位详情主标题 63 |
| `score` | 120 | 仅用于成绩页主分数 |

曲名、最佳成绩卡按可用宽度缩小。游玩中的分数和连击仍按数字格高度乘 0.98 计算，默认约 94.44。这些运行时计算结果不增加字号档位。

## 文字颜色

| 预设 | 色值 | 用途与归并示例 |
| --- | --- | --- |
| `primary` | `#EDF7FB` | 主文字。合并列表白 `#EEF4F9`、筛选白 `#DBF2F5`、排序白 `#E1F1F7` 和原 ImGui 正文色 |
| `muted` | `#97B2C0` | 次要信息。合并列表灰 `#A2B4C3`、装扮灰 `#9CB2C1`、选项说明灰 `#91A6B4` 和筛选计数灰 `#A4C0CC` |
| `disabled` | `#708A9C` | 禁用文字。不可用难度卡使用同色，保留原有分层透明度 |
| `accent` | `#95EDEF` | 选中项和主要操作。合并筛选青 `#92ECEB` 和选项青 `#9EEFE9` |
| `gold` | `#FFDD99` | Perfect、All Perfect、自动游玩和回放标识 |
| `success` | `#8FEDAC` | Good、Full Combo |
| `warning` | `#FF8596` | Miss、Failed、Strict、Bleed、缺曲和负面效果，合并选项红 `#FF828B` |
| `onLight` | `#062A35` | 浅色背景上的文字，用于启动提示和开始游玩按钮 |

以下颜色由各自的数据来源管理。

- 难度由 [difficultyColor](../packages/rdnx-app/src/render/ui_widgets.cpp) 统一选色。BASIC（含 CASUAL）为 `#66DE9C`，NORMAL 为 `#63B8FF`，HARD 为 `#FF6F7D`，MEGA 为 `#C48FFF`，其他难度为 `#B8C2CF`。
- [游玩 HUD](themes.md#hud-配色) 的分数、连击、曲名、教学提示继续读取主题设定。普通谱面难度仍使用系统难度色。
- 最佳成绩卡的数字颜色跟随评级动画。控件背景、图标悬停层、渐变和遮罩不属于文字预设。

## 控件与面板

自绘卡片、按钮、面板、分隔线和搜索框的颜色集中在 [`ui::surface`](../packages/rdnx-app/include/dnx/ui.h)。同一颜色的不同透明度用 `ui::withAlpha` 派生。弹窗和透明子窗口共用 [ImGui 全局样式](../packages/rdnx-app/src/game/interface.cpp)，设置页下拉框沿用选曲和成绩页的弹窗底色。

## 添加新文字

优先选择已有字号和语义颜色。需要自行测量并绘制时，用 [ui::TextStyle](../packages/rdnx-app/include/dnx/ui_text.h) 同时指定字号、颜色和字形。它在使用时解析字体，切换主题后不保留旧字体指针。

```cpp
constexpr ui::TextStyle title{ui::type::display};
const auto fitted = title.fit(name, availableWidth);
const auto bounds = fitted.bounds(name);
fitted.draw(draw, left, bounds.centeredY(center), name);
```

`fit`、`bounds` 和 `draw` 接收设计单位。直接使用 ImGui 时，`PushFont` 传预设原值，`AddText` 的字号使用 `ui::unit` 缩放一次。
