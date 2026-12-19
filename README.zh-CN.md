# Rynamix

[English](README.md) | 简体中文

Rynamix 是对 C4Cat 三轨下落式音游 Dynamix 的非官方复刻，面向横屏手机和平板，也可在桌面运行。游戏包含选曲与段位、三轨游玩、判定与结算、输入回放、主页装扮，以及游戏内 ZIP 曲包、独立单曲与主题包的导入和删除。核心使用 C++23 和 SDL3，界面由 `rdnx-ui` 构建。

原作与原版素材的权利归各自权利人所有。Git 仓库仅包含源码、JSON Schema 以及素材生成与打包工具。运行所需的本地素材位于 `assets/v1/`。详见[素材工具](tools/README.zh-CN.md)。

## 构建

从仓库根目录初始化子模块。桌面构建需要支持 C++23 的编译器、CMake 3.24 或更高版本、Ninja 和 Python 3。各平台默认在编译前调用宿主机的 `clang-format` 检查源码，详见[源码组织与格式检查](docs/zh-CN/development.md#源码组织与格式检查)。

```sh
git submodule update --init
git -C third_party/sdl3_ttf submodule update --init --depth 1 -- external/freetype
git -C third_party/sdl3_image submodule update --init --depth 1 -- external/jpeg external/libwebp

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

运行前若尚未生成默认主题与空曲包索引，先执行以下命令生成 `assets/v1/`：

```sh
python -m tools.assets.generate
```

| 平台 | 构建与运行 |
| --- | --- |
| Windows / Linux | 运行 `build/bin/rdnx.exe` 或 `build/bin/rdnx` |
| Android | 配置 Android SDK 后，在 `android/` 中执行 `./gradlew :app:assembleDebug`（Windows 使用 `gradlew.bat`） |
| HarmonyOS | 在 Windows 配置 DevEco Studio 和签名，再从仓库根目录执行 `bash harmonyos/build.sh` |

SDK 版本、构建产物、安装和测试命令见[构建与架构](docs/zh-CN/development.md)。

## 项目结构

| 路径 | 内容 |
| --- | --- |
| `desktop/` | 桌面端入口与命令行参数 |
| `packages/rdnx/` | 移动端共享入口（`rdnx-app`）、应用流程、主题/曲包/段位/装扮资源加载、媒体播放控制、场景协调、页面数据与动作处理 |
| `packages/rdnx-game/` | 谱面变换、单局模拟、输入录制与重演、判定线、场地与音符绘制、打击特效及结束演出 |
| `packages/rdnx-ui/` | [界面组件与布局](docs/zh-CN/development.md#界面组件与布局)、菜单页面、SVG 图标与排版、评级与装扮动画、游玩 HUD 与暂停层、背景合成和页面转场 |
| `packages/rdnx-render/` | 逻辑画布、图像与字体、动画采样、粒子、批量绘制、视频播放与上传、帧率控制、离屏合成、音频解码与混音，以及 SDL3 后端 |
| `packages/rdnx-platform/` | 平台窗口、虚拟文件系统（`Vfs`）、生命周期、后台任务（`Task`）、曲包与主题发现，以及平台视频解码接口 |
| `packages/rdnx*/tests/` | 各包的单元和组件测试，应用全流程集成测试在 `packages/rdnx/tests/integration/` |
| `packages/rdnx-tests/` | 共享测试库，提供入口、断言、临时目录、有界等待和 `rdnx_test` CTest 登记函数 |
| `android/`、`harmonyos/` | 移动端应用工程 |
| `schemas/v1/` | 版本化 Draft 2020-12 [JSON Schema](docs/zh-CN/resources.md#json-schema)，覆盖全部运行与曲包清单 |
| `third_party/`、`cmake/` | 第三方依赖与 CMake 配置模块 |
| `tools/` | [默认主题生成、资源与曲包打包以及测试夹具工具](tools/README.zh-CN.md) |
| `docs/` | [项目文档](docs/zh-CN/README.md) |
