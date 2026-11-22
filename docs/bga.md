# BGA 视频与离线数据

95 首歌曲已导出动态背景视频。游戏按音频时钟播放 `song.json` 引用的视频，保持原始宽高比并居中裁切铺满 16:9。Windows、Android、HarmonyOS 使用系统视频接口，设备无法解码时显示封面。离线工具默认导出 HEVC Main 10 MP4，使用固定 60 fps，通常为 1280×720。Vocal 曲包和 Wave Test 使用 1920×1080。背景分类和剩余 4 套素材的具体缺口记录在 [`bga_catalog.json`](../tools/extract/bga_catalog.json)。

已转换曲目的完整名单见 [已转换 BGA 曲目](bga-songs.md)。

选曲第一组的 BGA 分类只检查 `song.json` 是否声明 `bga`；尚未转换的背景使用 `bga: ""`，显示封面并保留分类。原始静态占位背景由外部工具一次性过滤并移除声明，运行时不检查图片或动画内容。

`song.json` 的可选 `bga` 指向歌曲目录内 `bga/` 下的一份视频。开场和一个完整循环段共用同一条视频轨。播放器从零开始，到循环结束点后跳回循环起点。无循环标记时只播放一次，停在最后一帧。全难度共用时，文件名使用去掉 `_song_` 前缀的曲目 ID，并在元数据里用单个字符串。分难度时，文件名以 `_bga_` 替换谱面 ID 的 `_map_` 前缀，并用数组引用。空字符串表示使用静态封面。曲包的 `bga/` 中平铺存放这些视频。

同一曲包内多首歌可用 `package:bga/<文件名>` 引用包根目录中的一份视频。导出单曲包时将共享视频随曲目打包。

循环标记是 ISO BMFF 视频末尾的顶层 `uuid` box，UUID 为 `514f5346-ada9-47d9-a51b-5e06fafbb567`。载荷为两个大端无符号 64 位整数，分别表示起点和结束点，单位为微秒。区间包含起点，截止于结束点之前。导出器将循环起点对齐到最近的视频帧并放置关键帧，随后按原周期写入结束点。播放器在后台预解码跨越边界的帧。

