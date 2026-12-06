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
ctest --test-dir build -L full --output-on-failure
```

不带标签运行 `ctest --test-dir build --output-on-failure` 会执行完整套件。`smoke`/`full` 表示执行门禁；`unit`/`component`/`integration` 表示职责层次，两者相互独立。可用 `-L unit` 单独运行规则测试，或用 `-L audio`、`-L replay` 等领域标签定位修改范围。

### 测试边界与统一支持

主测试包位于 `packages/rdnx-tests/`：

| 目录 | 职责和依赖边界 |
| --- | --- |
| `unit/` | 合成数据上的判定、排序、修饰、时间换算和设置迁移。不得初始化 SDL、读取打包资源或依赖真实等待；直接传入时间参数验证规则。 |
| `component/` | 直接验证资源、原生音频、渲染适配、缓存及动画状态机。使用合成夹具或游戏打包内容，不启动完整应用来验证局部规则。 |
| `integration/` | 输入接线、数据库回放、打包谱面和启动流程。`app/` 只覆盖必要的控件输入、持久化和跨页面状态交接。 |
| `support/` | 唯一的进程入口、带源文件/行号的断言、数值诊断、临时目录、应用夹具、有界等待、输入注入、SDL/渲染生命周期和像素读取。测试文件实现 `testMain()` 或登记的应用场景，不另写异常处理入口。 |

`support/fixtures.h` 的 `TempDirectory` 拥有独立临时目录并在异常退出时清理。`AppFixture` 把设置和 `replays.sqlite3` 放在这个目录中，默认使用空的外部曲包目录；外部曲包场景必须显式指定生成的夹具。禁止仅随机化设置文件名后将多个应用测试放在同一临时目录，共享应用数据库。

真实音频条件使用 `waitUntil`，应用条件使用 `waitFor` 泵送帧；两者均有墙钟截止时间和失败位置诊断。暂停期间时钟不变化等负向时间断言保留必要的观察间隔。点击事件的处理帧和控件动画间隔集中在 `support/app.cpp`，不得在每个场景重复实现。规则测试不使用这些应用等待工具。

### 登记、覆盖归属和准入

`packages/rdnx-tests/CMakeLists.txt` 是唯一测试登记入口。每项测试必须声明层次、领域、门禁和一个具体的故障契约；`cmake/Contracts.cmake` 统一生成标签、超时和原生运行环境。CMake 会拒绝重复契约、缺少分类的登记、规则测试中的直接运行时依赖，以及未被构建目标引用的测试源文件。契约名称不同不等于覆盖必然不同，仍需在评审时检查语义重叠。

应用场景通过 `rdnx_app_case` 登记，自动生成 CTest 命令和 C++ 分发表，不再维护两份参数列表。`build/bin/rdnx-test-app --list`（Windows 加 `.exe`）显示可运行场景及故障契约；未知或缺失参数直接失败，不能静默执行默认用例。配置生成的 `build/packages/rdnx-tests/test-catalog.tsv` 可用于审查全部登记。

保留测试的主要归属如下，UI 不再重测相同的计算规则：

| 关注点 | 主要归属 | 应用层只验证 |
| --- | --- | --- |
| 判定、血量、评分、Hold 与帧率无关性 | `unit/judgment.cpp` | SDL 输入接线、系统暂停、玩家暂停 |
| 排序、Narrow、小节时钟、BPM 与和弦 | `unit/song_features.cpp`、`geometry.cpp`、`scroll.cpp`、`chords.cpp` | 排序/搜索后选择与难度的连续性 |
| 设置兼容和缺省值 | `unit/settings.cpp` | 控件保存、重启恢复、滑动与 slider 手势互斥 |
| 资源/曲包/媒体解析 | `component/resources.cpp`、`music_packages.cpp`、`chart_media.cpp`，资源打包往返 | 筛选控件、选择跨重启恢复；少量打包谱面引用完整性单独验证 |
| 音频播放、淡出、预解码、离线混音 | `component/audio_playback.cpp`、`audio_fade.cpp`、`hit_sound.cpp` | 空选曲、失败音效、结算 BGM 和重试时的曲目交接 |
| 转场、缓存、Hold 特效、驱动回退 | `component/scene_transition.cpp`、`particles.cpp`、`hit_effects.cpp`、`renderer.cpp` | 页面交接与输入门控 |
| 装饰动画与碰撞状态机 | `component/decorations.cpp` 的合成描述符和显式 dt | 装饰页面与选择持久化 |
| 平台、回放、首次启动与教程 | 平台组件，以及各自的应用集成入口 | 记录完整性、排名/保留隔离、首次启动路由和用户选项恢复 |
| 本地化 | 语言切换、保存标签、格式化和打包字体缺字 | 不固定翻译文案、字形顶点数量或颜色 |

新增测试必须能说明“什么用户可见或数据完整性故障会使它失败”，并说明已有用例为什么不能发现该故障；找不到独立故障契约时，合并到已有测试或不新增。优先在最低可用层次验证，不为同一个规则叠加 UI 全流程。必要时对生产实现的副本注入小范围错误验证断言敏感性；测试通过和登记完整本身都不能证明测试必要。

本轮在独立临时编译产物中分别移除了时间偏移和 BPM 归一化：`rdnx_geometry`、`viewer_scroll` 均按预期失败，且报告源位置与实际/期望值。重复契约、缺失契约、unit 引入 App 和未知场景参数的负向探针也均被拒绝。这些证据验证代表性契约及框架约束，不代表已经证明所有未来测试都无冗余。

原始素材提取、转换、版本对齐和视觉快照不属于主游戏测试包。对应实验留在 `tools/`，例如具备原始缓存和 Python 依赖时，独立运行 `python -m tools.extract.dynamix3.bga.test_bga_profiles`。主 CTest 不注册这些实验。
