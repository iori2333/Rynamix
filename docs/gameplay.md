# Dynamix 玩法 / 判定 / 计分机制

全部结论来自 3.20.01 的 IL2CPP（`libil2cpp.so` + `global-metadata.dat`）反汇编，
数值都是直接读指令里的立即数或 rodata 字面量，不是推测。

## 一、谱面数据的时间单位

这是理解后面一切的前提，也是最容易搞错的地方。

| 字段 | 位置 | 含义 |
|---|---|---|
| `CMapAsset.m_barPerMin` | +0x28 | **每分钟小节数**，等于 `BPM / 4`（4/4 拍） |
| `CMapAsset.m_timeOffset` | +0x2C | 谱面相对音频的偏移（秒） |
| `CNote.m_time` | +0x18 | **小节号**，不是秒、不是毫秒 |
| `CMapAsset.m_notes` | +0x40 | 主音符表（另有 `m_notesLeft` +0x48 / `m_notesRight` +0x50） |

验证：Cosmic Pulse 的 `song.json.bpm` = 155，谱面 `barPerMin` = 38.75 = 155/4；
最后一个音符在第 98 小节，`98 / 38.75 × 60 = 151.74 s`，音频 153.21 s，
差的 1.5 s 是尾奏。对得上。

导出到 `assets/songs/*/maps/*.json` 的 `m_time` 保留原始小节号，没有换算成秒。
换算公式：

```
t_seconds = m_time / barPerMin * 60 = m_time * 240 / BPM
```

## 二、难度：实际是 5 档

`EMapLevelName` 枚举里有 7 个值，但只有前 5 个是玩家可选的难度：

| 枚举 | 值 | 游戏内 | 谱面数（537 首） |
|---|---|---|---|
| BASIC | 0 | 绿 | 397 |
| NORMAL | 1 | 黄 | 454 |
| HARD | 2 | 红 | 471 |
| MEGA | 3 | 紫 | 320 |
| GIGA | 4 | 黑 | 163 |
| TERA | 5 | — | 0（未启用） |
| WAVE_TEST | 6 | — | 教学关专用（Stardust） |

## 三、判定窗口

三个窗口是 `CMapPlayer` 的**静态字段**，每次载入谱面时按这首曲子所选难度的
`EMapLevelName` 写一次：

| 字段 | 偏移 | 用途 |
|---|---|---|
| `PREFECT_TIME`（原文拼写错误，应为 PERFECT） | 静态 +0x4 | Perfect 窗口 |
| `GOOD_TIME` | 静态 +0x8 | Good 窗口 |
| `MISS_TIME` | 静态 +0xC | 超出此值判 Miss |

写入点：`CMapPlayer.<load>d__105::MoveNext` @ `0x145a90c`。
它按 `mapID` 查 `CSongList.SongData::get_Item`，取 `MapData.LevelName`（+0x24），
只分三种情况：

| `LevelName` | Perfect | Good | Miss | 对应难度 |
|---|---|---|---|---|
| 0 (`BASIC`) | **0.0625** | 0.125 | 0.15625 | BASIC |
| 1 (`NORMAL`) | **0.0390625** | 0.125 | 0.15625 | NORMAL |
| 其他（≥2） | **0.0390625** | **0.1015625** | 0.15625 | HARD / MEGA / GIGA |

也就是说 **HARD、MEGA、GIGA 共用同一套判定窗口**，难度差异只体现在谱面密度、
音符类型和下落速度上，不靠收紧判定来提升难度。

### 窗口和 BPM 的关系（关键）

上述三个值**不是秒，是小节**，和 `CNote.m_time` 同一量纲。也就是说判定窗口是
按拍子给的固定长度，实际容错时间随曲速线性收缩：

```
window_seconds = window_bars / barPerMin * 60 = window_bars * 240 / BPM
```

各 BPM 下的实际容错：

| 曲目 BPM | barPerMin | Perfect (BASIC) | Perfect (N+) | Good (N+) | Miss |
|---|---|---|---|---|---|
| 96 | 24.00 | 156.2 ms | 97.7 ms | 253.9 ms | 390.6 ms |
| 120 | 30.00 | 125.0 ms | 78.1 ms | 203.1 ms | 312.5 ms |
| 155 | 38.75 | 96.8 ms | 60.5 ms | 157.3 ms | 241.9 ms |
| 180 | 45.00 | 83.3 ms | 52.1 ms | 135.4 ms | 208.3 ms |
| 240 | 60.00 | 62.5 ms | 39.1 ms | 101.6 ms | 156.2 ms |
| 300 | 75.00 | 50.0 ms | 31.2 ms | 81.2 ms | 125.0 ms |

