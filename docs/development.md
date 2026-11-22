# 开发

## 构建与格式

首次检出后，从仓库根目录初始化子模块和构建所用的编解码库。

```sh
git submodule update --init
git -C third_party/sdl3_mixer submodule update --init --depth 1 -- external/ogg external/vorbis
git -C third_party/sdl3_image submodule update --init --depth 1 -- external/jpeg external/libwebp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
cmake --build build --target format
cmake --build build --target format-check
ctest --test-dir build -L smoke --output-on-failure
```

桌面应用输出到 `build/bin/rdnx`，Windows 为 `rdnx.exe`。
`packages/.clang-format` 仅声明 `BasedOnStyle: LLVM`。
格式化目标枚举 `packages` 内各项目 `src` 和 `include` 中的 C/C++ 文件。

## HarmonyOS 手机和平板

原生工程位于 `harmonyos/`。目标和最低兼容版本均为 API 26.0.0，通过 DevEco Studio 配套 SDK 构建 ARM64 HAP。
在 Windows 上安装 DevEco Studio，准备好 `assets/v1/` 和 Git 子模块，然后在 Git Bash 中从仓库根目录运行：

```bash
bash harmonyos/build.sh
```

脚本使用与 Android 相同的三个内置音乐包生成 `resources.rpak`，再运行 ohpm 和 Hvigor。
可用环境变量 `DEVECO_STUDIO_HOME` 指定安装目录，或用 `PYTHON` 指定 Python 解释器。产物位于
`harmonyos/entry/build/default/outputs/default/`。

真机调试时，先执行 `bash harmonyos/build.sh --assets-only`，再用 DevEco Studio 打开 `harmonyos/`。
在 **Project Structure > Signing Configs** 配置本机调试签名，连接已开启 USB 调试的手机或平板后运行 `entry`。
若构建仍提示找不到签名配置，在 `harmonyos/build-profile.json5` 的 `app.products` 中为 `default` 产品设置 `signingConfig`，值与本机签名方案名称一致。
签名方案引用和凭据应保留在本机。用于上架的构建使用 DevEco Studio Release 和发布签名。

真机优先验证横屏两向的菜单布局、三面同时触控、整曲判定、切入后台后的暂停恢复，以及重启后读取设置和回放。
外部曲包沿用应用沙箱中的 `music-packages/` 扫描目录。

## 项目结构

根 CMake 汇总第三方依赖和 `packages`，每个目标在自己的目录中维护 CMake 文件。

| 项目 | 职责 | 直接依赖 |
| --- | --- | --- |
| `rdnx` | SDL 程序入口、命令行；桌面为可执行文件，Android 和 HarmonyOS 为共享库 | rdnx-app |
| `rdnx-app` | 完整的平台无关游戏实现 | rdnx-platform、SDL3_mixer、Dear ImGui、nlohmann/json |
| `rdnx-platform` | 资源与配置路径、文件读写、窗口、平台初始化和生命周期通知 | SDL3、PhysicsFS |
| `rdnx-tests` | 按场景拆分的原生验证程序 | 对应被测目标 |

`rdnx-app/src` 按职责分为四个目录，不再单独生成 audio/data/render 目标：

- `audio/`：音乐、打击音效与混音。
- `data/`：谱面、配置、判定、游戏选项与几何计算。
- `render/`：场地、音符、光效和通用控件。
- `game/`：页面、共享状态、输入和页面切换。

`app_state.h` 定义共享状态；`app.h` 负责应用流程。
选曲页分别绘制搜索、排序菜单、列表、曲目信息、难度和游戏选项。
设置页将显示与音频/谱面分段分别实现，交互测试位于 `rdnx-tests/src/interface/`。

## 平台边界

游戏通过 `rdnx-platform/include/dnx/platform.h` 使用平台服务，通过 `resources.h` 使用 VFS。
`common.cpp` 基于 SDL 提供 UTF-8 文件读写、配置目录和生命周期事件队列。
JSON、图片、字体和音频统一以 `ResourceId` 访问；VFS 将目录或 ZIP 归档映射到同一命名空间，音频通过 `MIX_LoadAudio_IO` 加载资源流。

CMake 按目标平台选择一个实现文件：

| 实现 | 平台行为 |
| --- | --- |
| `windows.cpp` | UTF-8 控制台、桌面资源根目录、可缩放窗口、最小化/恢复通知 |
| `linux.cpp` | 桌面资源根目录、可缩放窗口、最小化/恢复通知 |
| `android.cpp` | APK 内资源包挂载、横屏全屏窗口、进入后台/回到前台通知 |
| `harmonyos.cpp` | HAP 内资源包挂载、全屏窗口、触摸时钟转换、游戏音频用途提示和前后台通知 |

生命周期通过 SDL event watch 接收，再交给游戏主线程处理。
进入后台时冻结游戏时间并暂停音频；回到前台后恢复选曲试听和结算音乐，游玩保持暂停，等待玩家继续。
Android 的 Activity 和 APK 打包位于 `android/`，HarmonyOS 的 UIAbility 和 HAP 打包位于 `harmonyos/`。Linux 已提供条件编译实现。

