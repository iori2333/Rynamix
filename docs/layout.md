# Dynamix 游玩界面与 viewer 实现

数据源：Dynamix 3.20.01 的 `level3`、`sharedassets3.assets`、IL2CPP
`dump.cs` / `script.json` 与 ARM64 `libil2cpp.so`。

## 导出

```powershell
.venv/Scripts/python.exe tools/extract/dump_layout.py
.venv/Scripts/python.exe tools/extract/extract_hud.py
.venv/Scripts/python.exe tools/extract/extract_calibration.py
```

`assets/layout.json` 包含场景、预制体的世界变换，以及精灵名称、原始尺寸、
轴心、颜色和 CNoteMovement 字段。变换导出会应用父节点旋转。
`assets/hud` 中的 PNG 恢复精灵透明边距；`effects.json` 记录粒子预制体参数。

## 坐标与区域

正交相机半高 540，逻辑画布 1920 × 1080：

```text
screenX = worldX + 960
screenY = 540 - worldY
```

SDL 按固定纵横比缩放并留黑边。

`EMapPlayRegionType`：NONE=0、MIXER=1、PAD=2。它描述左右侧区，
底部 Piano 独立存在。`notes` 进入底部，`notesLeft`、`notesRight` 分别进入左右侧区。

`EMapNoteType`：NORMAL=0、CHAIN=1、HOLD=2、SUB=3、BAR=4。
长条通过 `m_subId` 引用同一列表中尾节点的 `m_id`，SUB 不单独绘制。

## 时间与轨迹

`CMapPlayer.playUpdate` @ `0x145587C`：

```text
chartBars = audioSeconds * barPerMin / 60 + timeOffset
```

`timeOffset` 单位是小节。跳转使用该公式的逆运算。

CMapPlayer.setMapAsset @ `0x1453378..0x14533D4` 先读取谱面偏移，再用
`CMapCalibrationList` 按歌曲 id、谱面 id 依次覆盖。二者为替换关系，不是相加。
校准表来自同版本 CDN `_mapcal`，导出为 `assets/calibration.json`。
例如 Last farewell 的原始值为 0.933，而生效值为 0.05075；Hemisphere 生效值为
0.611166656。启动、跳转和重播均使用覆盖后的值。


`CNoteMovement.noteSetTime` @ `0x146DE74`：

```text
if now - 0.5 * PREFECT_TIME > noteTime:
    enterT = 1 + 0.5 * PREFECT_TIME * enterSpeed
    exitT = clamp((now - noteTime) * exitSpeed, 0, 1)
    position = lerp(lerp(start, end, enterT), exit, exitT)
else:
    enterT = 1 - (noteTime - now) * enterSpeed
    position = lerp(start, end, enterT)
```

这里读取的是 CMapPlayer 静态字段 `PREFECT_TIME`（+0x4），不是每小节秒数。
CMapPlayer.<load>.MoveNext @ `0x145A9E8..0x145AA38` 先读取 CMP_Mode.speed：

```text
DROP_SPEED = speed / barPerMin * 45
```

区域 `setNoteList` 和音符 `setup` 再将运行时速度写为 `2 * DROP_SPEED`。
小节时钟每秒推进 barPerMin/60，因此轨迹每秒推进量为 `1.5 * speed`，
与 BPM 无关。speed=1 时入场飞行时间为 2/3 秒；端点从预制体读取。
入场渐变、长条端点距离和出现窗口共用这一换算。


## 音符组成

`CN_PadNormal.set_m_noteAsset` @ `0x146F75C`：

```text
lateralY = position * 144 - 360
middleScaleX = width * 144 - 80
rightCapX = width * 144 - 40
```

Pad 普通音符子节点旋转 90°，左侧区域的 X 缩放为 -1。
PadHold 根节点也旋转 90°，局部向下运动对应侧区向外运动。

`CN_PianoNormal.set_m_noteAsset` @ `0x1471200`：

```text
lateralX = position * WIDTH / 5 - WIDTH / 2
middleScaleX = width * WIDTH / 5 - 80
rightCapX = width * WIDTH / 5 - 40
```