Dynamix 的 BPM 实际范围是 96–300（`barPerMin` 24–75），所以同一难度下，
一首 300 BPM 的曲子 Perfect 窗口只有一首 96 BPM 曲子的 **三分之一**
（31 ms vs 98 ms）。这是这个游戏判定最硬的一点。

`setMapAsset` @ `0x14533e4` 里还有两段按 `m_barPerMin` 做的额外缩放：
`> 40`（BPM > 160）按 `/40` 缩，`< 30`（BPM < 120）按 `/30` 缩。这是谱面自身的
时间轴归一化（编辑器不同 BPM 下摆谱用），**不改变判定窗口**——判定窗口用的是
`setMapAsset` 之前、`<load>` 里写好的那三个静态值。

## 四、判定流程

`CMP_RegionPad::checkNormalHit` @ `0x1463190`：

```
d = 输入时刻 - 音符时刻          （都是小节单位）
|d| <= PREFECT_TIME      -> Perfect  (w2 = 0)
PREFECT < |d| <= GOOD_TIME -> Good    (w2 = 1)
否则                      -> Miss    (w2 = 2)
```

三个分支最后都跳到 `CN_PadNormal::noteHit`。同时两侧还记 Fast/Slow 统计：
`hitCountFastN` / `hitCountSlowN` / `hitFastTime`（`CMP_RegionPad` 的 +0xA0/+0x98/+0x9C）。

三种区域类型共用这套判定：

| 区域类 | 说明 |
|---|---|
| `CMP_RegionPad` | 普通侧边判定区（左/右） |
| `CMP_RegionMixer` | Mixer 区（转盘/滑条） |
| `CMP_RegionPiano` | 钢琴区（中间长条） |

都继承 `CMP_NoteRegion`，各自有 `checkNormalHit` / `checkHoldHit` / `checkHoldSingleHit`。
`checkHits(Float time)` @ `0x1462974` 是外层循环，**不参与时间判定，但决定哪些音符会被送去判定**：

```c
for (每个 touch T) {                    // CInput.getTouches
    for (每个 note N in _normals) {     // 全部音符，不是只取最近的
        d = N.m_time - time;            // time = 当前触摸时刻（小节）
        if (d >  MISS_TIME) break;       // 0x1462c44 已经过期
        if (d < -MISS_TIME) continue;    // 0x1462c68 还太远
        if (N 的矩形与 touch 不重叠) continue;
        if (N.m_type == 0) checkNormalHit(N, d, T, x, rect);
        if (N.m_type == 2) checkHoldSingleHit(...);
        // 继续下一个 note，没有 break
    }
}
```

### 双押误判 MISS（社区反馈的独立机制）

**一句话：游戏给判定加了一个「一次触摸只准打一个音符」的开关，但它每隔一帧才清零。
当你打一下、而这一下的触摸帧时间略早于两个位置重叠且时间差非 0 的音符时，
第二个音符会被跳过并最终 Miss。**

#### 机制

`CMapPlayer` 上有三个字段，用来记录「这一帧已经打过什么」：

| 字段 | 偏移 | 每帧被重置成 |
|---|---|---|
| `hitCountSlowN` | +0x98 | `0` |
| `hitFastTime` | +0x9C | `-1.0`（哨兵值，不可能等于任何音符时间） |
| `hitCountFastN` | +0xA0 | `0` |

重置点在 `CMapPlayer.playUpdate` @ `0x1455954` / `0x1455974`：一次 `str x8,[x19,#0x98]`
用 8 字节把 `0` 和 `-1.0` 一起写进去，再单独 `str wzr,[x19,#0xA0]` 清 `fastN`。

**注意这是 `playUpdate`，不是 `Update`。** 只有播放中才会每帧跑，而且重置发生在帧末，
所以**同一帧内**的所有触摸共用这一份状态；一旦跨帧就会清零。

`CMP_RegionPad` 与 `CMP_RegionPiano` 的同名属性都转发到 `CMapPlayer` 单例，
所以 Piano、左 Pad、右 Pad 共用同一份计数。`CMP_RegionMixer` 没有这三个属性，
也不参与该 guard。

