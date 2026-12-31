# 游戏主题包

[English](../themes.md) | 简体中文

主题格式 v1（`formatVersion: 1`，由 [`schemas/v1/theme.schema.json`](../../schemas/v1/theme.schema.json) 校验）将 `theme.json` 划分为 `audio`、`icons`、`startup`、`notes`、`layout`、`hud`、`fonts` 和 `animations`。外部主题只需声明要覆写的分组与槽位，缺失或无效槽位自动回退到内置默认主题。完整默认清单见 [tools/assets/generate/theme.json](../../tools/assets/generate/theme.json)。

`1920 × 1080` 画布上的场地几何由 `rdnx-game` 固定，判定线 `core` 的高度决定侧线、遮罩与小节辅助线的截止边界。歌曲 BGA 独立于主题。

## 安装、导入与优先级叠加主题

- **游戏内统一管理**：打开 **设置 → 曲包与主题 → 管理曲包与主题** 并切换到「主题包」页签：
  - **导入 ZIP**：点击「导入主题包…」，选择根目录包含合法 `theme.json` 的 `.zip` 压缩包（`id` 不得为保留的 `default` 或与已安装主题重复）。校验通过后后台解压至 `themes/<id>/` 并立即生效。
  - **开关与优先级覆盖**：主题支持多包叠加，按列表从上到下优先级递减（上方已启用的主题覆盖下方主题的同名槽位，未覆写或损坏的槽位逐级回退至下层已启用主题，最终回退至内置默认主题）。点击外部主题开关即可启用/停用，按住左侧手柄拖拽可实时调整优先级；内置默认主题固定位于底部且无法关闭。
  - **删除**：点击外部主题右侧删除按钮并确认即可删除；若该主题已启用会自动移出叠加栈。内置默认主题不可删除。
- **手动安装**：将主题目录或 `.zip` 放入 `themes/` 第一层（桌面默认为仓库根目录 `themes/`，可用 `RDNX_THEMES_DIR` 或 `--themes DIR` 覆盖；移动端位于应用数据目录 `themes/`）并重启。同名目录优先于 `.zip`。

已启用主题及优先级顺序持久化在 `settings.json`（`enabledThemes`、`themeOrder`）。字体、图标与音效下一帧更新，音乐在下次切曲时更新，游玩贴图与动画在下次进入游玩时更新，启动 Logo 在下次启动时更新。

## 导出主题模板

```sh
python tools/assets/export_theme.py
```

将内置默认主题导出为可编辑的 `themes/example.classic.zip`，不覆盖已有文件（可用 `--output themes/my.theme.zip` 指定输出名）。解压后修改 `id`（与目录或 ZIP 主名一致）、`name` 和 `author`，删除无需覆写的键即可。

## 最小覆写示例

`theme.json` 放在包根目录，UTF-8 编码、最大 64 KiB，所有素材使用安全相对 POSIX 路径（`/` 分隔，区分大小写，禁止绝对路径与 `..`）。