`WIDTH` 来自场景 CMP_RegionPiano._WIDTH（1500）。位置是音符起始轴心，
不是包围盒中心。Tap 使用原版 40 / 1 / 40 三段；Chain 使用左右端、两段中条和中心菱形。

长条使用 `_mp_noteH_1..9` 边框与 `_mp_notes_hold_pattern` 材质纹理。
前后端点分别计算轨迹，未按下时最短端点距离 68；按下后允许缩短至尾端。
侧边框从前端 +28 开始，高度为 max(0, 端点距离 -67.9)，衔接后端精灵的 0.7 轴心。填充使用重复寻址，V 缩放为长度 / 180，
V 偏移为 -长度 / 180（CN_PadHold.setLine @ `0x146E998`）。
转换到 PNG 向下的 V 轴后，顶部 UV 为 0、底部 UV 为长度 / 180；纹理随尾端移动。
按下后材质 `_TintColor` 从 (0.5, 0.5, 0.5, 0.5) 改为 (0.5, 0.8, 0.5, 0.5)。
自动播放时前端停在判定线，尾端继续接近。

## 判定线、底部与背景

底部判定线引用精灵 `down`（1 × 41），不是 GameObject 名称 `_mp_region_line`。
侧线引用 `side`（39 × 1），位于 x=±850、y=540，向下延伸 940。

底部 Flick 使用 `_mp_background_1`（1 × 248），轴心为 (0.5, 0)：
渐变从 y=-399 向上覆盖 248 单位。透明度跟随小节相位
`abs(frac(nowBars) - 0.5) + 0.5`（CMapPlayer.playUpdate @ `0x1455A78`）。
线外黑色遮罩透明度为 184/255。曲绘覆盖逻辑画布，背景亮度为 86/255。

HUD 每个数字独立读取其场景槽位、轴心和缩放，HP 组件分别读取各自尺寸。

## 判定光效

使用 `_mp_noteEffect_P/G/M` 与 `_mp_noteEffect_Mixer`。
Piano/Pad 的 CNE.Update（`0x146DBB0` / `0x146D8A4`）采用 0.4 秒生命周期：

```text
t += deltaSeconds / 0.4
alpha = 1 - t * t
childScale = lerp((1, 1, 1), (0.6, 1, 1), t * t)
```

光效根节点按音符宽度 / 310 缩放。原始粒子贴图由材质
`_mp_note_effect_particle` 导出，按预制体寿命、颜色、尺寸和速度绘制加法混合粒子。
光效由谱面时刻计算，暂停和跳转后可重现。

原始 ParticleSystem 的颜色曲线、独立 Alpha 曲线、尺寸 Hermite 曲线、旋转、
三维发射方向、Velocity 与 Limit Velocity 模块一同导出到 `effects.json`。
普通粒子颜色由蓝紫向粉红变化，长条持续粒子由白向黄、橙变化。
Shape 缩放模式为 2，仅缩放发射区域，不缩放粒子尺寸。

CN_PianoHold.setup @ `0x14656A0` 设置发射位置为音符起点 + 宽度/2 - 37，
发射区 X 缩放为 m_width，速率为 m_width × 30；
CN_PadHold.setup @ `0x14623C8` 设置位置为宽度/2，X 缩放为 m_width/2，
速率为 m_width × 15。按下后启用循环发射；尾判定为 Perfect/Good 时对象立即回池，
尾 Miss 后继续随 0.5 秒淡出窗口发射，随后与长条对象一起消失。

原版瞬时光效队列上限为底部 5、每侧 3；viewer 按需求放宽为底部 10、每侧 6。
Mixer 光效使用独立的 0.5 秒淡出，不套用 Piano/Pad 的 0.4 秒缩放。

## 侧区入场与 Mixer 自动控制

CN_PadNormal.updateNoteTime @ `0x146F9EC`：
`alpha = 0.8 * sqrt(enterT) + 0.2`。
CN_MixerChain.updateNoteTime @ `0x146E658`：`alpha = sqrt(enterT)`。
出场阶段使用 `1 - exitT`。