#### 判定路径（早按一侧，`d = 音符时间 − 触摸时间 > 0`）

```c
if (d <= PREFECT) goto PERFECT_GUARD;   // 完美，但要过 guard
if (GOOD < d)     goto 真·超窗;          // 正常 MISS
if (fastN <= 0 && slowN < 1) goto 判MISS;
if (hitFastTime != 本音符.m_time) return; // 放弃，不判定
判MISS:
  fastN++;
  noteHit(MISS);                         // 覆盖成 Miss
```

`0x1463358` 的完美分支有一份同样的 `hitFastTime != 本音符.m_time → return` 镜像。

#### 为什么「打一下、两个音符」会中招

`checkHits` @ `0x1462974` 的内层循环**遍历全部音符、处理完一个还继续下一个**：

```c
for (每个 touch T)
  for (每个音符 N)
    d = N.m_time − 触摸时间;
    if (d >  MISS_TIME) break;
    if (d < −MISS_TIME) continue;
    if (位置不重叠)      continue;
    checkNormalHit(N, d, ...);      // 不 break，继续试下一个
```

于是：

1. 一次触摸的位置同时覆盖音符 A 和音符 B，且触摸帧时间略早于两个音符。
2. A 与 B 的时间差不为 0，但都落在 Perfect / Good 窗口内。
3. 循环先处理 A。`fastN` 为 0 时 A 通过 guard，正常拿到 Perfect / Good，
   并写下 `hitFastTime = A.m_time`。
4. 循环接着处理 B。此时 `fastN > 0` 且 `hitFastTime != B.m_time`，函数直接
   `return`，B 这一帧既不判也不消失，等它过期后自动 Miss。

如果触摸帧时间正好落在 A 与 B 之间，A 走 Slow 分支、B 走 Fast 分支；
Slow 分支只增加 `slowN`，不会写下 `hitFastTime`，因此这个特定 guard 不会直接
吞掉 B。触发误判的关键是「同一触摸帧时间早于两个不同时间的音符」。

所以体感就是：明明两个音符都按到了，第二个却 Miss。`checkHoldSingleHit` 共用
同一组变量，Hold 和 Tap 之间也会互相干扰。

#### 什么样的谱面会踩到

用已导出的 1805 张谱面，统计「相邻、位置重叠、时间差在 `(PREFECT, GOOD]`」的音符对：

- **1392 张谱（77.1%）** 至少有这么一对
- 全库合计 **29632 对**

| 难度 | 含此类音符对的谱面 |
|---|---|
| BASIC | 209 / 397 |
| NORMAL | 414 / 454 |
| HARD | 317 / 471 |
| MEGA | 293 / 320 |
| GIGA | 159 / 163 |

GIGA 几乎全部命中（159/163），和「高难度谱双押密集、抱怨最多」的印象一致。

在 1805 张已导出谱面里，**1392 张（77.1%）**存在「相邻、位置重叠、间隔在
PERFECT~GOOD 之间」的音符对，全库合计 **29632 对**。这个机制在实际谱面中
非常容易被触发 —— 与社区反馈一致。

`checkHoldSingleHit` @ `0x146342c` 用同一套 `hitFastTime` / `hitCountFastN`，
所以 Hold 和 Tap 之间也会互相干扰。

本项目固定保持该 guard，不提供去除开关，行为与原版一致。

### 音符类型

从谱面统计（300 张谱，13.7 万个音符）`m_type` 分布：

| `m_type` | 数量 | 含义 |
|---|---|---|
| 0 | 116410 | 普通 Tap |
| 1 | 26323 | Hold（长按） |
| 2 | 6991 | Chain / 连打起点 |
| 3 | 6991 | Chain 后续段 |

音符横向位置是**连续值**不是离散轨道：`m_position` 落在 −0.85 … 4.4，
`m_width` 在 0.2 … 1.7。`checkHits` 用 `Bounds.Contains` 做矩形命中，
`checkNormalHit` 内再用 `m_position` / `m_width` 做一次纵向区间检查。

## 五、血量

`CMapPlayer` 的计数字段全部是 **XOR 混淆存储**的，接口处才还原：