设置和回放使用 SDL 的应用存储目录。Windows 通常为 `%APPDATA%\rynamix\`，Linux 为 `$XDG_DATA_HOME/rynamix/`，未设置时为 `~/.local/share/rynamix/`。HarmonyOS 使用应用沙箱下的 `files/rynamix/`。Android 的 SDL 后端直接返回 `Context.getFilesDir()`，主用户通常为 `/data/user/0/dev.rynamix/files/`。两种移动平台的外部曲包都放在各自应用存储目录下的 `music-packages/`。

菜单由 `TouchUi` 统一处理 SDL 触摸事件。可滚动的 ImGui 子窗口和弹层自动支持拖动与惯性，应用不需要在每页实现滚动手势。滑块在绘制后登记其命中区域，手指横拖调值，纵拖滚动所在窗口。新控件应沿用 16:9 画布坐标与共用的触控尺寸。曲目详情和设置的主要操作留在滚动区外。

回放数据库 `replays.sqlite3` 位于设置文件旁。SQLite 3.54.1 使用官方公共领域 amalgamation，谱面原始文件的 SHA-256 由 PicoSHA2 1.0.1 计算。索引按包限定的曲目 ID、谱面 ID、SHA-256 和难度查分数。每个匹配组合独立保留五条，旧版谱面和发生 ID 冲突的第三方谱面记录仍可留在库中。元数据查询无需加载输入，选中某一条后才读取版本化输入数据。

CMake 通过 `FetchContent` 获取 SQLite、PicoSHA2 和 nlohmann/json 单头文件，并校验 SHA-256。开启 BGA 工具时还会获取 GLM。同一个构建目录会复用下载缓存。离线构建可通过对应的 `FETCHCONTENT_SOURCE_DIR_*` 指向准备好的源码。

各平台共用含 HarmonyOS 后端的 SDL 提交 `aa605000a71b68609442413f05cecde7b901c64c`，SDL_image 和 SDL_mixer 分别固定在 `release-3.4.8` 和 `release-3.2.4`。主仓的 gitlink 记录所有子模块的确切提交，`.gitmodules` 为新检出启用浅克隆。CMake 把 SDL 渲染补丁应用到构建目录中的源码副本。更新 SDL 时应重新运行最小复现，确认上游已修复后即可移除补丁。

## 资源与验证

原始与提取素材保留在根 `assets/`，`tools/assets/prepare.py` 复制整理到 `assets/v1/`。发布时由 `pack-assets` 按运行时清单和选定曲目收集依赖，生成 `build/bin/resources.rpak`。
`RDNX_ASSET_DIR` 指定打包输入，默认 `assets/v1/`，`RDNX_RESOURCE_SOURCE` 指定默认运行资源源；桌面相对路径以可执行文件目录为基准，Android 和 HarmonyOS 分别从 APK assets 和 HAP rawfile 挂载 `resources.rpak`。
资源标识符、打包和部署命令见 [资源系统](resources.md)。
打包与测试使用 Python 3；可激活虚拟环境，或在配置时设置 `Python3_EXECUTABLE`。

`smoke` 标签覆盖排序/Narrow、侧轨动画、打击音混音、选曲交互、配置保存、导航，以及平台 IO 与生命周期。
`viewer_timing` 和 `viewer_scroll` 用于定向验证音乐对齐与流速。
验证使用少量代表谱面；全曲库测试单独标记为 `exhaustive`。

启动曲库由 `packages/index.json` 指定内置包，外部包通过 `--packages DIR` 指定目录扫描加载。歌曲定义及排序规则见 [音乐包](music-packages.md)。

桌面默认外部包目录为根 `bundles/`，可配置 `RDNX_MUSIC_PACKAGES_DIR`；运行时使用包 ID 作为命名空间，目录优先于同名 ZIP。选曲分组与当前曲目在退出时保存，按唯一键恢复。

正常启动先显示白底 Dynamix 标志，循环播放 `audio/intro_loop.ogg`。
`StartupStage` 使用 `std::async` 加载曲库、外部包元数据、布局和校准数据，主线程负责窗口、绘制和音频。
鼠标点击或触摸激活启动页。加载完成后检查回放数据库。首次创建数据库时进入基础教程，完成后进入选曲列表。已有数据库的启动直接进入选曲页，并将 intro 切换为曲目试听。
`--stage 4` 可查看启动页。其他 `--stage` 选项和测试入口直接加载对应场景。
`rdnx_startup` 定向验证加载与点击的双重条件、鼠标/触摸输入和音乐切换。

设置页底部的“基础教程”按钮独立加载 `data/tutorial.json` 和 `audio/tutorial6.ogg`，不向曲库注册歌曲。
教程使用旧版 Tutorial 的三路音符，播放过程中显示分阶段操作说明，背景固定为纯黑；演示强制 FULL AUTO，不应用 Bleed、Mirror 或 Narrow。
音乐播完与暂停返回都根据入口选择目的地。首次启动进入选曲列表，从设置打开则回到设置。重试会重播教程，完成时直接进入返回过场。
原始整理文件为 `assets/tutorial.json`，音乐来自 `assets/bgm/tutorial6.ogg`，运行素材位于 `assets/v1/data` 和 `assets/v1/audio`，随公共资源打包。
教程的运行偏移校准为 `-0.028` 小节：对比音源前后段的 18 个敲击瞬态，修正旧值 `-0.075` 导致的约 98 毫秒落键延迟；三路音符和 115 BPM 保持原值。
`rdnx_tutorial` 验证入口、背景像素、音乐尾段、重试与退出，以及选曲和设置保留。