桌面构建开启 `RDNX_BUILD_BGA_TOOL` 后提供 `rdnx-render-bga` 目标，该选项默认关闭。工具使用共享的 SDL、nlohmann JSON 和独立获取的 GLM，也可以从 `tools/bga` 单独配置。三维场景和原始着色器后处理使用同目录的 Python 渲染器及支持 OpenGL 3.3 的 ModernGL。导出需要支持 `libx265` 的 FFmpeg。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRDNX_BUILD_BGA_TOOL=ON
cmake --build build --target rdnx-render-bga test-bga-renderer
ctest --test-dir build -R '^bga_renderer$' --output-on-failure
.venv/Scripts/python.exe tools/bga/export_songs.py --renderer build/bin/rdnx-render-bga.exe --jobs 2
.venv/Scripts/python.exe tools/assets/install_bga.py --all-ready
```

加 `--song _song_Nanohemu` 可只导出指定歌曲。工具为能从歌曲起点完整重复的背景导出一个共同周期。出现中途切换、独立粒子、频谱或连击事件的背景按整曲导出。Nanohemu 以谱面 All Perfect 时间轴逐难度出片。`encode.py` 也可显式指定单个片段的起点及长度。

以下 JSON、贴图、动画曲线和着色器是离线渲染器的输入。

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

Nanohemu 的离线场景包含原始 Normal、Combo、Miss 三个 Animator 状态及退出时间和过渡长度。离线渲染使用当前难度的 All Perfect 时间轴，每 20 连击进入 Combo。运行时播放该难度预渲染的视频。

转换与安装：

```powershell
uv pip install --python .venv/Scripts/python.exe UnityPy numpy scipy soundfile pillow moderngl
.venv/Scripts/python.exe tools/assets/install_bga.py --catalog-only
.venv/Scripts/python.exe tools/extract/convert_bga.py --timelines
.venv/Scripts/python.exe tools/extract/convert_bga.py --scenes --report work/bga-scenes-report.json
.venv/Scripts/python.exe tools/extract/convert_bga.py --song _song_stardust --song _song_80
.venv/Scripts/python.exe tools/extract/convert_bga.py --song _song_AnotherWorld --song _song_sandwich --song _song_worldconnect --song _song_sekaiSeifuku --song _song_aiaigasa --song _song_speciallive --song _song_Random20 --song _song_InfiniteLoop --song _song_Invaded
```

转换器将离线输入写入原始歌曲目录的 `bga/runtime/`。视频导出到同一首歌下的 `bga/video/`。安装工具复制视频到内建歌曲或重写对应外部 ZIP，原 ZIP 保存在 `work/bundles-before-bga-*`。

生成前会检查动画曲线、粒子、控制器和材质。单张静态图片跳过；单图带动态曲线、粒子或材质效果仍保留。
已确认 Hemisphere、Play A Day、夜奏流属于静态背景，转换时不生成动画数据。

`bga_timeline.py` 转换现有背景的层级、完整曲线和材质；`bga_streamed.py` 解码已使用的 Animator 流式多项式和常量通道。KeepOut 的多项式与转换后 Hermite 在段中点的最大误差为 `1.89e-8`。

Lotus 的循环 Animator 初始禁用，但 `CMP_BGAnim.play` 会启用它，运行时按音频小节循环。Le ciel heureux 的默认 Animator 有两层独立循环：人物为 1.5 秒，气球为 1.7 秒且状态速度为 0.3；没有被原版控制器引用的禁用 Animator 不导出。此场景的附加层绑定与其他轨道不重叠，首帧参考姿态与序列化姿态一致；转换器校验这些条件，不支持的混合或状态机直接报错。

春菊的 `CBGA_ceonguk.updateTime`（RVA `0x14764D4`）在第 2、17.9375 小节启动碎片和闪电，循环分别为 1、0.5 小节；`playAnimation` 使用完整小节时间对动画长度取模，保留启动相位。Gallium Nitride 的 `C4_Animation_Pause.startAnimation`（RVA `0x14749A0`）使用 `barTime / (barPerMin / 60)` 定位，保持动画速度为 1；导出保留五个 Unlit/Transparent 网格、UV 和原始纹理，不加粒子材质的颜色倍率。

独立工程中的 `bga_renderer` 测试验证关键帧边界、采样信号、常量轨道、父子可见性、混合时钟、启动边界、状态速度、循环和反向定位。`rdnx_bga_profiles` 对照 16383、Rom Corruption、KeepOut、Lotus、Le ciel heureux、春菊、Gallium Nitride 及静态过滤源数据。

粒子回归还验证出生变换、局部空间、Shape 缩放、Cone 与 ConeVolume 的区别、Multiply 混合、缓存淘汰和反向定位；源数据回归逐一转换全部 23 套粒子场景并对照原始模块。判定动画验证第 19/20 次命中的边界、MISS 和反向定位。

## 骨骼、网格和后处理场景

Another World 使用三套 Spine 3.2.01 骨骼、加权网格和原始预乘透明图集。所有难度共用一个开场段和一个循环段。

Sandwich 的四组频谱条和 SPECIAL♪LIVE 的 23×16 频谱格由实际音频的声道 0 和 Blackman–Harris 频谱驱动。SPECIAL♪LIVE、愛藍傘和セカイセイフク保留原始分段帧率。セカイセイフク的时钟使用本地 Unity 字体。

愛藍傘和セカイセイフク的动画在音乐前已推进一秒，导出首帧从这一时刻采样，再应用各自的原始剪辑偏移。SPECIAL♪LIVE 在音乐启动时才启用动画，导出从零开始。分段帧率切换按含偏移的剪辑时间判定。

网格材质使用原始渲染队列、混合、深度和剔除状态。贴图使用原始采样设置，SPECIAL♪LIVE 的模糊贴图保留了着色器按 LOD 读取的全部预制 mip 层。

WORLDS CONNECT 保留透视相机和压缩 Animator 曲线，按源材质配置混合、深度写入和剔除。原版的背景 Animator 在加载时已启用，音乐在 `CMapPlayer.resume` 等待一秒后开始。导出时从源动画第 1 秒取首帧，随后以原速播放整段动画。歌词字面和白边从原始网格生成两个互斥的遮罩，经一次混合绘制。歌词取原始动画的可见关键帧作为入场时间，在下一句入场前结束。

Sandwich 的预制体根缩放在原版 `CMapPlayer.setMapAsset` 中重置为 1。原版 FMOD 用之前的 2048 个样本计算 FFT，将归一化幅值乘以 2.5 再限制到 1。频谱脚本从局部 Y 缩放插值，用结果驱动频谱条的 Y 缩放或 Y 坐标，同时更新透明度。后处理按 `C4CatGeneralPostProcess.postProcessShaderUniformsUpdate` 将暗角、色差强度和纵向扭曲周期分别乘以 0.4、0.1 和 2π。

Random20 使用原始透视相机、LookAt 目标和五套蒙皮网格。Infinite Loop 使用原始箭头网格参数、圆环和相机插值曲线。曲末 All Perfect 特效按各谱面末尾的判定时刻触发，相同触发时间的难度共用出片。

Invaded 使用原始曲线、碰撞体、导弹预制体和烟迹参数，在 All Perfect 时间轴上分难度出片。碰撞按 50 Hz 采样，烟迹与随机色差使用固定序列。

## 离线横向场景

`tools/bga/scroll_scene.py --input <配置.json> --duration <秒数> --output <animation.json>` 将通用横向场景烘焙为现有 BGA 时间轴。模拟按 120 Hz 推进，按 60 Hz 记录物体和相机位置，生成的 JSON 可直接交给 `tools/bga/encode.py`。

```json
{
  "terrain": {"seed": 89, "width": [440, 690], "gap": [100, 175], "elevation": 38, "depth": 118, "image": "platform.png"},
  "runner": {"speed": 405, "jumpSpeed": 850, "gravity": 2400, "size": [76, 76], "ground": {"image": "ground.png"}, "air": {"image": "air.png"}},
  "cameraLead": 315
}
```

位置和大小沿用 1920×1080 逻辑坐标，速度以每秒的逻辑单位计。图片路径相对于输出的 `animation.json`。角色接近平台边缘时起跳，下降时检测平台顶面并切换落地状态。`air` 可省略，`background` 可传入已有格式的静态 BGA 图层。

## 尚未转换的场景

| 场景 | 仍需实现 |
| --- | --- |
| Azure Snow Land、No Remorse、System Interior、The Truth Never Spoken | 四首共用 `DNX_RabiBGAMainController`，原始逻辑在运行时生成地形、角色行进、敌人、碰撞和 BOSS 状态。出片需要可执行原场景的环境或单独录制的纯 BGA。 |

已有纯 BGA 录像可用 `tools/bga/import_video.py --song <曲目ID> --input <录像> --start <音乐起点秒数>` 导入。工具按歌曲时长截取并导出 720p60 HEVC Main 10，同一首歌的各难度共享一份视频。再用 `tools/assets/install_bga.py --song <曲目ID>` 更新曲包。

转换阶段会移除原版常驻、半透明的全屏黑色亮度遮罩，统一使用游戏背景设置控制压暗程度；动态黑场、颜色动画、实心背景和局部图形保留。`bga_dimming.py` 只处理导出数据，运行时不检测素材内容。

BGA 在结束演出期间保持最后显示的一帧。切换到结算页时从该帧过渡到封面，并淡入结算元素。

## Wave Test

11 首背景从各自 `_map_*` 包提取，依据 `CMapAsset.m_GPBackground` 选择预制体。原始主数据包的 `sharedassets5.assets` 也保存了这组资源；当前 11 首使用 4 种预制体，导出数据和图片分别复制到每首歌的 `bga/runtime/`，没有系统级背景资源。

```powershell
uv pip install --python .venv/Scripts/python.exe trimesh
.venv/Scripts/python.exe tools/extract/convert_wave_bga.py
```

原始控制器、相机和材质记录在 `bga/source.json`。运行数据使用可选 `camera` 和 `meshes`：相机保存起终点、旋转、循环秒数、FOV 和裁剪距离；网格保存世界顶点、法线、UV、三角形和材质参数。

`BGA_SharedTunnelCameraLoop.Update`（RVA `0x1478C6C`）按秒在起终点间循环；`BGA_SharedTunnelMasterManager.Update`（RVA `0x14795A8`）使用谱面 `barPerMin` 推进发光相位。导出的 `frequency` 使用该值，发光着色器保留 `.15 × sin(相位 + 深度 × .25) + .45` 及材质 GlowBoost。MetalSurface 保留四次方边缘光、距离雾和原始贴图。

原版 Wave Test 的 `SpawnCircle` 生成节点处于禁用状态。转换器检查生成脚本和 MeshRenderer 的启用状态、生成节点及父节点的 `m_IsActive`。离线渲染器也会过滤早期场景数据中带 `distanceScale` 的旧圆环网格。

GlowSurface 的相位使用世界坐标 `Z × .25 + managedTime`，不随相机位置改变。

Wave Test 有 10 秒开场淡入和 4 秒相机周期。11 首歌曲共用 4 套场景和贴图。每组采用代表曲的发光频率，分组记录在 [BGA 目录](../tools/extract/bga_catalog.json)。提取器选择相机周期的最短整数倍，使循环起止点的发光相位误差最多为 0.25 弧度。离线工具按 1920×1080、60 fps 为每组渲染一份包含开场和一个循环的视频，并写入循环标记。

离线绘制优先使用 SDL_GPU，上传顶点、索引和贴图后，每帧更新相机、时间和材质参数。不透明表面写入深度缓冲，发光表面进行深度测试与加法混合。

着色器随程序内嵌 DXIL 和 SPIR-V，普通构建不需要着色器编译器。设备或着色器不受支持、GPU 初始化失败或贴图包含半透明像素时，回退到原有 GLM + SDL 三角形路径；当前未提供 Metal 着色器。SDL 的 `SDL_RENDER_DRIVER` 环境变量仍可指定其他渲染后端。

修改 `tools/bga/shaders/bga_mesh.*.hlsl` 后，用支持 SPIR-V 的 DXC 重新生成内嵌数据。

```powershell
.venv/Scripts/python.exe tools/bga/build_shaders.py --dxc PATH/TO/dxc.exe
```

`bga_renderer` 验证 CPU 回退、Screen 混合、旧版场景兼容和定位。在支持 SDL_GPU 的环境中也验证 GPU 后端的遮挡、加法发光、近远裁剪、背面剔除和窗口缩放。`rdnx_bga_profiles` 对照 Gleam Stone 源材质和原始 SpawnCircle 节点。

离线渲染使用满血配置的相机速度和 FOV。