```json
{
  "formatVersion": 1,
  "id": "example.tap",
  "name": "Example Tap",
  "author": "Example",
  "version": "1.0.0",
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

## 分组与槽位

| 对象路径 | 字段 |
| --- | --- |
| `audio.effects` | `hit`、`chain`（单路径或 `{perfect, good}`）、`failed` |
| `audio.music` | `startup`、`empty`、`result`、`rankPass`、`rankFail` |
| `icons` | `settings`、`close`、`back`、`forward`、`retry`、`replay`、`play`、`pause`、`sort`、`narrow`、`mirror`、`character`、`bleed`、`accel`、`auto`、`background`、`chevronUp`、`chevronDown`、`rank`、`songs` |
| `startup` | `logo`（启动页 PNG）、可选 `background`（`#RRGGBBAA`，默认纯白 `#FFFFFFFF`） |
| `notes.tap` | `normal`、`chord` — 各含 `{left, body, right}` |
| `notes.chain` | `normal`（`{left, body, right}`）、`emblem` |
| `notes.hold` | `head`、`headChord`、`tail`（`{left, body, right}`）；`rails`、`railsChord`（`{left, right}`）；`pattern`（`{normal, holding}`）；`chordFill`；可选样式数值（`tailPivot`、`patternLength`、`patternOpacity`、`chordLength`） |
| `layout.piano` | `core` 及可选 `glow` — 各含 `{left, body, right}` |
| `layout.side` | `core` 及可选 `glow` — 各含 `{bottom, body, top}`（`bottom` 靠近底轨） |
| `layout.progress` | `core` 及可选 `glow` — 各含 `{body, head}` |
| `layout.slider` | `body`、`frame`（须等尺寸） |
| [`hud.colors`](#hud-配色) | 游玩 HUD 的逐项 `#RRGGBBAA` 配色覆写 |
| `fonts` | `text`、`title` |
| `animations.flash` | `normal`、`mixer` |
| [`animations.hit`](animations.md#粒子图层) | `perfect`、`good`、`hold`、`mixer` |
| `animations.ending` | `ap`、`fc`、`failed` |
| `animations.startup` | 可选启动页背景动画（统一动画 JSON，或设 `null` 关闭） |
| `animations.grade` | `O`、`Y`、`X`、`S`、`A`、`B`、`C`、`D`、`E`、`F` |

动画按槽位整体替换；拼接贴图与滑块图层任一部件缺失、损坏或高度/尺寸不匹配时整组回退。单张 PNG 宽高上限为 4096 像素。

## 音频、图标与启动 Logo

```json
{
  "audio": {
    "effects": {
      "hit": {
        "perfect": "samples/tap-perfect.ogg",
        "good": "samples/tap-good.ogg"
      },
      "chain": "samples/chain.ogg"
    },
    "music": { "result": "music/score.ogg" }
  },
  "icons": { "rank": "symbols/cup.svg" },
  "startup": { "logo": "brand.png", "background": "#0A121CFF" }
}
```

- 音效在选中主题时预加载，背景音乐按需加载，建议使用单逻辑流 Ogg Vorbis（打击音裁剪开头静音）。`hit`（Tap/Hold）与 `chain` 均支持单路径或 `{perfect, good}` 变种；若主题仅定义 `perfect` 或 `good` 其中之一，则该音效会同时作为两种判定的共同音效。段位 S/X/Y/O 播 `rankPass`，A–F 播 `rankFail`，游玩失败播 `effects.failed`。
- 图标采用透明背景纯白 SVG 并配置合理 `viewBox`，由控件按状态着色。
- 启动页先以 `startup.background` 填充底色（未声明时默认纯白 `#FFFFFFFF`，内置默认主题为 `#0A121CFF`），再叠加可选的主题动画 `animations.startup`（省略或设为 `null` 时不播放动画），最后居中绘制按宽度 840 逻辑单位等比缩放的 `startup.logo`。版本号与提示文字会根据背景明暗自动切换深浅色。

## HUD 配色

在 `hud.colors` 中按需覆写 `#RRGGBBAA`（`00` 全透明、`FF` 不透明），默认主题如下：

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

- `score` / `combo`：分数与连击数字；`title`：曲名或教程标题；`subtitle`：教程提示（普通谱面难度沿用系统难度色）。
- `icon` / `pauseOverlay`：暂停按钮图标与暂停遮罩。
- `topGradient` / `healthGradient`：顶部底色与 Bleed 血量渐变。
- `apGlow` / `fcGlow` / `missGlow`：底轨上方节拍光在 All Perfect、Full Combo（有 Good）及 Miss 后的配色（透明度 `00` 可隐藏）。

## 判定线、进度条与 Mixer 滑块

`layout.piano`、`layout.side` 与 `layout.progress` 各自整组加载，要求完整 `core`；`glow` 可选，声明时须提供该层全部部件且同层高度一致。默认判定线仅含白色 `core`（底轨高 7、侧轨高 5；进度条高 5、头部宽 45）。

`layout.slider.frame` 与 `layout.slider.body` 必须画布尺寸一致，绘制顺序为：打击闪光 → 外框 → 打击粒子 → 本体（左侧自动镜像）。

## 音符尺寸与 Hold 样式

音符 PNG 的 1 像素等于 `1920 × 1080` 画布上的 1 逻辑单位。`notes.hold` 内可选样式数值：

| 字段 | 默认值 | 含义与范围 |
| --- | --- | --- |
| `tailPivot` | `0.3` | 尾部锚点从贴图顶边向下比例（`0`–`1`） |
| `patternLength` | `180` | 内部填充纵向重复周期（`1`–`65536`） |
| `patternOpacity` | `0.5` | 内部填充不透明度（`0`–`1`） |
| `chordLength` | `180` | 自头部中心起算的多押高亮长度（`0`–`65536`） |

重建默认主题素材的命令见[内置主题与资源打包](../../tools/assets/README.zh-CN.md)。