| 真值 | 存储偏移 | 混淆键 |
|---|---|---|
| `_num_Perfect` | +0x40 | +0x20 (`lockA`) |
| `_num_Good` | +0x44 | +0x20 (`lockA`) |
| `_score` | +0x4C | +0x20 (`lockA`) |
| `_combo_peak` | +0x54 | +0x24 (`lockB`) |
| `_combo` | +0x58 | +0x24 (`lockB`) |
| `_hp` | +0x50 | +0x5C (`_not_hpMultiple`) |

读任意一个都要 `ldr` 两处再 `eor`，看反汇编时很容易把 `[+0x20]` 当成真实计数。

血量变动（`padPrefect` / `padGood` / `padMiss`）：

| 判定 | 血量变化 |
|---|---|
| Perfect | `+20 × (1 + HealMultipleP/100)` |
| Good | `+10 × (1 + HealMultipleG/100)` |
| Miss | `−1000 × (1 + damageMultiple/100)` |

`get_m_hp_max` @ `0x14548a0`：

```
hp_max = round((1 + HpMultiple/100) × 10000)
```

基础血量是 **10000**（rodata `0x785708` 的 float 常量），不是几十几百。
所以默认配置下满血 10000、一次 Miss 扣 1000 —— **能扛 10 次 Miss**。
常见倍率下：`HpMultiple=100` → 20000（20 次），`=200` → 30000（30 次）。
这与 "Miss 10 次判定失败" 的实际手感一致。

### 死亡判定与 Bleed 模式

`get_m_hp` @ `0x14513a4` 和 `set_m_hp` @ `0x1454900` 都先读
`CMP_Mode.Bleed`（+0x21），分两条完全不同的路径：

| | `Bleed == 0`（普通/新手） | `Bleed == 1`（掉血模式） |
|---|---|---|
| `get_m_hp` | 恒返回 **1000** | 返回真实 HP |
| `set_m_hp` | clamp 到 `[0, hp_max]` | clamp 到 `[1, hp_max]` |
| HP 归零 | 调用 `gameOver()` | **永远不会到 0** |

也就是说普通模式下 HP 条是装饰（恒显示 1000），真正结束游戏靠 Bleed 模式的
下限 1 —— 掉到 1 以下就结束。`Easy`（+0x1B）是另一个独立开关。

## 六、计分

`CMapPlayer::set_m_score` @ `0x1454710` 是**三项相加**：

```c
perfect   = _not_num_perfect ^ lockA      // w20  @0x1454754
good      = _not_num_good    ^ lockA      // w9   @0x1454784
comboPeak = _not_combo_peak  ^ lockB      // w9   @0x14547a4
total     = TOTAL_NOTES                   // w14, 静态 +0x10

intPart   = (perfect * 920000 + comboPeak * 80000) / total    // 整数 sdiv 截断
floatPart = 552000.0 * good / total                           // 浮点
score     = intPart + (int)floatPart
```

| 项 | 常量 | 乘数 | 类型 |
|---|---|---|---|
| 1 | 920000 (`0xE09C0`) | `_num_Perfect` | 整数 `sdiv` |
| 2 | 80000 (`0x13880`) | `_combo_peak` | 整数 `sdiv` |
| 3 | 552000.0 (`0x7861b8`) | `_num_Good` | 浮点，仅做 `+inf` 溢出保护 |

要点：

- 第二项乘的是 **历史最高连击 `_combo_peak`**（`[0x24] ⊕ [0x54]`），不是 Good 数。
- 第三项乘的是 **Good 数**（`[0x20] ⊕ [0x44]`）。这是加分项，Good 不归零。
- 分母是静态 `TOTAL_NOTES`（静态 +0x10），载入谱面时设置，**不是** `P+G+M`。
- 只有 `intPart` 用 `sdiv` 截断；`floatPart` 是 `fcvtzs`，截断取整。

### 满分与评级

三项**独立叠加**，把连击峰值也按 `total` 归一后，可以化成每个音符的固定权重：

```
score = (920000 × P + 552000 × G + 80000 × CP) / total
```

| 判定 | 单音符权重 | 说明 |
|---|---|---|
| Perfect | 920000 + 80000 = **1,000,000 / N** | 满连击时 Perfect 同时拿满两项 |
| Good | 552000 + 80000 = **632,000 / N** | Good 只是权重低，不是零 |
| Miss | **0 / N** | 断连还会额外压低 `CP` 项 |

两个端点：

| 情形 | 分数 |
|---|---|
| 全 Perfect、不断连 | `920000 + 80000` = **1,000,000** |
| 全 Good、不断连 | `552000 + 80000` = **632,000** |

