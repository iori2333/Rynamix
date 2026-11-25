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

通过 IDE 调试时，可先运行 `bash harmonyos/build.sh --assets-only` 生成 rawfile 下的 `resources.rpak`，再运行 `entry`。应用包名为 `dev.rynamix.game`。签名 HAP 的输出目录是 `harmonyos/entry/build/default/outputs/default/`。两种移动端构建默认都内置 `dynamix`、`dynamix.wave-test` 和 `dynamix.extra`。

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
ctest --test-dir build -R 'viewer_timing|viewer_scroll|rdnx_replay|rdnx_decorations' --output-on-failure
```

`format` 和 `format-check` 处理 `packages/` 内的 C/C++ 源文件。少量代表性谱面用于快速回归，依赖完整曲库的测试使用 `exhaustive` 标签。