CMP_RegionMixer.updateNoteTime @ `0x1460B08` 在下一个音符距离当前不足
0.25 小节时开始移动滑板；目标 Y = position × 144 - 360 + width × 72，
每帧执行 `lerp(currentY, targetY, clamp(deltaSeconds * 20, 0, 1))`。
左右侧独立更新。跳转时以 60 Hz 重建这段状态。
CMP_RegionMixer.notePerfect @ `0x1461368..0x146139c` 同样使用 `position × 144 - 360 + width × 72`。
滑板目标、判定闪光和瞬时彩色粒子的根锚点统一取该中心；粒子预制体自身的局部位移保持原值。


渲染按全场层级推进：所有轨道长条 → 所有轨道常规 / Chain note →
所有判定闪光 → 滑板外围光晕 → 所有彩色粒子（含长条持续粒子）→ 滑板本体 → HUD。
滑板 `_mp_ui_1` 的 87×242 原图以 `[17,17)..[70,225)` 划分本体与外围光晕，
用 UV 分块保持原位置及大小，使粒子高于光晕、本体仍在最上层。

## 模块与验证

- `rdnx-app/src/data`：曲库、谱面、配置、判定和轨道几何。
- `rdnx-app/src/audio`：SDL3_mixer 音乐、打击音与混音。
- `rdnx-app/src/render`：SDL3 / Dear ImGui / stb 绘制场地、音符、控件和光效。
- `rdnx-app/src/game`：选曲、设置、游玩与结算页面、输入和播放控制。
- `rdnx-platform`：统一资源 IO、路径、窗口和生命周期接口，条件编译 Windows/Linux/Android 实现。
- `rdnx`：命令行与 SDL 程序入口。
- `rdnx-tests`：原生音频、渲染、交互与谱面定向验证。

验证选用三张代表谱面：((unidentified new entry)) NORMAL、Absolute Zero NORMAL、
Distance NORMAL；音频检查使用 44100 Hz / 48000 Hz 短 WAV，覆盖暂停、续播、
跳转、结束和换曲卸载。

## 开发判定与结算

`JudgmentRun` 统一管理 OFF / L AUTO / R AUTO / LR AUTO / FULL AUTO 的逐音符事件、分数、连击和血量。OFF 由共享指针层即时判定，超窗音符按原版 Miss 截止时间自动结算；L / R / LR 只预判定对应侧轨，FULL AUTO 预判定全部区域。
`CN_PianoHold.updateNoteTime` @ `0x1470c7c..0x1470c98` 对释放子音符调用区域判定，因此尾判定也计分。
Good 使用原 Piano / Pad Good 粒子参数；Miss 不产生彩色命中粒子。

`ResultsStage` 在音乐自然结束时接收判定结果快照，背景沿用曲绘。
`Score::value` 分别截断 Perfect + comboPeak 的整数项和 Good 的浮点项，评级沿用 `CGameSetting::getGrade` 的严格大于阈值。
`extract_hud.py` 额外导出 sharedassets2 的 O / Y / X / S / A / B / C / D / E / F GradeLight 参数与材质贴图 Test_00000；
结算复用对应的双色随机初始色、寿命、发射频率、随机大小、旋转和透明度曲线，以加法混合绘制。
正常结算 BGM 使用 `bgm/result.ogg` 循环播放；重试重新载入整曲，返回选曲恢复试听。
按钮共享 `ui::buttonContent`，按字体实际可见字形边界居中文字和图标，主页、设置、结算采用相同计算。

## 游玩结束过渡