注意：`80000 × CP` 这一项乘的是**连击峰值**，不是 Perfect 数。全 Good 只要不断连，
`CP = N`，这 80000 照样拿满，所以是 632000 而不是 552000。
若中途断连导致 `CP < N`，这一项才会按比例缩水。

`CGameSetting::getGrade` @ `0x136b2bc` 的阈值（`>` 比较）：

| 评级 | 分数 > | 占满分 1000000 |
|---|---|---|
| O | 999999 | 100.00% |
| Y | 980000 | 98.00% |
| X | 950000 | 95.00% |
| S | 900000 | 90.00% |
| A | 800000 | 80.00% |
| B | 700000 | 70.00% |
| C | 600000 | 60.00% |
| D | 500000 | 50.00% |
| E | 400000 | 40.00% |
| F | 其他 | — |

门槛是干净的整数百分比，`O` 需要严格大于 999999 —— 即**必须打出 1,000,000 满分**
（全 Perfect 且不断连）。

在「不断连」的常见情形下 `CP = N`，公式退化为：

```
score = 1000000 * P/N + 632000 * G/N
```

实算（N = 1590，不断连）：

| P | G | 分数 | 评级 |
|---|---|---|---|
| 1590 | 0 | 1,000,000 | O |
| 1510 | 80 | 981,483 | Y |
| 1431 | 159 | 963,200 | X |
| 1272 | 318 | 926,400 | S |
| 795 | 795 | 816,000 | A |
| 0 | 1590 | 632,000 | C |

与游戏内表现一致：不断连时，一个 Good 只拿到 Perfect 权重的 63.2%（632000/1000000），
一个 Miss 权重为 0，并且会让 `CP` 项按断连长度缩水。

## 七、模式与可调项

`CMP_Mode` 的序列化字段：

| 字段 | 偏移 | 作用 |
|---|---|---|
| `speed` / `Ospeed` | +0x10 / +0x14 | 下落速度 |
| `LAuto` / `RAuto` / `PAuto` | +0x18/+0x19/+0x1A | 左/右/钢琴区自动演奏 |
| `Easy` | +0x1B | 新手模式 |
| `Narrow` | +0x1C | 收窄判定区 |
| `Mirror` | +0x20 | 镜像 |
| `Bleed` | +0x21 | 掉血模式 |
| `Accel` | +0x24 | 变速 |
| `EnableBGA` | +0x28 | 动态背景开关 |
| `AvatorMod` | +0x30 | 角色模组 |
| `_not_hp` | +0x54 | 基础血量 |
| `_not_expMultiple` / `_not_fragMultiple` | +0x58 / +0x6C | 经验 / 碎片倍率 |
| `_not_hpMultiple` | +0x5C | 血量上限倍率 |
| `_not_healMultipleP` / `_not_healMultipleG` | +0x60 / +0x64 | Perfect / Good 回血倍率 |
| `_not_damageMultiple` | +0x68 | Miss 扣血倍率 |

## 八、BPM 缩放再核对（一处易混）

`playUpdate` @ `0x145587c` 计算 `barTime`（当前播放到第几小节）：

```
barTime = (Time.timeSinceLevelLoad - systemTimeStartF + AudioTimeOffset + calibration)
          / 60.0 * m_barPerMin
```

`0x404e000000000000` = 60.0。这里把「秒」换算成「小节」，和音符的 `m_time` 对齐。
`playUpdate` 里还有一处 `0.01` 秒的重同步阈值（`0x7857f4`），当系统时间和
`Time.timeSinceLevelLoad` 偏差超过 10 ms 时把 `systemTimeStartF` 拉回，
属于时钟漂移校正，和判定窗口无关。

## 附：本文用到的反汇编方法

```bash
# 反汇编任意地址（会自动标注 bl 目标的方法名）
.venv/Scripts/python.exe -I tools/extract/arm64_dis.py \
    work/dnx320/arm64/lib/arm64-v8a/libil2cpp.so work/il2cpp/script.json 0x1454710 40
```

浮点常量直接读 rodata 字面量（`.text` 段 VA 与文件偏移差 0x4000，
其余可加载段基本 1:1）；整型常量看 `movz` / `movk` 组合。
`set_m_score` 里 `movz w12,#0x9c0` 后跟 `movk w12,#0xe,lsl#16`，结果是
`0x000E09C0` = 920000，不是 `0x9C0`。
