# BGA 数据

当前已转换并接入 86 首歌曲的动态背景：49 套时间轴、23 套粒子场景、Nanohemu 判定动画、Stardust 粒子、80 频谱和 11 首 Wave Test 隧道背景。运行时只读取 JSON 和图片。现有背景的已转换、待转换和静态分类记录在 [`bga_catalog.json`](../tools/extract/bga_catalog.json)。尚有 13 套未实现，具体能力缺口保存在各项的 `requires` 字段；这些条目仍是待转换状态。

已转换曲目的完整名单见 [已转换 BGA 曲目](bga-songs.md)。

选曲第一组的 BGA 分类只检查 `song.json` 是否声明 `bga`；尚未转换的背景使用 `bga: ""`，显示封面并保留分类。原始静态占位背景由外部工具一次性过滤并移除声明，运行时不检查图片或动画内容。

`song.json` 的可选 `bga` 指向歌曲目录内的动画文件；单值由全部难度共享，数组规则与其他媒体字段相同，空字符串表示使用静态封面。
音乐包和独立单曲 ZIP 都会收集 BGA 引用及图片依赖。

```json
{
  "version": 1,
  "clock": "bars",
  "layers": [
    {
      "image": "images/0.png",
      "size": [1920, 1080],
      "pivot": [0.5, 0.5],
      "position": [0, 0, 1000],
      "scale": [1, 1],
      "rotation": 0,
      "color": [1, 1, 1, 1],
      "visible": true,
      "order": 0,
      "tracks": {
        "x": [[0, 0], [4, 100]],
        "visible": [[0, 1, "step"], [8, 0]]
      }
    }
  ]
}
```

坐标沿用原版以中心为原点、Y 向上的 1920×1080 空间；位置 Z 用于深度排序。先按 `order` 升序，再由远到近绘制，透明度和加法混合保留到图层。
图片相对于动画文件，`size` 保留原始 Sprite Rect 与 PixelsToUnits 的比例，导出时补齐裁剪区域的透明边缘。

`clock` 为 `bars` 或 `seconds`。旧式 Animation 使用校准后的谱面小节时钟；原版 `CMapPlayer.playUpdate`（RVA `0x1455934..0x1455970`）将 `mapTimeOffset` 加入 `barTime`，`CMP_BGAnim.play`（RVA `0x145B75C`）以此定位动画。Animator 循环节点使用 `clock: "audioBars"`，从音乐起点计时，速度为 `barPerMin / 60`。暂停冻结时钟，定位和重试直接按目标时间求值。
节点和图层可设置 `loop`，按指定周期重复。

同一节点需要不同播放时序时，单条轨道可以写为 `{"keys": [...], "clock": "seconds", "speed": 0.3, "loop": 1.7}`，独立选择 `bars`、`audioBars` 或 `seconds`。可选 `start` 使用该轨道的原始时钟单位；到达边界前保留节点的原始属性，到达后按完整时钟相位求值。循环长度使用曲线时间单位，先乘速度再取模。暂停和反向定位不依赖累积状态。

关键帧写法：

- `[时间, 值]`：线性插值。
- `[时间, 值, "step"]`：保持当前值，到下一帧时切换。
- `[时间, 值, 入切线, 出切线]`：三次 Hermite 插值。
- `[时间, 值, "step", 入切线]`：当前段阶跃，同时保留上一段的终点切线。

可动画属性为位置、三轴缩放、Euler/Quaternion 旋转、RGBA 和可见性。原始无穷切线按对应曲线段转换为阶跃，JSON 保持有限数值；`libunity` 的曲线求值（RVA `0x9C38D0..0x9C3938`）同时检查左侧出切线和右侧入切线。

`nodes` 保存父子关系、局部变换和动画轨道；图层通过 `node` 关联节点，GLM 负责矩阵组合。常量曲线同样参与求值：16383 的 `up2/up3` 初始位置在屏幕外，曲线将 Y 设为 0，不能删除。轨道按完整相对路径绑定。

Sprite 保留原始尺寸和 pivot，Mesh 保留顶点、UV 和三角形；加法材质使用 `blend: "add"`，原版粒子加法着色器通过 `colorMultiplier: 2` 保留颜色倍率。图层图片在同一场景内共享，切换背景时释放。

