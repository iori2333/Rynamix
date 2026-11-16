# 开发

## 构建与格式

从仓库根目录运行：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 8
cmake --build build --target format
cmake --build build --target format-check
ctest --test-dir build -L smoke --output-on-failure
```

桌面应用输出到 `build/bin/rdnx`，Windows 为 `rdnx.exe`。
`packages/.clang-format` 仅声明 `BasedOnStyle: LLVM`。
格式化目标枚举 `packages` 内各项目 `src` 和 `include` 中的 C/C++ 文件。

## 项目结构

根 CMake 汇总第三方依赖和 `packages`，每个目标在自己的目录中维护 CMake 文件。

| 项目 | 职责 | 直接依赖 |
| --- | --- | --- |
| `rdnx` | SDL 程序入口、命令行；桌面为可执行文件，Android 为共享库 | rdnx-app |
| `rdnx-app` | 完整的平台无关游戏实现 | rdnx-platform、SDL3_mixer、Dear ImGui、nlohmann/json |
| `rdnx-platform` | 资源与配置路径、文件读写、窗口、平台初始化和生命周期通知 | SDL3 |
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

游戏通过 `rdnx-platform/include/dnx/platform.h` 使用统一接口。
`common.cpp` 基于 SDL 提供 UTF-8 文件读写、配置目录和生命周期事件队列。
JSON、图片与字体使用同一资源读取接口；音频由 SDL3_mixer 的 SDL IO 加载。

CMake 按目标平台选择一个实现文件：

| 实现 | 平台行为 |
| --- | --- |
| `windows.cpp` | UTF-8 控制台、桌面资源根目录、可缩放窗口、最小化/恢复通知 |
| `linux.cpp` | 桌面资源根目录、可缩放窗口、最小化/恢复通知 |
| `android.cpp` | APK 相对资源路径、横屏全屏窗口、进入后台/回到前台通知 |

生命周期通过 SDL event watch 接收，再交给游戏主线程处理。
进入后台时冻结游戏时间并暂停音频；回到前台后恢复选曲试听和结算音乐，游玩保持暂停，等待玩家继续。
Windows 已完成本机构建与验证。Linux 和 Android 已提供条件编译实现，后续需要对应工具链验证；Android 的 Activity、Gradle 和 APK 打包尚未接入。

## 资源与验证

运行资源全部存放于根 `assets/`；提取脚本默认写入该目录。
桌面资源根目录由 CMake 的 `RDNX_ASSET_DIR` 指定，默认是仓库的 `assets/`。
Android 使用 APK assets 下的同一目录结构。

`smoke` 标签覆盖排序/Narrow、侧轨动画、打击音混音、选曲交互、配置保存、导航，以及平台 IO 与生命周期。
`viewer_timing` 和 `viewer_scroll` 用于定向验证音乐对齐与流速。
验证使用少量代表谱面；全曲库测试单独标记为 `exhaustive`。