`GameplayEnding` 复用原 `FullCombo_Edited`（sharedassets3 / 85）网格、UV、blend shape、相机投影与流式三次曲线。
`DarkenQuad`（84）的 `OnFinished` 事件位于 2.25 秒，保留为源动画时长；viewer 将可见展示延长到约 3.2 秒。
GameOver（87）时长 1 秒；FAILED 扩展复用其背景 SpriteRenderer 运动与透明度曲线，替换标题并省略菜单按钮。
`extract_endings.py` 用 UnityPy 解码网格，NumPy / SciPy 采样变换与投影；运行时由 SDL_RenderGeometry 绘制并按帧间插值。
ALL PERFECT / FULL COMBO 共用自绘字形网格，用实际栅格化墨迹边界建立 UV 和中心锚点，共用原形变、环形光效、光束与遮罩。
`C4_ConvertScaleZToShaderFloat.Update` @ `0x1378DE8` 将各物体 Z 缩放钳制到 0..1 并写入 shader `_Alpha`；`CScreenResCorrection` 在启动时按 1920×1080 重置相机视口。材质 shader 不使用其残留的 `_Color` 字段。
过渡期间不再推进判定，FAILED 继续推进场地时间和整曲音频；HUD 输入锁定，成功动画在末音判定完成时触发，并独立等待原曲结束；之后淡出场景，用 SDL_mixer 原生淡入启动结果 BGM。FAILED 不等待原曲结束，在自身动画淡出后进入静音结算，不加载或播放结果 BGM。

## 连续背景与页面过渡

`ScenePresentation` 统一绘制曲绘背景，将 SDL 元素和 ImGui 前景绘制到按实际输出像素尺寸创建的透明 render target。
前景使用预乘 alpha 合成并同时调制 RGB 与 alpha，背景始终留在主画面。
`SceneTransition` 依次执行前景淡出、页面准备、前景淡入；新页面完整绘制一帧后才启动 0.45 秒淡入，资源加载与首次字形上传耗时不计入淡入。
选曲开始、重试、游玩结算与返回选曲均走这套流程，遮罩亮度在同一曲绘上平滑插值。

## 暂停控制与结束清理

`GameplayHud` 独立推进暂停遮罩与两侧按钮的 0.22 秒缓动，暂停期间继续更新界面动画，谱面与音频时钟保持冻结。
中央继续按钮、左侧返回和右侧重试各有独立触摸区域；恢复播放时两侧控件淡出并停止接收输入。
控件通过 `GameplayAction` 返回操作，由应用统一执行恢复或页面切换。
FC / AP 到达展示终点后不再提交任何动画网格与遮罩，等待音乐结束时彻底清除源动画末帧 0.01 alpha 造成的残留。

成功结束过渡仍绘制完整 HUD，使用只显示的控件状态，不触发暂停遮罩；音乐结束后 HUD 与游玩前景一起淡出。FAILED 保持原有隐藏 HUD 的处理。

## 侧边长条透明度与空轨预告

`CN_PadHold.updateNoteTime` 的 `0x146F18C..0x146F2E8` 将边框透明度设为
`0.8 * sqrt(enterT) + 0.2`，填充材质 alpha 同步乘以该值。
`CN_PadHold.Update @ 0x146F568` 在 Miss 后每秒增加计时器 2，使用 `clamp(1-timer)`
共同淡出八段边框与填充，0.5 秒后回收。查看器以实际播放速率换算秒数，暂停冻结淡出；长条尾 Miss 也保留消失前的淡出。

`CMP_RegionPad.updateNoteTime @ 0x14627F4..0x1462838` 与
`CMP_RegionMixer.updateNoteTime @ 0x14606B4..0x14606F8` 在下一个非 Sub 音符距当前小节小于
`spawnLead + 1`、距上次生成大于 `spawnLead + 1` 时调用区域 Animation.Play，并更新 lastSpawnTime。
`spawnLead = 1 / (2 * DROP_SPEED)`；实际生成音符也更新 lastSpawnTime，因此连续音符不会反复提示，Sub 尾端只更新生成计时。

两个区域共用 `sharedassets3.assets` 的 AnimationClip 90，名为 `_anim_pad_line_flick`，时长 1 秒。
`tools/extract/extract_side_cue.py` 提取逐阶跃曲线到 `assets/hud/side_cue.json`：
0、7/60、14/60、21/60、28/60、35/60、42/60 秒交替设置判定线 RGB 为 1/0，同时反向切换外侧 Black 节点。
Black 在预制体中默认关闭，动画结束保持关闭，判定线恢复白色。
运行时由独立 `SideCue` 调度；定位谱面时与滑板位置一起重建当前提示阶段。
