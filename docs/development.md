# 构建与安装

构建命令默认在仓库根目录执行。Git 检出后先初始化子模块，再准备本地的 `assets/v1/`。移动端打包会读取这个目录，桌面开发构建也默认从这里加载。 [依赖初始化](../README.md#构建) · [素材准备](../tools/README.md)

## Windows 与 Linux

使用支持 C++23 的编译器、CMake 3.24 或更高版本、Ninja 和 Python 3。若系统有多个 Python，可加 `-DPython3_EXECUTABLE=<解释器路径>`。下面以单配置 Ninja 生成器为例。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L smoke --output-on-failure
```

运行 `build/bin/rdnx`，Windows 为 `build/bin/rdnx.exe`。可用 `--help` 查看启动参数，`--size 960x540` 临时指定窗口大小，`--fps 120` 临时指定帧率，`--stage 0` 直接进入选曲页。自定义资源源和曲包目录分别使用 `--assets SOURCE`、`--packages DIR`。

配置时可用 `-DBUILD_TESTING=OFF` 停用测试，或用 `-DRDNX_ASSET_TOOLS=OFF` 停用桌面资源打包目标。两者均关闭时，CMake 不需要为这两项查找 Python。启用测试的本地构建需有测试用的代表谱面和资源。

## Android

Android 工程使用 Gradle Wrapper。准备 JDK 17 或兼容的更新版本、位于 PATH 中的 `python`，以及工程指定的 SDK Platform 36、Build Tools 36.0.0、NDK 28.2.13676358 和 CMake 3.31.6。可在 `android/local.properties` 中配置本机的 `sdk.dir`。应用构建为 ARM64，最低 Android API 为 24。 [Android 构建配置](../android/app/build.gradle)

```sh
cd android
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Windows 使用 `gradlew.bat`。Gradle 的 `packageResources` 在构建时从 `assets/v1/` 生成 APK 内的 `assets/resources.rpak`。启用 USB 或无线调试后，可用 `adb -s <设备序列号>` 指定设备。应用包名为 `dev.rynamix`。已安装的版本需要与新 APK 使用兼容签名才可覆盖安装。

## HarmonyOS

HarmonyOS 工程面向 ARM64，目标与最低兼容版本均为 API 26.0.0。在 Windows 安装 DevEco Studio 和配套 SDK，用 DevEco Studio 打开 `harmonyos/`，在 **Project Structure > Signing Configs** 配置设备可用的签名。若使用自定义签名方案，`harmonyos/build-profile.json5` 的 `app.products` 中的 `signingConfig` 应与本机方案名对应。签名材料保存在本机。

在 Git Bash 中运行以下命令。脚本打包内置资源，再调用 ohpm 和 Hvigor。可用 `DEVECO_STUDIO_HOME` 指定 DevEco Studio 位置，或用 `PYTHON` 指定解释器。

```sh
bash harmonyos/build.sh
hdc install -r harmonyos/entry/build/default/outputs/default/entry-default-signed.hap
```

通过 IDE 调试时，可先运行 `bash harmonyos/build.sh --assets-only` 生成 rawfile 下的 `resources.rpak`，再运行 `entry`。应用包名为 `dev.rynamix.game`。签名 HAP 的输出目录是 `harmonyos/entry/build/default/outputs/default/`。两种移动端构建使用相同的默认内置曲包集合。

## 本地数据

设置和回放数据库位于同一个应用数据目录。外部音乐包在移动端存放于该目录的 `music-packages/`，桌面默认扫描仓库根目录 `bundles/`。覆盖安装使用原有的数据目录。

| 平台 | 典型应用数据目录 |
| --- | --- |
| Windows | `%APPDATA%\rynamix\` |
| Linux | `$XDG_DATA_HOME/rynamix/`，默认 `~/.local/share/rynamix/` |
| Android | `Context.getFilesDir()`，主用户通常为 `/data/user/0/dev.rynamix/files/` |
| HarmonyOS | 应用沙箱的 `files/rynamix/` |

## 验证

```sh
cmake --build build --target format-check
ctest --test-dir build -L smoke --output-on-failure
ctest --test-dir build -L integration --output-on-failure
```

`format` 和 `format-check` 处理 `packages/` 内的 C/C++ 源文件。`smoke` 只运行核心逻辑、资源包与指针输入检查；`integration` 保留完整 UI、生命周期、启动、回放和真实音频播放回归。测试有明确超时，完整套件可用 `ctest --test-dir build --output-on-failure` 运行。主测试包只验证游戏实现和打包内容，不固定某个原始曲目的校准偏移、音频时长或 UI 装饰颜色。

原始素材的提取、转换和版本对齐测试留在 `tools/`，不由游戏 CTest 注册。例如，具备原始素材缓存及 Python 依赖时，可在仓库根目录手动运行 `python -m tools.extract.dynamix3.bga.test_bga_profiles`。


### 测试保留依据与覆盖归属

清理以能发现的故障为依据，而不是以执行时间、断言数量或标签作为完成标准。下表列出主测试包的覆盖归属；一个功能的计算规则在逻辑测试中验证，UI 只验证必要的输入接线和跨页面状态交接。

| 保留入口 | 独立验证价值 |
| --- | --- |
| `viewer_judgments` | 判定边界、重叠输入优先级、Hold 释放、血量、评分及帧率无关性；也承担乱序/缺失音符 ID 查找 |
| `viewer_pointer_input` | SDL 鼠标/多指输入转换、坐标缩放、取消与生命周期事件的接线 |
| `viewer_song_features` | 合成曲库排序、Unicode 与相同键排序、Narrow 对中心/时间/Hold 链接的保持 |
| `viewer_scroll`、`rdnx_chord_highlights` | 不同 BPM 的等时运动、速度选项、同时音符高亮规则 |
| `viewer_scene_transition` | 异步准备门控、首帧准备与前景合成；直接推进时间而非真实等待 |
| `rdnx_resources`、`rdnx_asset_pack` | 资源打包往返、目录/压缩包字节一致、独立流定位、命名空间及覆盖优先级 |
| `rdnx_music_packages`、`rdnx_chart_media` | 合成 ZIP/目录夹具的发现、同名隔离、筛选、单曲及逐难度媒体解析与无效输入 |
| `rdnx_platform`、`rdnx_renderer` | 平台文件/生命周期适配、无效渲染驱动的可用回退；不逐一探测本机全部驱动 |
| `viewer_hit_sound` | 离线混音的并发、增益、停止与复用；不固定原始音效尾部长度 |
| `viewer_audio_fade`、`viewer_preview_audio`、`viewer_regression` | 实际音频淡入淡出、预解码复用、采样率、暂停/seek/EOF/循环，以及少量打包谱面的 Hold 引用完整性 |
| `rdnx_particles` | 缓存与新建 profile 的渲染等价、淘汰、倒退 seek 和参数修改；是实现优化的等价性验证，不是美术快照 |
| `rdnx_hit_effects` | Hold 中断/首部 Miss 产生反馈，而尾部不重复产生反馈；不在测试中重写容量、排序与寿命算法 |
| `viewer_interface` | 成功结算等待曲目结束、切换结果 BGM、重试恢复完整歌曲；不再包办选项、暂停、失败和重复通关 |
| `viewer_pause`、`rdnx_lifecycle` | 玩家暂停/继续/重试/返回，以及系统挂起后的不同音频恢复策略 |
| `viewer_game_preferences`、`viewer_display_options` | 设置迁移、实际控件输入、保存/重启、触摸滑动与 slider 手势互斥 |
| `viewer_sort_ui`、`viewer_navigation` | 排序/搜索保留选择、难度继承、导航与缩放后的触摸输入；排序计算由逻辑测试负责 |
| `rdnx_decorations` | 合成描述符的动画/碰撞状态机、装饰页面切换和选择持久化；不固定角色、标题及 ImGui 内部绘制顺序 |
| `rdnx_localization` | 语言切换、保存标签往返、格式化可用性与打包字体缺字；不固定翻译文案 |
| `rdnx_music_packages_ui`、`rdnx_standalone_songs_ui` | 筛选/搜索控件与资源加载、选择跨重启恢复；不截取渲染文本验证排版文案 |
| `rdnx_tutorial`、`rdnx_startup` | 首次启动路由、教程选项隔离、重试/退出/自然完成；不固定原始教程音符数量和音频校准值 |
| `rdnx_system_audio` | 空选曲回退 BGM 和失败音效与歌曲并行播放；不固定某个素材版本的时长 |
| `rdnx_replay` | 触摸记录与重放、签名/原始字节完整性、数据库关联/排名/保留规则、不重复保存；不固定 glyph 数量、颜色和滚动条样式 |

已删除 `side_visuals.cpp` 的原始闪烁时刻、Hold 透明度曲线、轨道交界逐像素和小节线坐标快照；其独立的音符 ID 查找边界合并进判定测试。显示测试中的音符美术、文字基线和粒子亮度组合扫描也已删除。装饰目录逐条动画扫描、周年标题形状、指定角色血量和 ImGui 顶点/滚动几何断言不再作为主仓库契约。主测试包没有原始素材转换测试注册；此类实验由对应 `tools/` 模块独立运行。

真实时间等待仅保留在需要操作真实 SDL 音频、启动/转场或播放器状态交接的集成路径。重复的第二次成功通关、第二次失败/普通结算和第三次教程退出流程已移除。新增测试应归入上述故障归属，避免在多个端到端流程中再次验证同一规则。