`song.json` 按难度选择背景根节点。Rom Corruption 的 MEGA 与其他难度使用不同场景，转换后分别引用 `variant-N/animation.json`。

若某个谱面的原始 bundle 不在缓存中，转换器仅在其余谱面全部指向同一个背景预制体时，允许该难度沿用这一个预制体，并从已提取的谱面 JSON 读取速度；背景和转换报告均记录 `fallbackCharts`。这不是对缺失谱面原始引用的验证。存在多个候选预制体或缺少谱面元数据时直接报错。

80 的频谱用 60 Hz 采样数据表示。共享 `signals` 保存频谱，各图层轨道引用信号编号并设置 `scale/offset`，避免为每根柱和子图层重复保存相同频谱。
原版 `CBGA_80.Update`（RVA `0x1472C04`）读取 1024 个频谱值、Blackman-Harris 窗、按柱分段平均后开方乘 4700，并以 `deltaTime × 10` 平滑；转换器按 60 Hz 参考时序计算，播放时按音频时间插值。

Stardust 的 `stars` 是固定粒子效果，保存原始发射率、寿命、速度、锥角、尺寸曲线和旋转范围。
粒子按出生时刻和固定种子计算，暂停、定位和不同帧率得到相同画面。锥体类型对应 [Unity 的 ConeVolume 定义](https://github.com/Unity-Technologies/UnityCsReference/blob/master/Modules/ParticleSystem/Managed/ParticleSystemEnums.cs)。

Stardust 按出生编号缓存固定方向、半径、尺寸和旋转随机参数，缓存槽数为 `ceil(rate × lifetime) + 1`，不会随播放时长增长。新粒子进入或定位到未缓存编号时才重新生成随机参数；每帧仍按目标音频时间直接计算年龄和曲线，保留原来的随机序列、暂停和重试行为。

通用打击、长条和结算粒子按种子缓存最初 9 个随机数，每个效果配置最多保存 1024 组，冲突时用原始 `mt19937` 序列重建。缓存只保存随机数，曲线、发射位置、镜像和速度仍使用当前配置；速度限制的 60 Hz 积分与现有 GPU 绘制保持原有行为。`rdnx_particles` 验证缓存淘汰、反向定位、长时间跳转、种子溢出、背景重载和配置修改。

23 套粒子场景通过 `bga_particles.py` 导出原始 Initial、Shape、Emission、Size、Color、Velocity、Rotation、Force、ClampVelocity 和 RotationBySpeed 模块。发射列表在转换时按原始父子启停和发射率计算；有小节动画或控制器的发射器按谱面小节定位，其余使用音频秒数。世界空间粒子保留出生时的变换，局部空间粒子跟随当前变换。运行时以 60 Hz 参考步长缓存单个粒子的运动轨迹，绘制时插值，缓存按最大同时存活数量分配且不会随歌曲播放增长。粒子使用固定种子；不追求复现原版每次启动随机生成的相同粒子位置。

普通 Cone（类型 4）从底面圆盘发射，Stardust 的 ConeVolume（类型 8）另有沿长度的采样。Shape 缩放只影响出生位置，保留速度和尺寸；Billboard 保留原版屏幕尺寸上限。Rave-olution 保留原始 Quad 网格及局部朝向。Multiply 素材在导出时预乘透明度，使用乘法与透明度共同合成。转换器对未实现的形状、模块、随机力场、轨道速度及粒子数量饱和直接报错。

Desert Rose 在第 15 小节启动粒子及角色动画；Perspicuus_Aestus 的 `CAnim_PA_particle.Update`（RVA `0x1477170`）在第 67 小节启动粒子。Forget Me Not 的 `CGBA_forgetMeNot.Update`（RVA `0x1476D90`）按 `0.2 × abs(barTime % 2 - 1) + 0.1` 控制发光透明度。CROSSING DELTA 保留动画对重力、出生寿命、发射率以及子发射器启停的修改。

Nanohemu 导出原始 Normal、Combo、Miss 三个 Animator 状态及退出时间和过渡长度。实际判定记录参与背景求值：每 20 连击进入 Combo，MISS 进入 Miss；相同状态的重复 Play 保留播放进度。背景从完整判定记录求值，暂停、定位和重试可恢复对应状态，不依靠逐帧累加事件。

转换与安装：

```powershell
uv pip install --python .venv/Scripts/python.exe UnityPy numpy scipy soundfile
.venv/Scripts/python.exe tools/assets/install_bga.py --catalog-only
.venv/Scripts/python.exe tools/extract/convert_bga.py --timelines
.venv/Scripts/python.exe tools/extract/convert_bga.py --scenes --report work/bga-scenes-report.json
.venv/Scripts/python.exe tools/extract/convert_bga.py --song _song_stardust --song _song_80
.venv/Scripts/python.exe tools/assets/install_bga.py --song _song_16383 --song _song_stardust --song _song_80
```

转换结果写入原始歌曲目录的 `bga/runtime/`。安装工具复制到内建歌曲或重写对应外部 ZIP，原 ZIP 保存在 `work/bundles-before-bga-*`。
重新运行素材整理工具时，已生成的动画会自动进入歌曲定义。

生成前会检查动画曲线、粒子、控制器和材质。单张静态图片跳过；单图带动态曲线、粒子或材质效果仍保留。
已确认 Hemisphere、Play A Day、夜奏流属于静态背景，转换时不生成动画数据。

`bga_timeline.py` 转换现有背景的层级、完整曲线和材质；`bga_streamed.py` 解码已使用的 Animator 流式多项式和常量通道。KeepOut 的多项式与转换后 Hermite 在段中点的最大误差为 `1.89e-8`。

Lotus 的循环 Animator 初始禁用，但 `CMP_BGAnim.play` 会启用它，运行时按音频小节循环。Le ciel heureux 的默认 Animator 有两层独立循环：人物为 1.5 秒，气球为 1.7 秒且状态速度为 0.3；没有被原版控制器引用的禁用 Animator 不导出。此场景的附加层绑定与其他轨道不重叠，首帧参考姿态与序列化姿态一致；转换器校验这些条件，不支持的混合或状态机直接报错。

春菊的 `CBGA_ceonguk.updateTime`（RVA `0x14764D4`）在第 2、17.9375 小节启动碎片和闪电，循环分别为 1、0.5 小节；`playAnimation` 使用完整小节时间对动画长度取模，保留启动相位。Gallium Nitride 的 `C4_Animation_Pause.startAnimation`（RVA `0x14749A0`）使用 `barTime / (barPerMin / 60)` 定位，保持动画速度为 1；导出保留五个 Unlit/Transparent 网格、UV 和原始纹理，不加粒子材质的颜色倍率。

`rdnx_bga` 验证关键帧边界、采样信号、常量轨道、父子可见性、混合时钟、启动边界、状态速度、循环和反向定位；`rdnx_bga_profiles` 对照 16383、Rom Corruption、KeepOut、Lotus、Le ciel heureux、春菊、Gallium Nitride 及静态过滤源数据。主程序使用少量代表谱面截图和播放验证。

粒子回归还验证出生变换、局部空间、Shape 缩放、Cone 与 ConeVolume 的区别、Multiply 混合、缓存淘汰和反向定位；源数据回归逐一转换全部 23 套粒子场景并对照原始模块。判定动画验证第 19/20 次命中的边界、MISS 和反向定位。

## 尚未实现的场景

| 场景 | 仍需实现 |
| --- | --- |
| Another World | Spine 骨骼与附件动画、专用正交相机 |
| Azure Snow Land、No Remorse、System Interior、The Truth Never Spoken | Rabi 地形与对象生成、角色与敌人状态机、碰撞、子弹及 BOSS 逻辑 |
| Infinite Loop | 程序化圆形网格、正交相机插值、后处理 |
| Invaded | 导弹生成、动画相机、后处理 |
| Random20 | 蒙皮网格、透视相机、后处理 |
| Sandwich | 脚本控制的精灵分组和时间轴、后处理 |
| SPECIAL♪LIVE | 网格形变、分段帧率、音频频谱、材质透明度 |
| WORLDS CONNECT | 透视相机、材质透明度、文字网格跟随 |
| セカイセイフク | 分段帧率、材质动画、时钟文字网格 |
| 愛藍傘 | 网格形变、分段帧率、按世界 Y 坐标柔化透明度 |

转换阶段会移除原版常驻、半透明的全屏黑色亮度遮罩，统一使用游戏背景设置控制压暗程度；动态黑场、颜色动画、实心背景和局部图形保留。`bga_dimming.py` 只处理导出数据，运行时不检测素材内容。

BGA 在游玩结束时随页面前景渐隐，露出静态封面；结算页使用静态封面并淡入结算元素。

## Wave Test

11 首背景从各自 `_map_*` 包提取，依据 `CMapAsset.m_GPBackground` 选择预制体。原始主数据包的 `sharedassets5.assets` 也保存了这组资源；当前 11 首使用 4 种预制体，导出数据和图片分别复制到每首歌的 `bga/runtime/`，没有系统级背景资源。

```powershell
uv pip install --python .venv/Scripts/python.exe trimesh
.venv/Scripts/python.exe tools/extract/convert_wave_bga.py
```

原始控制器、相机和材质记录在 `bga/source.json`。运行数据使用可选 `camera` 和 `meshes`：相机保存起终点、旋转、循环秒数、FOV 和裁剪距离；网格保存世界顶点、法线、UV、三角形和材质参数。

`BGA_SharedTunnelCameraLoop.Update`（RVA `0x1478C6C`）按秒在起终点间循环；`BGA_SharedTunnelMasterManager.Update`（RVA `0x14795A8`）使用谱面 `barPerMin` 推进发光相位。导出的 `frequency` 使用该值，发光着色器保留 `.15 × sin(相位 + 深度 × .25) + .45` 及材质 GlowBoost。MetalSurface 保留四次方边缘光、距离雾和原始贴图。

原版 Wave Test 的 `SpawnCircle` 生成节点处于禁用状态，不应生成圆环。转换器检查生成脚本的启用状态、生成节点及父节点的 `m_IsActive`，同时检查克隆节点层级和 MeshRenderer 的启用状态；不导出未启用的效果。早期 version-1 导出错误地包含了这些圆环，运行时在 GPU 和 CPU 路径加载前过滤其带 `distanceScale` 的 flat 网格，旧资源包也不会再显示圆环。没有添加替代点光源或其他近似光效。

GlowSurface 的相位使用世界坐标 `Z × .25 + managedTime`，不随相机位置改变。

绘制优先使用 SDL_GPU：顶点、索引和贴图加载时上传一次；每帧只更新相机、时间、亮度和距离缩放参数。顶点着色器负责变换和透视投影，硬件负责裁剪和背面剔除，片元着色器计算贴图、距离雾、边缘光和发光。不透明表面写入深度缓冲，发光表面随后进行深度测试与加法混合，不再由 CPU 逐三角形排序。导出网格中与法线相反的绕序在上传前统一修正。

BGA 与 SDL 的 2D 渲染器共享设备，通过 GPU 纹理进入现有压暗、转场和 UI 合成，不读回 CPU。颜色与深度目标随窗口像素尺寸重建。时钟和固定随机种子保留在 CPU，暂停、定位和重试直接得到对应状态。

着色器随程序内嵌 DXIL 和 SPIR-V，普通构建不需要着色器编译器。设备或着色器不受支持、GPU 初始化失败或贴图包含半透明像素时，回退到原有 GLM + SDL 三角形路径；当前未提供 Metal 着色器。SDL 的 `SDL_RENDER_DRIVER` 环境变量仍可指定其他渲染后端。

修改 `packages/rdnx-app/src/render/shaders/bga_mesh.*.hlsl` 后，用支持 SPIR-V 的 DXC 重新生成内嵌数据：

```powershell
.venv/Scripts/python.exe tools/shaders/build_bga.py --dxc PATH/TO/dxc.exe
```

`rdnx_bga` 在无窗口环境验证 CPU 回退、Screen 混合保留墙面纹理、旧版场景兼容和定位；直接运行 `build/bin/rdnx-test-bga.exe` 时，如果渲染器提供 GPU 设备，还会直接验证 GPU 后端的遮挡、加法发光、近远裁剪、背面剔除、窗口缩放和转场合成，初始化失败会使测试失败。`rdnx_bga_profiles` 对照 Gleam Stone 源材质，检查原始 SpawnCircle 节点确实禁用，并确保不导出圆环。

相机速度和 FOV 使用满血配置，暂不接入 MISS 变红和血量加速。背景在音乐启动前完成加载，避免首次解析网格时音乐先行。
