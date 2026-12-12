# 构建与安装

构建命令默认在仓库根目录执行。Git 检出后先初始化子模块，再准备本地的 `assets/v1/`。移动端打包会读取这个目录，桌面开发构建也默认从这里加载。 [依赖初始化](../README.md#构建) · [素材准备](../tools/README.md)

## Windows 与 Linux

使用支持 C++23 的编译器、CMake 3.24 或更高版本、Ninja 和 Python 3。若系统有多个 Python，可加 `-DPython3_EXECUTABLE=<解释器路径>`。下面以单配置 Ninja 生成器为例。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L smoke --output-on-failure
```

运行 `build/bin/rdnx`，Windows 为 `build/bin/rdnx.exe`。可用 `--help` 查看启动参数，`--size 960x540` 临时指定窗口大小，`--fps 120` 临时指定帧率，`--stage 0` 直接进入选曲页。可用 `--assets SOURCE` 指定资源源，`--packages DIR` 指定曲包目录，`--themes DIR` 指定[游玩主题目录](themes.md)。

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

`settings.json` 和回放数据库位于同一个应用数据目录。没有设置文件或文件内容为 `{}` 时，游戏使用全部默认值。所有字段均可省略，包括 `gameOptions`、`librarySelection` 和 `decorations` 内的单项。例如 `{"gameOptions":{"mirror":true}}` 只启用镜像，其余设置沿用默认值。外部音乐包在移动端存放于该目录的 `music-packages/`，桌面默认扫描仓库根目录 `bundles/`。覆盖安装使用原有的数据目录。

| 平台 | 典型应用数据目录 |
| --- | --- |
| Windows | `%APPDATA%\rynamix\` |
| Linux | `$XDG_DATA_HOME/rynamix/`，默认 `~/.local/share/rynamix/` |
| Android | `Context.getFilesDir()`，主用户通常为 `/data/user/0/dev.rynamix/files/` |
| HarmonyOS | 应用沙箱的 `files/rynamix/` |

## 验证

```sh
ctest --test-dir build -L smoke --output-on-failure
ctest --test-dir build -L full --output-on-failure
ctest --test-dir build --output-on-failure -j 4
```

不带标签会执行全部 20 项。`smoke`/`full` 是执行门禁；`unit`/`component`/`integration` 是职责层次，两者相互独立。可用 `-L unit`、`-L audio`、`-L replay` 定位修改范围。`format`/`format-check` 包括测试的新目录。

### 只保留核心故障验证

自动验证集中在判定/输入错误、资源与持久化数据错误、播放控制错误，以及无法完成首次启动等故障。一个规则只在最低合适层次保留代表性边界，不因为已有契约名称就为每个控件、素材或参数组合单独建立用例。

| 目录 | 保留范围 |
| --- | --- |
| `unit/`（5 项） | 判定/评分/血量/Hold 和帧率无关性；排序和 Narrow；时钟逆变换与 BPM 无关运动；设置读写与缺省值；异步转场准备门控。使用合成数据，不初始化 SDL、加载素材或真实等待。 |
| `component/`（8 项） | 资源打包和 VFS、曲包命名空间/优先级、媒体解析、平台 IO/生命周期、音频播放/混音/预解码复用。 |
| `integration/`（7 项） | SDL 输入到判定、回放数据完整性、打包谱面 Hold 引用、首次/再次启动，以及 3 个应用场景：代表性设置保存/重启、系统挂起恢复、玩家暂停/继续/退出/重试。 |

不再保留粒子缓存像素等价、特效表现、装饰状态机、驱动回退、和弦高亮等单独的自动验证。独立的排序、语言/字形、曲包/单曲筛选、装饰、教程、系统音效和成功结算 UI 流程也已删除。这里明确放弃的是这些低优先级表现和逐控件验证；没有把它们转移到另一个默认执行标签或隐藏运行入口。

设置应用测试只保留滚动/slider 手势互斥、代表性鼠标和触摸输入、一次保存和重启，不再循环全部开关、枚举值和默认值。筛选与排序的计算规则留在合成数据测试；教程首次进入和完成留在启动流程，不再重复跑独立教程会话。

回放测试保留人工输入记录、一次真实回放完成、签名/字节校验、失败记录排除及数据库事务/保留隔离。记录和失败结果已经结算时，直接调用公开的结果阶段入口检验保存，避免重复等待与数据校验无关的横幅倒计时；真实回放仍验证自然完成。删除了另一轮 Auto 通关、缓存优化实验和元数据弹窗点击。暂停重试只检查清空判定并进入静默前导，不再次等待前导播放；启动流程已覆盖该等待。

### 本地减负对照

相对精简前的 `b2d4a43`，同一 Debug 构建、同机、相同 `ctest -j 4` 的一次前后对照如下。计时用于审查工作量变化，不是跨机器性能门槛。

| 指标 | 精简前 | 精简后 |
| --- | ---: | ---: |
| CTest 入口 | 36 | 20 |
| 独立应用场景 | 13 | 3 |
| 用例翻译单元 | 34 | 20 |
| 用例代码行（不含公共支持） | 3,305 | 2,071 |
| 断言调用位置 | 449 | 250 |
| 所有测试进程耗时之和 | 113.17 秒 | 31.81 秒 |
| 全套墙钟耗时（4 并发） | 28.85 秒 | 8.40 秒 |
| 单次回放测试 | 21.76 秒 | 6.28 秒 |

总进程耗时也下降，说明减少了实际执行和等待工作，而不仅是改变并发、标签或测试名称。后续增加测试应说明已有核心用例遗漏的具体故障；普通文案、像素、枚举排列和同一路径的参数穷举不进入主链路。

### 公共支持与登记

`support/` 提供统一入口、源位置/数值断言、SDL 生命周期、临时目录、应用夹具、有界等待及输入注入。`AppFixture` 的设置和数据库位于独立目录，外部音乐目录默认是空目录；需要外部曲包的组件/启动测试直接使用生成夹具。临时目录通过 RAII 清理，不能只随机化设置文件名却共享临时数据库。

真实音频条件使用 `waitUntil`，应用状态条件使用 `waitFor` 泵送帧，两者均有截止时间；暂停期间时钟不变化等负向断言保留必要观察间隔。非时间契约不通过固定长等待验证。

`packages/rdnx-tests/CMakeLists.txt` 登记游戏原生测试，生成 CTest 标签、超时、`test-catalog.tsv` 和应用分发表。CMake 拒绝缺少分类/契约、重复契约、未注册源码和 unit 的直接运行时依赖。登记约束只保证组织一致，不能替代测试价值判断。`build/bin/rdnx-test-app --list`（Windows 加 `.exe`）列出剩余 3 个应用场景；未知参数直接失败。

离线工具的构建开关统一由 `tools/CMakeLists.txt` 管理。资源打包、`rdnx_asset_pack` 工具测试及资源夹具生成在 `tools/assets/`，BGA 渲染器及其测试在 `tools/bga/`。游戏测试通过夹具目标依赖读取生成目录，生成脚本位于 `tools/assets/fixtures/`；测试音频原件保留在 `packages/rdnx-tests/data/`。

原始素材提取、转换和版本对齐实验留在 `tools/`，不由主 CTest 注册。例如，具备缓存及依赖时独立运行 `python -m tools.extract.dynamix3.bga.test_bga_profiles`。
