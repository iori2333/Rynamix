# Dynamix 游玩界面布局（反编译提取）

本文所有数字都来自反编译产物，**没有一个是估算的**。生成脚本：
`tools/extract/dump_layout.py`，产物：`viewer/assets/layout.json`。

| 数据 | 来源 |
|---|---|
| 场景层级 / 世界坐标 / 旋转 / 缩放 | `datapack.unity3d` → `level3`（游戏内游玩场景）|
| 相机参数 | `level3` 的 `Camera` 对象 |
| 判定区尺寸、音符轨迹端点、音符宽高 | `sharedassets3.assets` 的预制体 MonoBehaviour |
| MonoBehaviour 字段布局 | Il2CppDumper DummyDll + TypeTreeGenerator 重建 |
| 音符 X 公式 | `CN_PadNormal.set_m_noteAsset` @ `0x146F75C` |
| 音符 Y 轨迹公式 | `CNoteMovement.noteSetTime` @ `0x146DE74` |

> 游戏构建时剥掉了 MonoBehaviour 的 type tree，UnityPy 直接读会失败。
> `dump_layout.py` 从 `data.unity3d` 内的 `globalgamemanagers.assets` 取
> `MonoScript` 表（pathID → 类名），再用 DummyDll 重建字段布局。

---

## 一、相机与坐标系

```
orthographic      = true
orthographic size = 540        // 半高，世界 -540..540 → 屏幕 0..1080
near / far        = 0.3 / 50000
基准分辨率        = 1920 × 1080
```

**1 世界单位 = 1 像素**，屏幕中心 = 世界原点。
世界 y 向上，屏幕 y 向下：`screenY = 540 − worldY`。

`level3` 里另外两个相机（`size=1.5`、`size=540`）只渲染 FX / UI 层。

## 二、MapPlayer 层级（世界坐标，y 向上）

```
MapPlayer                     (0, 0)
  Grade                       (0, 70.3386)
    HPBar                     (0, -129.2588)   scale (0.8, 1)
      _mp_hp_base             (0, -129.2588)
      _mp_hp_glow             (0, -129.2588)
      _mp_hp_outline          (0, -129.2588)
        _mp_hpBar             (0, -129.2588)   scale (0.08, 0.7)
    GradeLeft                 (0, 70.3386)
      ScoreMeter              (-241.9318, -16.2382)
        Wrap                  (-429.8786, -51.2382)
          NumberView          (-225.8945, -51.2382)  scale (0.469222, 0.481825)
            0..6              x = -225.8945 − 60.9989·i
      GradeMeter              (-400.00, -149.6586)
        gradeWrap
          _mp_grade_P         (-416.4245, -162.7982)
          _mp_grade_G         (-411.8116, -165.3429)  scale 1.175164
          _mp_grade_M         (-416.9363, -138.2738)  scale 1.2078
    GradeRight                (0, 70.3386)
      ComboMeter              (642.4800, -16.2382)
        outerWarp             (642.4800, -51.2382)
          warp                (612.2900, -51.2382)  scale (0.469222, 0.481825)
            0..6              x = 612.2900 − 60.9989·i
      GradeMeter              (437.2800, -149.6586)
  TimeLine                    (-960, 540)
    _ui_TimeLine_Base         (-960, 540)  scale (1920, 1)
    _ui_TimeLine_Body         (-960, 540)  scale (0, 1)      // 运行时改 scale.x
    _ui_TimeLine_Head         (-960, 540)
  Center
    Region_Piano
      _mp_region_line         (0, -400)  scale (1920, 1)     // 判定线
    PianoUnder
      Flick                   (0, -399)  scale (2000, 1)     // _mp_background_1
      white1px                (0, -489.5) scale (1920, 181)
      SongInfo
        Name                  (-920, -481.6) scale (0.7, 0.7)
        Level                 (-924, -508.7)
        Mode 0..7             x = 867 − 100·i, y 交替 −540 / −404
  Region_System
    _mp_pause_pause           (3.07, 407.57)
    SysBg                     (0, 407.51) scale (1920, 1)
```

## 三、判定区（预制体序列化的真实值）

| 区域 | `_hitRegion` center | extents | 宽 × 高 |
|---|---|---|---|
| `CMP_RegionPad` | (1485, 0) | (875, 540) | 1750 × 1080 |
| `CMP_RegionMixer` | (1520, 0) | (840, 540) | 1680 × 1080 |
| `CMP_RegionPiano` #1 | (0, -340) | (750, 600) | 1500 × 1200 |
| `CMP_RegionPiano` #2 | (0, -590) | (960, 350) | 1920 × 700 |

`CMP_RegionPiano._WIDTH = 1500`，静态 `WIDTH` 在 `Start` 里由它初始化。
`CMP_RegionSystem._hitRegion` center (0, 400) extents (150, 140) —— 暂停按钮。

