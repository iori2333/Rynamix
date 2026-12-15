# 构建与安装

构建命令默认在仓库根目录执行。Git 检出后先初始化子模块。运行游戏或生成带素材的移动端安装包时，还需准备本地的 `assets/v1/`。 [依赖初始化](../README.md#构建) · [素材准备](../tools/README.md)

## 无素材构建

`RDNX_WITH_ASSETS` 默认为 `ON`。关闭后可以在没有 `assets/`、`bundles/`、`themes/` 的源码目录中编译。测试使用构建目录里生成的临时资源，仍可独立启用。下面的命令仅运行资源挂载和主题加载两项测试。

```sh
cmake -S . -B build/check -G Ninja -DRDNX_WITH_ASSETS=OFF
cmake --build build/check --target rdnx rdnx-test-resources rdnx-test-themes
ctest --test-dir build/check -R '^rdnx_(resources|gameplay_themes)$' --output-on-failure
```

此模式不生成 `pack-assets` 目标。桌面程序按可执行文件所在目录查找 `resources.rpak`、`bundles/` 和 `themes/`，也可用命令行指定路径。仅编译时可再加 `-DBUILD_TESTING=OFF`，无需为打包和测试安装 Python。

移动端可用下面的命令验证原生编译和安装包生成。两者都跳过游戏资源打包，并排除之前生成的 `resources.rpak`。这些安装包缺少进入游戏所需的素材。Android 在 Windows 上使用 `gradlew.bat`，HarmonyOS 使用 Git Bash。

```sh
(cd android && ./gradlew -PRDNX_WITH_ASSETS=OFF :app:assembleDebug)
RDNX_WITH_ASSETS=OFF bash harmonyos/build.sh debug
```

HarmonyOS 使用独立的 `noAssets` 产品和目标，生成未签名 HAP。常规构建仍使用 `default`。仅生成资源的 `--assets-only` 与无素材构建互斥。

## 源码与格式检查

各包通过 `rdnx_library` 收集 `src/` 内的 `.cpp` 文件。新增或移除文件后，下一次构建会自动更新清单。平台层只编译公共代码、桌面或移动端共用代码和当前系统的实现。渲染层显式选择后端目录。移动端入口与桌面入口分别编译，测试通过 `rdnx_test` 登记名称、标签和夹具。

桌面和移动端构建默认先执行 `format-check`。宿主机的 `clang-format` 根据仓库根目录的 `.clang-format` 检查 `desktop/` 和各包的源码、头文件与测试。检查失败会阻止构建并保留源文件。成功后按文件缓存结果，修改样式配置会使所有结果失效。

```sh
cmake --build build --target format-check
cmake --build build --target format
```

只有手动执行 `format` 会改写文件。可用 `-DRDNX_CLANG_FORMAT=<可执行文件路径>` 指定工具，或用 `-DRDNX_FORMAT_CHECK=OFF` 关闭构建前的自动检查。

## 游玩帧诊断

`RDNX_DIAGNOSTICS` 默认关闭。只有显式开启的 Debug 构建会编译游玩帧计时、慢帧日志和 CSV 导出。Release、RelWithDebInfo 等配置即使共用已开启该选项的构建目录，也会排除这些代码。

```sh
cmake -S . -B build/diagnostics -G Ninja -DCMAKE_BUILD_TYPE=Debug -DRDNX_DIAGNOSTICS=ON
cmake --build build/diagnostics --target rdnx
```

移动端调试时，可将 `-DRDNX_DIAGNOSTICS=ON` 加到 Android 的 `externalNativeBuild.cmake.arguments` 或 HarmonyOS 的 `externalNativeOptions.arguments`。切回普通 Debug 构建时，显式传入 `-DRDNX_DIAGNOSTICS=OFF` 即可清除缓存中的启用状态。

诊断构建会输出带 `GameFrame` 标记的关键帧和慢帧日志。需要逐帧数据时，在启动前于 `settings.json` 同级创建 `gameplay-trace/` 目录。每局从进入游玩界面记录到首次判定后 12 帧，最多记录 2048 帧。后台任务按模式覆盖 `manual.csv`、`auto.csv` 或 `replay.csv`。`song` 列以秒为单位，帧间隔及各阶段耗时以毫秒为单位。

## Windows 与 Linux

使用支持 C++23 的编译器、CMake 3.24 或更高版本、Ninja 和 Python 3。若系统有多个 Python，可加 `-DPython3_EXECUTABLE=<解释器路径>`。下面以单配置 Ninja 生成器为例。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L smoke --output-on-failure
```

运行 `build/bin/rdnx`，Windows 为 `build/bin/rdnx.exe`。可用 `--help` 查看启动参数，`--size 960x540` 临时指定窗口大小，`--fps 120` 临时指定帧率，`--stage 0` 直接进入选曲页。可用 `--assets SOURCE` 指定资源源，`--packages DIR` 指定曲包目录，`--themes DIR` 指定[游戏主题目录](themes.md)。

配置时可用 `-DBUILD_TESTING=OFF` 停用测试。只想关闭桌面资源打包目标并保留本地素材路径时，使用 `-DRDNX_ASSET_TOOLS=OFF`。

## Android

Android 工程使用 Gradle Wrapper。准备 JDK 17 或兼容的更新版本、位于 PATH 中的 `python`，以及工程指定的 SDK Platform 36、Build Tools 36.0.0、NDK 28.2.13676358 和 CMake 3.31.6。可在 `android/local.properties` 中配置本机的 `sdk.dir`。应用构建为 ARM64，最低 Android API 为 24。 [Android 构建配置](../android/app/build.gradle)

```sh
cd android
./gradlew :app:assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

所有平台的标准构建只打包公共资源、默认主题和教程。首次安装后，需将 `bundles/` 中的曲包 ZIP 放入应用数据目录的 `music-packages/`。

Windows 使用 `gradlew.bat`。Gradle 的 `packageResources` 在构建时从 `assets/v1/` 生成 APK 内的 `assets/resources.rpak`。启用 USB 或无线调试后，可用 `adb -s <设备序列号>` 指定设备。应用包名为 `dev.rynamix`。已安装的版本需要与新 APK 使用兼容签名才可覆盖安装。

## HarmonyOS

HarmonyOS 工程面向 ARM64，目标与最低兼容版本均为 API 26.0.0。在 Windows 安装 DevEco Studio 和配套 SDK，用 DevEco Studio 打开 `harmonyos/`，在 **Project Structure > Signing Configs** 配置设备可用的签名。若使用自定义签名方案，`harmonyos/build-profile.json5` 的 `app.products` 中的 `signingConfig` 应与本机方案名对应。签名材料保存在本机。

在 Git Bash 中运行以下命令。脚本打包内置资源，再调用 ohpm 和 Hvigor。可用 `DEVECO_STUDIO_HOME` 指定 DevEco Studio 位置，或用 `PYTHON` 指定解释器。

```sh
bash harmonyos/build.sh
hdc install -r harmonyos/entry/build/default/outputs/default/entry-default-signed.hap
```

HAP 仅内置公共资源、默认主题和教程。通过 IDE 调试时，先运行 `bash harmonyos/build.sh --assets-only` 生成 rawfile 下的 `resources.rpak`，再运行 `entry`。签名 HAP 的输出目录是 `harmonyos/entry/build/default/outputs/default/`。

首次安装签名调试包后，在游戏关闭时运行以下命令，将三个曲包单独安装到应用沙箱。后续覆盖安装 HAP 会保留曲包。更新曲包时只需传输有变化的 ZIP。

```sh
app=dev.rynamix.game
dest=data/storage/el2/base/files/rynamix/music-packages
hdc shell -b "$app" "mkdir -p $dest"
for pack in dynamix dynamix.wave-test dynamix.extra; do
  hdc file send -b "$app" "bundles/$pack.zip" "$dest/"
done
```

## 本地数据

`settings.json` 和回放数据库位于同一个应用数据目录。没有设置文件或文件内容为 `{}` 时，游戏使用全部默认值。所有字段均可省略，包括 `gameOptions`、`librarySelection` 和 `decorations` 内的单项。例如 `{"gameOptions":{"mirror":true}}` 只启用镜像，其余设置沿用默认值。外部音乐包在移动端存放于该目录的 `music-packages/`，桌面默认扫描仓库根目录 `bundles/`。覆盖安装使用原有的数据目录。

| 平台 | 典型应用数据目录 |
| --- | --- |
| Windows | `%APPDATA%\rynamix\` |
| Linux | `$XDG_DATA_HOME/rynamix/`，默认 `~/.local/share/rynamix/` |
| Android | `Context.getFilesDir()`，主用户通常为 `/data/user/0/dev.rynamix/files/` |
| HarmonyOS | 应用沙箱的 `files/rynamix/` |

## 应用目录

各平台构建目标均为 `rdnx`，共用 `packages/rdnx/` 中的静态库 `rdnx-app`。应用测试直接链接静态库。

- 桌面端由 `desktop/main.cpp` 解析命令行参数。默认进入启动页，指定曲目或其他页面时可直接进入对应场景。
- Android 和 HarmonyOS 共用 `packages/rdnx/src/entry.cpp`。Android 从 `librdnx.so` 加载 `SDL_main`，HarmonyOS 从 `libmain.so` 加载同名入口。两个平台均使用 `StartupMode::Interactive`，保留启动页与首次教程流程。移动端不编译桌面命令行。

`packages/rdnx/src/` 按职责组织。判断一段 JSON 解析代码放在哪里，先看它读写的是哪一类内容。

- `assets/` 读取主题、字体、图像、动画、曲包、谱面和教程，维护内置文案、封面和缩略图缓存。装扮目录解析还在这里，负责把资源声明转成可选项目。
- `data/` 管理用户设置、游玩选项、曲库筛选与选择、装扮选择和回放存储。设置文件直接读写用户目录，资源清单使用虚拟资源路径。
- `game/` 负责导航、输入、选曲、奖励解锁和页面数据绑定。装扮页根据可见项目请求缩略图，缓存负责异步解码和每帧限量上传。
- `render/` 负责窗口与设备、BGA 调度和场景协调。`audio/` 负责音乐与音效的预载和播放。

## 单局模拟

`rdnx-game` 是一个静态库。应用先读取谱面并调用 `prepareChart`，使用变换后的谱面验证回放签名。会话持有 `PreparedChart`，重试时复用谱面和判定窗口。角色修正、段位初始血量、场地宽度、播放速率及结束动画时长在 `Session::start` 时传入。

- `src/session/session.cpp` 推进预滚、歌曲时钟和结束演出，维护单局状态并通过 `takeResult()` 一次性交付成绩、血量和可选的录制帧。
- `src/session/input.cpp` 处理当前帧的指针输入、录制和重演。事件时间与帧时间使用同源的单调时钟纳秒值。回放保存帧内时间差，追赶时逐条保留原始帧的 `dt` 和输入顺序。
- `src/rules/` 负责手动及自动判定、Hold、Mixer、计分与血量。模拟只读取传入的数据，可以在没有窗口、音频设备和资源包的环境下运行。
- `src/render/` 中的 `PlayfieldRenderer` 在切换谱面时准备和弦标记、小节辅助线和各轨道的音符索引。按原谱面顺序分块，每块的时间范围覆盖 Hold 尾，跳转后仍能绘制跨过当前位置的长音符。绘制时依次提交场地、辅助线、Hold、普通音符、闪光、滑块边框、粒子、滑块本体和结束演出。
- `rdnx/src/assets/` 中的 `PlayfieldAssets` 解析主题和动画、处理资源组回退、保有贴图。游戏按帧借用 `PlayfieldVisuals` 和结束演出数据。游戏包直接计算节拍光晕、侧轨提示和音符透明度，Hold 命中时切换填充贴图。应用最后绘制 HUD，失败演出期间隐藏 HUD。
- `Session::backgroundTime()` 提供歌曲时间，进入结束演出时返回空值以冻结视频。`rdnx-app` 从歌曲声明解析循环区间，准备视频源、处理首帧等待和转场资源。`rdnx-render` 的 `VideoPlayer` 管理工作线程、帧缓冲、循环和跳转。平台解码器由应用传入，游戏和渲染层均不读取曲包。应用根据实际显示的封面或视频判断背景是否相同。`ui::Background` 优先绘制就绪的视频帧，负责居中裁剪、背景混合和遮罩。切换时保留上一帧，连续选曲打断淡入时只保存一张当前混合画面。

## 界面组件与布局

`rdnx-ui` 只依赖 `rdnx-render` 的公开接口。启动、选曲、段位、设置、装扮和结算使用组件页。游玩 HUD 与暂停面板也使用同一组件库。应用持有 `ui::Context` 和页面实例，负责提供翻译后的文案、字体、输入与画布，并在处理页面动作时更新业务状态。UI 包不读取主题、设置、谱面或存档。

选曲和段位共用 `SelectionPage`。应用提供列表与详情，处理排序、搜索、试听和回放。虚拟列表只绑定可见行，滚动不重建曲库。曲名、作者、曲目信息按字体行高保留三行，纵向裁剪由外层容器控制。难度变化可单独更新曲目信息。滚动中的单行文字在前景缓存之外叠绘，静止时继续复用前景纹理。

实现按职责放在 `src/components/`、`src/interaction/`、`src/layout/`、`src/style/` 和 `src/screens/`。设置页接收鼠标和触摸输入，松开后清除按压高亮，选中标记独立保留。按钮和滑块通过 `Style::drawUnderline` 绘制高亮下划线，厚度统一为 3 个逻辑像素，按输出倍率取整一次。

文字排版统一使用逻辑单位。按钮、滚动文字和滑块数值按字体的单行高度居中。多行标签仅在相邻行之间使用基线步长，空行保留步长，末行下方不添加行距。上下两行组成一组时，使用 `dnx/ui/typography.h` 中的 `TextLine` 和 `textPairY`。首行基线到次行字形顶部的常规间距为 16，紧凑按钮用 `TextSpacing::Compact` 取 12。两行整体按首行字形顶部和末行基线居中，单行不留额外间距。字母下伸部分可以进入间距，绘制时保留完整字形。缩小长标题后，按实际绘制字号重新测量基线。新组件用 `H` 和 `Hgy` 对照，检查基线、相邻行位置和裁剪。

游玩时，`ui::ProgressStrip` 和 `game::JudgmentLine` 各自确定贴图拼接方式，加载时通过 `render::Device::uploadOverlay` 一次合成本体和光晕。应用的 `HudPresenter` 绑定样式和进度贴图，用 `HudInfo` 传入本局的曲名、难度、模式摘要和场地锚点。每帧的 `HudView` 只携带计分、连击、血量、进度、教学提示和交互模式。数值变化不触发布局。载入曲目时测量字形，长标题等比缩小。进度条直接叠绘在画布顶端，暂停遮罩覆盖场地和文字，进度条与暂停控件保持可见。失败演出隐藏 HUD，其余演出显示只读 HUD。

应用在构建判定和录制共用的指针帧之前分发控件事件。游玩时仅捕获暂停按钮的指针，暂停时拦下所有指针。恢复、重试、切页、失焦和挂起会取消捕获。回放触点由会话按原时序处理。

固定控件作为页面成员存在。构造函数组织布局、连接事件，`update` 只同步展示数据。以下示例省略了应用侧的动作处理。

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

- 应用加载主题字体字节并提供平台最小触控尺寸。`ui::Fonts` 按 `Style::sizes` 缓存各档字体，按菜单、选曲、结算和游玩场景生成样式。标题字缺字时回退到对应正文字体。首次加载和字体、样式或度量方式改变时调用 `context.setStyle(style)`，使整树重新测量。避免每帧重复设置。字体换代和页面切换在帧边界进行。
- 调用 `context.mount(page)` 挂载根组件。每个组件只能拥有一个父节点，挂载时获得实例 ID。父容器借用子组件，组件不可复制或移动。离开页面时调用 `context.unmount()` 解除指针捕获。组件或上下文先析构也会自动解除挂载关系。
- 首次输入前调用 `context.layout(canvas)`。后续以逻辑坐标分发 `press`、`move`、`release`、`hover` 和 `scroll`。指针时间戳和 `context.advance(dt)` 的时间都以秒为单位。失焦时取消捕获并关闭弹层。应用在事件分发结束后取走动作，更新业务数据，再同步页面、布局和绘制。相同文本不触发重新测量，滚动只更新位置与裁剪。
- `Row` 和 `Column` 先按内容测量，`add(child, weight)` 的正权重分配剩余空间。`Justify::Between` 使两端对齐，`Justify::Equal` 等分可用空间。约束不足时先压缩间距，再按最小尺寸分配。`Scroll::Enabled` 让行或列沿主轴滚动，要求有限视口，末项后不留间距。需要独立滚动条时，将容器的 `scrollController()` 传给 `ScrollBar`。竖向表单可直接使用 `ScrollView`，将内容添加到 `content()`。内容始终按全宽测量和放置。溢出时，滚动条叠绘在右侧，滑块以外的轨道区域将指针事件传给下层控件。

### 共享组件

- `Page::inset` 按样式计算内容区。`Split{fraction, gap, offset}.columns(area)` 先扣除栏间距，再按比例划分，偏移量从右栏转给左栏。页面决定是否预留标题、预览区和底栏。
- `ScrollView` 默认拥有可滚动的列，也可以借用外部滚动列。后者必须在视口存活期间保持有效。`VirtualList` 和装扮目录都由视口叠绘滚动条。前者复用定高行，后者维护分组高度、吸顶标题和折叠状态。
- `Menu` 可锚定到任意已挂载组件。打开时提供行数、最小宽度和可选的选中索引。菜单通过工厂创建可见行，行激活时调用 `choose(index)`，菜单关闭后触发 `onChoose`。每次绑定都要更新内容、启用和选中状态，回收行时不能用首次创建的索引。`ListItem` 支持封面、主副标题和尾部内容，尺寸与字体由 `ListItemStyle` 指定。
- 控件使用 `IconId` 声明图标。`Icon` 按逻辑边长和当前画布输出倍率选择向上取整的二次幂尺寸，等比居中绘制。应用根据主题键读取 SVG 并处理回退。`IconCache` 按图标和像素尺寸缓存纹理，换色复用纹理，设备重置时保留 SVG 数据，切换主题时更换缓存。
- `IconButton` 管理图标按钮的点击与悬停。暂停层自行提供图标颜色和透明度，保留独立的触控范围。`ActionButton` 用于开始、重试和继续。`Card`、`SelectableCard`、`Image` 和 `StatGroup` 提供无状态绘制，页面持有交互状态。图片可拉伸、等比居中或按宽度缩放。
- 选曲与段位共用的导航、难度卡、选项和曲目信息放在 `src/screens/selection/`。游玩数字、进度条与暂停时序放在 `src/screens/gameplay/`。应用解析等级与装扮资源，按需上传当前帧贴图。`GradeBadge` 绘制徽章和光效，`decoration::Animation` 推进装扮动画，`DecorationMotion` 处理拖动、惯性和碰撞，`DecorationView` 按锚点和深度合成图层。

### 设置页

- `dnx/ui/screens/settings.h` 定义 `SettingsPage` 及其输入和动作。应用在语言变化时传入 `SettingsLabels`，在主题切换时更新图标和字体，平时用 `SettingsView` 同步数值、选项键与帧率。选项身份与显示名称分离。
- `ChoiceGroup` 等分选项。`Select` 组合按钮和 `Menu`，按选项键同步选中行，并支持禁用项。弹层根据触发器上下空间选择方向，选中行自动进入可见区域。点外部只关闭弹层。`Select(Align::Start)` 让菜单文字左对齐。需要多列时，传入创建 `OptionRow` 子类的工厂，在构造时向 `row_` 添加子组件，在 `update(const Option &)` 中同步内容。选中背景、下划线和点击由整行处理。按钮的 `MarqueeLabel` 显示单行省略文本，溢出且悬停才滚动，离屏后停止。
- `Slider` 通过 `EditPhase` 报告预览、提交和取消。应用只在提交时保存，拖动音量时试听，取消后恢复已保存的音量。纵向拖动表单和停止惯性不会触发一次编辑。应用只将一个活动指针交给设置页，其余界面继续按原有规则路由输入。

### 更新和重绘

控件先比较新旧值，再按影响范围通知上下文。同一帧内的多次变更在下一次 `layout` 合并处理。

| 变更 | 控件调用 | 工作范围 |
| --- | --- | --- |
| 颜色、按压、悬停、纯视觉动画 | `invalidatePaint()` | 标记需要重绘，保持测量和位置 |
| 滚动、位置变化 | `invalidatePlacement()` | 重新放置受影响的分支，复用尺寸 |
| 文案、间距、子项增删 | `invalidate()` | 沿父链标记重新测量，约束未变的其他分支复用结果 |

每帧同步数据后可以直接调 `context.layout(canvas)`。上下文会检查视口，无变化时立即返回。测量使用逻辑单位，仅输出缩放改变时重新计算像素边界和裁剪。可滚动的容器在测量时记录各行位置，滚动时二分查找首行，放置、绘制和命中检测共用可见区间。普通列首次测量覆盖全部行，定高虚拟列表和菜单只绑定可见行。

`ui::ScreenHost` 管理整页的组件上下文、前景纹理和转场时钟。应用发起转场时清空触点并结束搜索框的文本输入，转场期间忽略新的指针事件。`begin(timing)` 会取消指针捕获并关闭弹层。每帧调用 `advance(dt, readyToSwitch)`，淡出结束且允许切换时卸载旧组件，仅返回一次 `true`。此时应用切换场景，组件页通过 `host.context().mount(page)` 挂载。新画面就绪后开始淡入，淡入结束时恢复输入。游玩界面通过 `drawImmediate` 绘制，前景不透明时直接绘制到输出并释放全屏转场纹理。

组件页调用 `host.draw(device, frameReady)`。宿主检查 `context.needsRedraw()` 和输出尺寸，内容未变时复用前景纹理。设备重置时调用 `host.invalidate()`。动态游玩使用 `host.drawImmediate(device, frameReady, paint)`，前景完全可见时直接绘制。应用仍负责音频准备、背景选择、BGA 首帧等待和整帧提交。独立使用 `Context` 在动态背景上绘制时，仍需每帧调用 `context.draw(canvas)`。

页内变化使用 `dnx/ui/fade.h`。可逆的显隐或展开进度由 `ui::Fade` 提供。`ui::ContentSwitch<Key>` 只保留正在展示的键，调用方每帧传入最新的选择和经过时间，按返回的键绘制详情并应用 `opacity()`。键在整个淡出期间必须有效。业务操作、音频和查询均使用当前选择，避免交互跟着显示延迟。

`ScreenHost` 将弹层与页面分开合成。仅在弹层可见时持有额外纹理，关闭时立即解绑组件，淡出后释放纹理。段位结算使用 `IconButton` 打开分曲菜单，切换时成绩和评级立即更新，只有背景混合。宿主每帧只对根组件调用 `onDrawUnderlay` 和 `onDrawOverlay`。结算等级动画和装扮预览在缓存前景下方绘制。选曲与段位的装扮和评级在前景上方、弹层下方绘制。动态层使用当前转场透明度，播放时无需使整页缓存失效。

单独构建和验证组件可运行以下命令。

```sh
cmake --build build --target rdnx-test-ui-layout rdnx-test-ui-components rdnx-test-ui-settings rdnx-test-ui-screens
ctest --test-dir build -L rdnx-ui --output-on-failure
```

布局测试传入固定文字度量。组件测试通过离屏画布验证裁剪、交互状态和非整数缩放下的像素边界。设置页和 HUD 使用独立的测试字体与内存贴图，不读取游戏主题包。

## 绘制设备与画布

`rdnx-render` 的通用接口位于 `include/dnx/render/`。应用创建并持有 `render::Device`，负责切换场景、准备资源和提交整帧。游戏绘制只接收 `render::Canvas&` 和素材视图，模拟层保持独立。逻辑尺寸由应用传入，画布的 `viewport()` 提供实际输出像素与逻辑坐标之间的变换。

- CMake 将所选后端源码直接编入 `rdnx-render`。每个 `Device` 独占后端状态，`Canvas` 通过引用访问它。后端跟踪存活纹理，销毁时统一使这些纹理失效。
- `Texture` 可由应用缓存与当前场景共享。纹理的创建、使用和释放都在绘制线程进行。最后一个所有者释放纹理后，借用的 `TextureView` 失效。不同设备之间不能混用视图。
- 应用读取资源字节、选择主题、解析动画定义并处理整组回退。`render::Image` 可在后台解码、缩放和拼接，`Device::upload` 在绘制线程创建纹理。SDL3 后端使用 SDL3_image 解码图片和栅格化 SVG。
- `render::Font` 持有字体数据和回退字体。SDL3 后端通过 SDL3_ttf 加载、测量与绘制文字，字形图集由其渲染器文字引擎管理。布局用逻辑字号测量，绘制时按当前渲染目标的实际像素倍率生成字形。每个字体及其回退字体各复用一个绘制副本，倍率变化时更新字号，文字绘制完成后恢复裁剪与缩放。FreeType 随 SDL3_ttf 构建，项目代码只调用 SDL3_ttf。
- `rdnx-render/src/animation/` 负责轨道采样、网格插值和粒子运算。游戏选择结束演出并提供时间，应用为打击和等级光效准备素材及发射参数。通用动画代码不读 JSON、文件或系统时钟。
- `render::Color` 使用浮点 RGBA，允许动画的 RGB 倍率超过 1。纹理上传使用字节数据。绘制批次按传入顺序执行，离屏目标和裁剪区在退出作用域时恢复。
- 渲染线程用 `Device::createVideoFrame` 准备可复用的帧缓冲。平台解码器在工作线程填充 NV12 或 P010 平面，渲染线程通过 `Device::uploadVideo` 更新纹理。SDL3 后端管理 GPU 传输缓冲和 Vulkan 上传。销毁设备前需停止解码并释放所有帧。
- 应用用窗口 ID 调用 `Device::open`，先销毁设备再销毁窗口。原生渲染器和纹理仅供后端内部使用。Vulkan 上传接口跟随 SDL 补丁维护，仅补丁与后端视频实现需要该声明。
- 通用绘制测试可用 `Device::offscreen` 和内存素材。`readPixel` 与 `readPixels` 按输出像素同步读回，后者返回连续的 RGBA8 行。只在 `rdnx-render/tests/backend/sdl3/` 中检查 SDL 原生状态。

帧率偏好由应用读取并传给 `Device::setFrameMode`。`Device::present()` 完成画面提交、限帧和 FPS 采样。VSync 与不限帧模式都跳过额外等待。应用侧仍按输入事件的单调时钟计算逻辑帧时长，挂起恢复时单独重置。

## 音频设备与播放

`rdnx-render` 的 `render::AudioDevice` 独立于绘制设备和窗口。SDL3 后端私有链接 SDL3_mixer，管理输出设备、解码和混音。各平台统一使用 SDL3_mixer 自带的 `stb_vorbis` 解码 Ogg Vorbis，无需另外构建 libogg 和 libvorbisfile。制作曲包时请使用单一逻辑流的 Ogg 文件。测试可用 `AudioDevice::offline` 将合成音频混入内存，直接检查采样值和音轨位置。

- `rdnx-app` 读取资源字节，选择歌曲、试听和音效。应用在后台解码歌曲并缓存 `AudioClip`，切换到结算音乐后仍可在重试时复用。退出时先等解码任务结束，再释放音轨和设备。
- `AudioTrack` 提供播放、暂停、跳转、循环、变速和淡入淡出。播放位置和时长按源音频的采样率换算为秒。应用将播放状态和位置传给 `rdnx-game`，判定层只消费这些数据。
- `VoicePool` 预分配固定数量的音轨，全部占用时轮换复用。应用为 Tap 和 Hold 共用两路音轨，另给 Chain 两路音轨。

## 验证

```sh
ctest --test-dir build -L smoke --output-on-failure
ctest --test-dir build -L full --output-on-failure
ctest --test-dir build --output-on-failure -j 4
```

不带筛选条件会执行全部用例。`smoke` 和 `full` 区分执行范围，`unit`、`component` 和 `integration` 区分职责。可用 `-L unit`、`-L audio`、`-L replay` 定位修改范围。`format` 和 `format-check` 包括各包的测试目录。

### 只保留核心故障验证

自动验证集中在判定/输入错误、资源与持久化数据错误、播放控制错误，以及无法完成首次启动等故障。一个规则只在最低合适层次保留代表性边界，不因为已有契约名称就为每个控件、素材或参数组合单独建立用例。

| 目录 | 保留范围 |
| --- | --- |
| 各包的 `tests/unit/` | 判定、谱面变换、时钟、排序、设置、动画和转场等纯计算。使用合成数据，无需初始化 SDL、加载素材或等待真实时间。 |
| 各包的 `tests/component/` | SDL 内存绘制、资源和 VFS、曲包与谱面、平台 IO、音频播放与混音。 |
| `rdnx/tests/integration/` | SDL 输入到判定、录制与重演、主题切换、启动、设置保存与重启、挂起恢复和暂停重试。 |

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

各包测试链接独立静态库 `rdnx-tests`，实现 `int testMain()`。公共头位于 `dnx/tests/`，提供源位置及数值断言、临时目录、有界等待和可选的 SDL 生命周期管理。需要平台初始化的测试在入口显式调用 `dnx::platform::initialize()`。共享入口不启动 SDL 或应用。

`packages/rdnx/tests/support/` 提供应用夹具和输入注入。应用流程测试链接 `rdnx-app-test-fixture`，通过 `test::initApp` 初始化应用。设置、数据库和默认的外部曲包、主题搜索路径都限定在每个测试的临时目录。需要外部曲包或主题时，显式传入生成的测试目录。

真实音频条件使用 `waitUntil`，应用状态条件使用 `waitFor` 泵送帧，两者均有截止时间；暂停期间时钟不变化等负向断言保留必要观察间隔。非时间契约不通过固定长等待验证。

各包在自己的 `tests/CMakeLists.txt` 调用 `rdnx_test` 登记用例，统一设置 CTest 标签、超时和 SDL 环境变量。每个用例对应一个可执行文件。用 `ctest --test-dir build -N` 列出测试，加 `-L integration` 查看应用流程。用 `ctest --test-dir build -L rdnx-game --output-on-failure` 单独运行游戏包测试。需要机器可读清单时使用 `ctest --test-dir build --show-only=json-v1`。

### 测试资源

应用流程测试通过公开命令操作页面，通过 `App::state() const` 读取结果。需要注入模拟数据或指定单局时钟时，使用 `rdnx/tests/support/app.h` 中的 `test::fixtureState`，其实现仅对应用测试目标可见。

应用组件测试需要虚拟文件系统时，链接 `rdnx-app-test-resources`，在首次读取前调用 `test::mountAssets()`。应用流程测试由 `test::initApp` 自动执行这一步。它用 `Vfs::useSource` 替换整个搜索路径，缺失的文件会直接报错。纯单元测试继续使用内存数据。

`tools/fixtures/make_app.py` 在构建目录生成 `fixtures/app.zip`，包含测试曲库、教学、布局、默认主题、简单图形和合成音频。字体取自 ImGui 自带的 Roboto 示例。系统音效沿用应用要求的虚拟文件名，内容为合成 WAV，由混音器识别流格式。测试覆盖资源读取、谱面关联、渲染和播放行为。正式曲库完整性、字体覆盖和 Ogg 编码需在发布资源验收时另行检查。

离线工具的构建开关统一由 `tools/CMakeLists.txt` 管理。主题生成与 `rdnx_theme_assets` 测试在 `tools/assets/`；曲包与 BGA 提取整理工具、资源打包、`rdnx_asset_pack` 测试在 `tools/extract/`；BGA 转换、渲染与安装工具及其测试在 `tools/bga/`；测试夹具生成在 `tools/fixtures/`。

原始素材提取、转换和版本对齐实验留在 `tools/`，不由主 CTest 注册。例如，具备缓存及依赖时独立运行 `python -m tools.extract.dynamix3.bga.test_bga_profiles`。
