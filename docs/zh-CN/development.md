# 构建与架构

[English](../development.md) | 简体中文

构建命令默认在仓库根目录执行。Git 检出后先初始化子模块。运行游戏或生成移动端安装包前，若尚未准备 `assets/v1/`，先执行 `python -m tools.assets.generate` 生成默认主题素材。详见[构建说明](../../README.zh-CN.md#构建)与[素材工具](../../tools/README.zh-CN.md)。

## 源码组织与格式检查

各包通过 `rdnx_library`（`CONFIGURE_DEPENDS`）自动收集 `src/` 内的 `.cpp` 文件。新增或移除文件后，下一次构建会自动更新目标。`rdnx-platform` 编译公共代码（含后台任务模块 `dnx::Task`）、桌面或移动端共用代码以及当前系统后端。`rdnx-render` 显式选择后端目录（`sdl3`）。移动端与桌面入口分别编译；测试通过 `rdnx_test` 登记名称、标签和夹具。

桌面和移动端构建默认先执行 `format-check`。宿主机的 `clang-format` 根据仓库根目录 `.clang-format` 检查 `desktop/` 和各包的源码、头文件与测试。检查失败会阻止构建并保留源文件；成功后按文件缓存结果，修改样式配置会使缓存失效。

```sh
cmake --build build --target format-check
cmake --build build --target format
```

只有手动执行 `format` 会改写文件。可用 `-DRDNX_CLANG_FORMAT=<可执行文件路径>` 指定工具，或用 `-DRDNX_FORMAT_CHECK=OFF` 关闭构建前自动检查。

## 游玩帧诊断

`RDNX_DIAGNOSTICS` 默认关闭。只有显式开启的 Debug 构建会编译游玩帧计时、慢帧日志和 CSV 导出。Release、RelWithDebInfo 等配置即使共用同一构建目录也会排除这些代码。

```sh
cmake -S . -B build/diagnostics -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRDNX_DIAGNOSTICS=ON
cmake --build build/diagnostics --target rdnx
```

移动端调试时，可将 `-DRDNX_DIAGNOSTICS=ON` 加入 Android 的 `externalNativeBuild.cmake.arguments` 或 HarmonyOS 的 `externalNativeOptions.arguments`。切回普通 Debug 构建时，显式传入 `-DRDNX_DIAGNOSTICS=OFF` 清除缓存。

诊断构建输出带 `GameFrame` 标记的关键帧与慢帧日志。需要逐帧数据时，在启动前于 `settings.json` 同级创建 `gameplay-trace/` 目录。每局从进入游玩记录到首次判定后 12 帧（最多 2,048 帧），后台任务按模式覆盖写入 `manual.csv`、`auto.csv` 或 `replay.csv`（`song` 为秒，帧间隔与各阶段耗时为毫秒）。

## Windows 与 Linux

需要支持 C++23 的编译器、CMake 3.24+、Ninja 和 Python 3。若系统有多个 Python，可传 `-DPython3_EXECUTABLE=<解释器路径>`。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L smoke --output-on-failure
```

运行 `build/bin/rdnx`（Windows 为 `build/bin/rdnx.exe`）。可用 `--help` 查看启动参数，如 `--size 960x540`、`--fps 120`、`--stage 0`（直接进入选曲页）、`--assets SOURCE`、`--packages DIR` 和 `--themes DIR`（见[游戏主题包](themes.md)）。

配置时可用 `-DBUILD_TESTING=OFF` 停用测试，或用 `-DRDNX_ASSET_TOOLS=OFF` 关闭桌面 `pack-assets` 目标并保留本地素材路径。

### Windows 安装器与便携包

运行 [desktop/package-windows.ps1](../../desktop/package-windows.ps1) 可构建 Release 安装包，程序默认从安装目录（`rdnx.exe` 同级）读取 `resources.rpak`、`bundles/` 与 `themes/`：

```powershell
powershell -ExecutionPolicy Bypass -File desktop/package-windows.ps1
```

检测到 Inno Setup 6（`ISCC.exe`，可通过 `winget install JRSoftware.InnoSetup` 或 `scoop install inno-setup` 安装）时，CPack 会生成每用户安装器（默认安装到 `%LOCALAPPDATA%\Programs\Rynamix`），无需管理员权限即可在游戏内向 `bundles/` 和 `themes/` 导入/删除 ZIP。未安装 `ISCC.exe` 或传入 `-Format zip` 时，自动生成便携 ZIP 包。

- 安装目录中 `rdnx.exe` 同级的 `bundles/` 与 `themes/` 默认保持为空目录，卸载时保留用户导入内容。
- CPack Inno Setup 配置位于 [cmake/Packaging.cmake](../../cmake/Packaging.cmake) 和 [cmake/windows/rynamix.iss](../../cmake/windows/rynamix.iss)。

## Android

Android 工程使用 Gradle Wrapper。需要 JDK 17+、PATH 中的 `python`、SDK Platform 36、Build Tools 36.0.0、NDK 28.2.13676358 和 CMake 3.31.6。在 `android/local.properties` 配置 `sdk.dir`。应用面向 ARM64，`minSdk` 为 24。详见 [android/app/build.gradle](../../android/app/build.gradle)。

```sh
cd android
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

Windows 使用 `gradlew.bat`。Gradle 的 `packageResources` 任务在构建时调用 `tools.assets.pack --core-only`，从 `assets/v1/` 生成 APK 内的 `assets/resources.rpak`（打包公共资源、默认主题和存在时的可选教程）。外部曲包和主题可在游戏内直接导入 `.zip`，或放入应用数据目录的 `music-packages/` 和 `themes/`。应用包名为 `dev.rynamix`。

## HarmonyOS

HarmonyOS 工程面向 ARM64，目标与最低兼容 SDK 均为 API 26.0.0。在 Windows 安装 DevEco Studio 与配套 SDK，打开 `harmonyos/` 并在 **Project Structure > Signing Configs** 配置签名；若使用自定义签名方案，确保 `harmonyos/build-profile.json5` 中的 `signingConfig` 与之对应。

在仓库根目录用 Git Bash 运行（可用 `DEVECO_STUDIO_HOME` 和 `PYTHON` 覆盖路径）：

```sh
bash harmonyos/build.sh
hdc install -r harmonyos/entry/build/default/outputs/default/entry-default-signed.hap
```

脚本调用 `tools.assets.pack --core-only` 生成 `entry/src/main/resources/rawfile/resources.rpak`，再执行 `ohpm` 和 Hvigor。通过 IDE 调试时先运行 `bash harmonyos/build.sh --assets-only` 刷新 `resources.rpak`，再运行 `entry`。签名 HAP 输出在 `harmonyos/entry/build/default/outputs/default/`。

外部曲包 ZIP 可在游戏内直接导入，或在游戏关闭时推送到应用沙箱：

```sh
app=dev.rynamix.game
dest=data/storage/el2/base/files/rynamix/music-packages
hdc shell -b "$app" "mkdir -p $dest"
hdc file send -b "$app" "bundles/example.pack.zip" "$dest/"
```

## 本地数据

`settings.json` 与 `replays.sqlite3` 位于同一应用数据目录。缺失设置文件或内容为 `{}` 时全部使用默认值，所有字段（包括 `gameOptions`、`librarySelection`、`decorations` 内的单项）均可省略。外部曲包在移动端位于 `music-packages/`，桌面默认扫描仓库根目录 `bundles/`；外部主题位于 `themes/`。

| 平台 | 典型应用数据目录 |
| --- | --- |
| Windows | `%APPDATA%\rynamix\` |
| Linux | `$XDG_DATA_HOME/rynamix/`（默认 `~/.local/share/rynamix/`） |
| Android | `Context.getFilesDir()`（通常为 `/data/user/0/dev.rynamix/files/`） |
| HarmonyOS | 应用沙箱 `files/rynamix/` |

## 应用目录

各平台构建目标均为 `rdnx`，共用 `packages/rdnx/` 中的静态库 `rdnx-app`，应用测试直接链接该静态库。

- 桌面端由 `desktop/main.cpp` 解析命令行参数，默认进入启动页，也可直达指定页面或曲目。
- Android 与 HarmonyOS 共用 `packages/rdnx/src/entry.cpp`（分别由 `librdnx.so` 与 `libmain.so` 导出 `SDL_main`），默认以 `StartupMode::Interactive` 启动。

`packages/rdnx/src/` 按职责划分：

- `assets/`：读取主题、字体、图像、动画、曲包、段位、谱面、教程与装扮，提供游戏内 ZIP 导入/删除（`package_import.cpp`），维护本地化文案及封面/缩略图缓存。
- `data/`：用户设置、游玩选项、曲库筛选与选择状态、装扮选择及 SQLite 回放存储。
- `game/`：页面导航、输入路由、选曲与段位逻辑、段位奖励解锁和页面视图模型绑定。
- `render/`：窗口与设备生命周期、BGA 调度和场景协调。
- `audio/`：音乐、试听与打击音效的预载和播放。

## 单局模拟

`rdnx-game` 是独立的静态库，不依赖窗口、音频设备或文件系统。应用解析谱面并调用 `prepareChart`，以变换后的谱面校验回放签名。`Session` 持有 `PreparedChart` 并在重试时复用；角色血量修正、段位初始血量、场地宽度、播放倍率及结束演出时长由 `Session::start` 传入。

- `src/session/session.cpp`：推进预滚、歌曲时钟与结束演出，通过 `takeResult()` 一次性交付成绩、血量及可选录制帧。
- `src/session/input.cpp`：使用单调时钟纳秒值处理每帧指针输入、录制和回放。
- `src/rules/`：手动与 Auto 判定、Hold/Mixer 追踪、计分与血量规则。
- `src/render/`：`PlayfieldRenderer` 预计算多押标记、小节辅助线和按 Hold 尾覆盖的分块音符索引，绘制时依次提交场地、辅助线、Hold、音符、闪光、滑块边框、粒子、滑块本体和结束演出。
- `rdnx/src/assets/playfield_assets.cpp`：解析主题槽位与动画、处理整组回退并持有纹理，每帧以 `PlayfieldVisuals` 借给游戏渲染。节拍光晕、侧轨提示、音符淡入淡出和 Hold 填充切换由 `rdnx-game` 计算。应用最后绘制 HUD，失败演出期间隐藏 HUD。
- `Session::backgroundTime()` 驱动 BGA 时间轴，进入结束演出时返回空值以冻结画面。`rdnx-app` 解析循环区间和平台解码器，`rdnx-render` 的 `VideoPlayer` 管理后台线程解码、缓冲、循环和跳转，`ui::Background` 负责居中裁切、混合和遮罩。

## 界面组件与布局

`rdnx-ui` 仅依赖 `rdnx-render` 公开接口。启动页、选曲、段位、设置、装扮、结算、游玩 HUD 与暂停层均由组件库构建。应用持有 `ui::Context` 与页面实例，提供文案、字体、输入和画布，UI 包不直接访问主题、设置、谱面或存储。

选曲与段位共用 `SelectionPage` 并采用定高虚拟列表。实现按职责分为 `src/components/`、`src/interaction/`、`src/layout/`、`src/style/` 和 `src/screens/`。

排版统一使用 `1920 × 1080` 逻辑单位。单行文字按行高居中，上下成对文字使用 `dnx/ui/typography.h` 中的 `TextLine` 和 `textPairY`（常规间距 16，紧凑按钮 `TextSpacing::Compact` 取 12）。按钮与滑块通过 `Style::drawUnderline` 绘制 3 逻辑像素下划线。

固定控件作为页面成员存在，构造函数组织布局和回调，`update()` 只同步展示状态：

```cpp
#include "dnx/ui/layout.h"

namespace dnx::ui {
enum class MenuAction { Back };

class SamplePage final : public Page {
public:
  SamplePage() {
    setBody(content_);
    setFooter(back_);
    content_.add(description_);
    back_.onClick = [this] { actions_.push(MenuAction::Back); };
  }

  void update(std::string_view title, std::string_view description,
              std::string_view back) {
    setTitle(title);
    description_.setText(description);
    back_.setText(back);
  }

  auto takeActions() { return actions_.take(); }

private:
  Column content_{Scroll::Enabled};
  Label description_;
  Button back_;
  ActionQueue<MenuAction> actions_;
};
} // namespace dnx::ui
```

关键生命周期约定：

- `ui::Fonts` 按 `Style::sizes` 缓存字号，标题字体缺字时回退到正文字体；仅在首次加载或字体/样式/度量变更时调用 `context.setStyle(style)`。
- 通过 `context.mount(page)` 挂载根页面、离页时 `context.unmount()`；输入前调用 `context.layout(canvas)`，随后按逻辑坐标分发 `press`、`move`、`release`、`hover`、`scroll` 与 `context.advance(dt)`。
- `Row` / `Column` 先按内容测量再按正权重分配剩余空间；`ScrollView`、`VirtualList` 和装扮目录在右侧叠绘滚动条。
- `Menu` 可锚定到任意已挂载组件并回收可见行；`Icon` 通过 `IconCache` 按二次幂像素尺寸缓存 SVG 纹理并在设备重置时保留原始数据。
- `SettingsPage`（`dnx/ui/screens/settings.h`）分离选项 ID 与本地化 `SettingsLabels`，通过 `ChoiceGroup`、`Select` 和 `Slider`（`EditPhase` 区分预览/提交/取消）驱动设置项，并在缺失教程资源时禁用教程按钮。
- 控件按最小影响范围通知上下文失效：

| 变更 | 控件调用 | 工作范围 |
| --- | --- | --- |
| 颜色、按压/悬停态、纯视觉动画 | `invalidatePaint()` | 仅重绘，保持测量与位置 |
| 滚动或位置变化 | `invalidatePlacement()` | 重新放置受影响分支，复用尺寸 |
| 文案、间距、子项增删 | `invalidate()` | 沿父链重新测量，约束未变分支复用缓存 |

- `ui::ScreenHost` 管理前景纹理缓存与整页转场时钟，`context.needsRedraw()` 为假时复用缓存，弹层单独合成，动态游玩通过 `drawImmediate` 直接绘制。页内渐隐使用 `ui::Fade` 与 `ui::ContentSwitch<Key>`。

单独运行 UI 测试：

```sh
cmake --build build --target rdnx-test-ui-layout rdnx-test-ui-components rdnx-test-ui-settings rdnx-test-ui-screens
ctest --test-dir build -L rdnx-ui --output-on-failure
```

## 渲染与音频

- **`rdnx-render`**（`include/dnx/render/`）提供 `Device`、`Canvas`、`Texture`、`Image`、`Font`、`VideoPlayer`、动画/粒子求值器和 `AudioDevice`。SDL3 后端集成 `SDL3_image`（图像与 SVG 栅格化）、`SDL3_ttf`（内置 FreeType）和 `SDL3_mixer`（使用自带 `stb_vorbis` 解码单一逻辑流 Ogg Vorbis）。
- 渲染与纹理所有权留在渲染线程；`render::Image` 解码拼接与 `AudioClip` 解码在 `dnx::Task` 后台异步执行。
- 平台硬件视频解码器在工作线程填充可复用的 `NV12` / `P010` 帧，由渲染线程通过 `Device::uploadVideo` 上传。
- `Device::setFrameMode` 与 `Device::present()` 负责 VSync、不限帧、限帧节拍与 FPS 采样。
- `AudioTrack` 支持播放、暂停、跳转、循环、变速和淡入淡出；`VoicePool` 预分配并轮换打击声部（Tap/Hold 两路、Chain 两路）。
- `Device::offscreen` 离屏画布与 `AudioDevice::offline` 离线混音支持无窗口、无音频硬件的确定性组件测试。

## 测试与验证

```sh
ctest --test-dir build -L smoke --output-on-failure
ctest --test-dir build -L full --output-on-failure
ctest --test-dir build --output-on-failure -j 4
```

标签按执行范围（`smoke`、`full`、`tools`）、层次（`unit`、`component`、`integration`）及子系统（`rdnx-game`、`rdnx-ui`、`rdnx-render`、`rdnx-platform`、`rdnx-app`、`audio`、`replay`、`resources`、`themes`、`settings` 等）划分。

| 目录 | 覆盖范围 |
| --- | --- |
| `packages/*/tests/unit/` | 纯计算逻辑：判定、谱面变换、时钟、排序、设置解析、动画采样、转场与 `Task` 调度（无需 SDL 或资源 IO） |
| `packages/*/tests/component/` | 离屏 SDL 绘制、VFS/资源、曲包/谱面/导入校验、平台 IO、音频播放与混音、UI 布局与页面 |
| `packages/rdnx/tests/integration/` | 端到端应用流程：指针输入到判定、回放录制与重播、主题切换、启动与可选教程、设置持久化、挂起恢复与段位游玩 |
| `tools/assets/` | Python 回归测试：`rdnx_theme_assets`、`rdnx_asset_pack`、`rdnx_json_schemas` |

各 C++ 测试链接 `rdnx-tests` 并实现 `int testMain()`；集成测试链接 `rdnx-app-test-fixture`（`test::initApp`），将设置、SQLite 数据库与外部包/主题目录隔离在临时目录中。

测试夹具由 `tools/fixtures/` 在构建目录合成：`make_app.py` 生成 `fixtures/app.zip`（字体取自 `third_party/imgui/misc/fonts/Roboto-Medium.ttf`，配合合成谱面、教程、主题与 WAV 音频）；`make_music_packages.py`、`make_themes.py`、`make_resources.py` 分别生成外部曲包、主题与归档夹具。
