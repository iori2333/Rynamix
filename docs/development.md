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

应用输出到 `build/bin/rdnx`，Windows 为 `rdnx.exe`。
`packages/.clang-format` 仅声明 `BasedOnStyle: LLVM`。
格式化目标显式枚举各 `rdnx-*` 项目 `src` 和 `include` 中的 C/C++ 源文件与头文件。

## 模块

每个包维护自己的 `CMakeLists.txt`、`src/` 和 `include/dnx/`，根 CMake 汇总第三方依赖和 `packages`。

| 包 / target | 职责 | 项目依赖 |
| --- | --- | --- |
| `rdnx-data` | 谱面、配置、判定、几何和资源路径 | nlohmann/json |
| `rdnx-audio` | 音乐、音效与混音 | rdnx-data、SDL3_mixer |
| `rdnx-render` | 场地、音符、光效和通用控件 | rdnx-data、SDL3、Dear ImGui |
| `rdnx-app` | 页面、共享状态、输入及页面切换 | rdnx-audio、rdnx-render |
| `rdnx` | 命令行、SDL 程序入口与控制台适配 | rdnx-app |
| `rdnx-tests` | 按场景拆分的原生验证程序 | 对应被测模块 |

`app_state.h` 定义共享状态；`app.h` 负责应用流程。
选曲页分别绘制搜索、排序菜单、列表、曲目信息、难度和游戏选项。
设置页将显示与音频/谱面分段分别实现，交互测试位于 `rdnx-tests/src/interface/`。
文字和控件统一使用 Dear ImGui；Windows 控制台代码位于 `rdnx/src/platform.cpp`。

## 资源与验证

运行资源全部存放于根 `assets/`；提取脚本默认写入该目录。
`RDNX_ASSET_DIR` 可在 CMake 配置时指定资源根目录，默认是仓库的 `assets/`。
字体、HUD、动画、谱面和音频都由该目录加载。

`smoke` 标签覆盖排序/Narrow、侧轨动画、打击音混音、选曲交互、配置保存及导航。
`viewer_timing` 和 `viewer_scroll` 用于定向验证音乐对齐与流速。
