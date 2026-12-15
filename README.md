# Rynamix

Rynamix 是对 C4Cat 三轨下落式音游 Dynamix 的非官方复刻，面向横屏手机和平板，也可在桌面运行。游戏包含选曲、三轨游玩、判定与结算、回放和主页装扮。核心使用 C++23 和 SDL 3，界面由 `rdnx-ui` 构建。

原作与原版素材的权利归各自权利人所有。Git 仓库包含代码和工具。运行所需的本地素材位于 `assets/v1/`。 [素材准备](tools/README.md)

## 构建

从仓库根目录初始化依赖。桌面构建需要 C++23 工具链、CMake 3.24 或更高版本、Ninja 和 Python 3。各平台默认使用宿主机的 `clang-format` 检查源码，详见[源码与格式检查](docs/development.md#源码与格式检查)。

```sh
git submodule update --init
git -C third_party/sdl3_ttf submodule update --init --depth 1 -- external/freetype
git -C third_party/sdl3_image submodule update --init --depth 1 -- external/jpeg external/libwebp

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

没有游戏素材时，可用 `-DRDNX_WITH_ASSETS=OFF` 编译并用合成数据验证。Android 和 HarmonyOS 也可生成不带游戏资源的安装包，见[无素材构建](docs/development.md#无素材构建)。

| 平台 | 构建与运行 |
| --- | --- |
| Windows / Linux | 运行 `build/bin/rdnx.exe` 或 `build/bin/rdnx` |
| Android | 配置 Android SDK 后，在 `android/` 中执行 `./gradlew :app:assembleDebug`，Windows 使用 `gradlew.bat` |
| HarmonyOS | 在 Windows 配置 DevEco Studio 和签名，再从仓库根目录执行 `bash harmonyos/build.sh` |

SDK 版本、构建产物、安装和测试命令见 [构建与安装](docs/development.md)。

## 项目结构

| 路径 | 内容 |
| --- | --- |
| `desktop/` | 桌面端入口和命令行 |
| `packages/rdnx/` | 移动端共享入口、应用流程、主题和歌曲资源加载、媒体播放控制、场景组合、页面数据与动作处理 |
| `packages/rdnx-game/` | 谱面变换、单局模拟、输入录制与重演、判定线、场地与音符绘制、打击特效及结束演出 |
| `packages/rdnx-ui/` | [类组件与布局](docs/development.md#界面组件与布局)、菜单页面、图标和字体、等级与装扮动画、游玩 HUD 与暂停、背景合成和页面转场 |
| `packages/rdnx-render/` | 逻辑画布、图片与文字、动画采样、粒子、批量绘制、视频播放与上传、帧率控制、离屏合成、音频解码与混音，以及 SDL3 后端 |
| `packages/rdnx-platform/` | 各平台的窗口、资源、生命周期和视频接口 |
| `packages/rdnx*/tests/` | 各包的单元和组件测试，应用全流程测试在 `packages/rdnx/tests/integration/` |
| `packages/rdnx-tests/` | 共享测试库，提供入口、断言、夹具和 CTest 登记函数 |
| `android/`、`harmonyos/` | 移动端应用工程 |
| `third_party/`、`cmake/` | 第三方依赖与构建配置 |
| `tools/` | [素材整理、打包与离线渲染工具](tools/README.md) |
| `docs/` | [项目文档](docs/README.md) |