Pad 区域判定区中心 x = 1485，说明 **Pad 区域本体制作者摆放在屏幕右侧之外**，
运行时 `CMP_RegionPad.side` 决定把它挂到 Left 还是 Right 容器。
预制体里 `side = 0`，实际值由 `CMapPlayer` 加载谱面时按
`leftRegion` / `rightRegion` 赋值。viewer 不模拟这条运行时平移，
只按谱面声明的区域类型决定画哪一种。

## 四、音符位置映射（反汇编确认）

### X 坐标

`CN_PadNormal.set_m_noteAsset` @ `0x146F75C`：

```
x = m_position × 144 − 360
```

- `144` 是 ARM64 float 立即数 `0x43100000`
- `−360` 是 `0xC3B40000`
- 同一个值写进 `m_startLoc.x`(+0x3C)、`m_endLoc.x`(+0x48)、`m_exitLoc.x`(+0x54)

### 宽度

同一函数把 `_mp_noteN_m` 的 `localScale.x` 设为 `m_width × 144`。
Pad 普通音符预制体三段布局：

```
_mp_noteN_l   x = 0     （左端帽，40 px 宽）
_mp_noteN_m   x = 40    localScale.x = 160
_mp_noteN_r   x = 200   （右端帽，40 px 宽）
```

`set_m_noteAsset` 把中间段缩放到 `m_width × 144`，因此音符总宽
`= m_width × 144 + 80`，左边界 `= (m_position × 144 − 360) − 40`。

Hold 音符用同一公式，只是 `_frame2` 的基准 x 也是 40。

### Y 轨迹

`CNoteMovement.noteSetTime` @ `0x146DE74`：

```c
// 预制体序列化值
// PadNormal : enter 1.79  exit 1.5  start (0,0)     end (850,0)   exit (980,0)
// PadHold   : enter 1.79  exit 1.5  start (0,0)     end (0,-850)  exit (0,-980)
// Piano*    : enter 2.00  exit 1.5  start (0,550)   end (0,-400)  exit (0,-550)
// Mixer     : enter 1.79  exit 1.5  start (0,0)     end (850,0)   exit (980,0)

if (now + 0.5 * barTime < noteTime) {
    enterT = 1 + 0.5 * barTime * enterSpeed;
    exitT  = clamp((now - noteTime) * exitSpeed, 0, 1);
    pos    = lerp(lerp(start, end, enterT), exit, exitT);
} else {
    t = 1 - (noteTime - now) * enterSpeed;
    if (accel == 1) t = 1 - sin(t * PI / 2);
    if (accel == 2) t = (1 - sin(t * PI / 2))^2;
    pos = lerp(start, end, t);
}
```

要点：

- `enterT` 以 **`barTime`（每小节秒数）** 为单位，不是固定秒数 —— BPM 越高音符越早出现。
- `barTime` 由 `CMapPlayer.setMapAsset` 写入：`barTime = 60 / barPerMin`。
- `noteTime` 过后用 `exitSpeed` 继续滑向 `exit` 点再销毁。
- `accel`：`CNoteMovement.accel`(+0x70)，`0` 线性，`1`/`2` 是上面两种缓动。
- `+0x38 / +0x44 / +0x50` = `m_startLoc / m_endLoc / m_exitLoc`
- `+0x5C / +0x60` = `m_enterSpeed / m_exitSpeed`

### 判定线

`Region_Piano/_mp_region_line` 世界 `y = -400`，对应屏幕 `540 − (−400) = 940`。
Pad 区域的判定线由 `m_line` 引用给出，位置与音符终点一致。

## 五、HUD 组件（`CMP_*` 字段）

| 类 | 关键字段 | 用途 |
|---|---|---|
| `CMP_ScoreMeter` | `m_numberView` | 左侧分数，7 位 |
| `CMP_ComboMeter` | `digits[7]`, `numbers[10]`, `warp`, `warp2` | 右侧连击，7 位 |
| `CMP_GradeMeter` | `_p`, `_p2`, `_g`, `_m`, `_wrap` | Perfect/Good/Miss 弹出 |
| `CMP_HPBar` | `glow`, `bar`, `gradeL`, `gradeR` | 血条；`setUp` 按 hp 改 `bar.scale.x` |
| `CMP_TimeLine` | `m_Body`, `m_Head` | 顶部进度条；`setTime(fraction)` |

`_mp_hpBar` 的 z 顺序：`_mp_hp_outline`(−30) < `_mp_hpBar`(−20) < `_mp_hp_glow`(−10)。

## 六、viewer 复刻规则

1. 一律按 1920×1080 逻辑坐标排布，整体缩放适配窗口。
2. 所有坐标从 `viewer/assets/layout.json` 读取，C++ 里不硬编码场景数值。
3. 音符 X = `m_position × 144 − 360`；总宽 = `m_width × 144 + 80`；
   Y 用上面的 `noteSetTime` 公式，`barTime = 60 / barPerMin`。
4. 区域类型取自谱面的 `leftRegion` / `rightRegion`，不是所有谱面都是 Pad。
