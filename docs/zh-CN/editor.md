# 桌面端制谱器（`rdnx-editor`）

[English](../editor.md) | 简体中文

`rdnx-editor` 是仅限桌面端构建的制谱、预览与导出工具，基于 `rdnx-editor-core`、`rdnx-game`、`rdnx-render` 与 Dear ImGui 实现，不参与 Android 和 HarmonyOS 构建。

## 构建与启动

```sh
cmake --build build --target rdnx-editor
build/bin/rdnx-editor                           # 启动交互式桌面 GUI
build/bin/rdnx-editor chart.json --audio song.ogg --ipc
```

GUI 启动参数：

- `--audio FILE`：预加载音频文件（自动解码波形峰值并支持同步播放；打开谱面时也会自动检索同目录或上级目录的 `song.json` 与音频文件）
- `--cover FILE`：预加载曲绘封面（`.png`/`.jpg`/`.webp`，导出单曲 ZIP 时自动打包）
- `--assets SOURCE`：资源目录或 `.rpak` 归档（用于加载主题贴图、字体与打击音效）
- `--themes DIR`：外部主题目录
- `--theme ID`：指定主题 ID（默认 `default`）
- `--ipc [PORT]`：开启仅绑定 `127.0.0.1` 的本机 JSON-RPC 2.0 服务（默认端口 `47820`）

## 桌面工作区

- **三面直编主画布（核心操作区）**：以原生 1920×1080 1:1 复用 `rdnx-game::PlayfieldRenderer` 渲染，并在左/中/右三个判定面上直接叠加节拍细分与 `0..5` 轨道参考线：
  - 支持在选定编辑面（`自动` / `左` / `中` / `右`）上直接落键（`Tap`、`Chain`、`Hold`、`Bar`）。
  - 选择模式下支持跨三面点选与框选、沿对应轨道轴直接拖拽移动、拖动音符边缘改宽（中轨横向、左右侧轨纵向）、拖动 Hold 尾判（`Sub`）自由拉长或缩短。
  - 画布内滚轮按当前细分前后推时间（`Ctrl+滚轮` 调流速，`Shift+滚轮` 调落键宽度，中键拖拽平滑滚动，右键呼出上下文菜单）。
- **底部水平波形与全曲总览条**：显示与小节严格对齐的局部音频波形、三面音符标记、A–B 循环区间与红线播放头，支持拖拽微调与全曲总览条一键跳转。
- **右侧可折叠属性栏**：
  - **属性**：默认宽度、音量与主题切换、草稿缓冲式音符数值编辑（编辑结束单次入 Undo 栈，Hold 直接显示起始/结束/持续长度）与批量镜像/复制/删除。
  - **谱面**：曲名、难度、定数、`BPM`、`timeOffset` 微调、左右侧轨模式（`自动` / `关闭` / `Mixer` / `Pad`）以及文件导入/导出按钮。
  - **诊断**：总物量与峰值 NPS 统计、可点击跳转定位的实时谱面校验问题列表。
  - **IPC**：本机 JSON-RPC 开关与实时调用日志。
- **快捷键**：`Space` 播放/暂停，`V` 选择，`1` Tap，`2` Chain，`3` Hold，`4` Bar 辅助线，`Q`/`W`/`E`/`A` 切换左/中/右/自动编辑面，`[` / `]` 切换细分，方向键 `↑`/`↓` 步进播放头，`Alt` 临时自由吸附，`Ctrl+Z` / `Ctrl+Y` 撤销/重做，`Ctrl+C` / `Ctrl+V` / `Ctrl+D` 复制/粘贴/向后复制，`Ctrl+S` 保存，`Delete`/`Backspace` 删除选中。
- **界面语言**：默认简体中文，可在 **视图 -> Language** 中随时切换为英文。
- **导出**：支持导出符合 `schemas/v1/chart.schema.json` 的 `map.json`，以及可直接导入游戏的单曲 `.zip`（`schemas/v1/song.schema.json`）。

## 无头 CLI（自动化与 Agent 调用）

所有无头子命令均在无窗口环境下运行并向 `stdout` 输出结构化 JSON：

```sh
rdnx-editor inspect chart.json
rdnx-editor validate chart.json
rdnx-editor query chart.json --from-bar 8 --to-bar 16 --lane center
rdnx-editor patch chart.json --ops '[{"op":"add_note","lane":"center","type":"tap","time":4.0,"position":2.0,"width":1.0}]' --out out.json
rdnx-editor render-preview chart.json --view playfield --bar 8.0 --assets assets/v1 --out frame.png
rdnx-editor render-preview chart.json --view playfield --from-bar 8 --to-bar 12 --step 0.5 --cols 4 --assets assets/v1 --out sheet.png
rdnx-editor render-preview chart.json --view timeline --from-bar 8 --to-bar 16 --audio song.ogg --assets assets/v1 --out timeline.png
rdnx-editor render-audio chart.json --audio song.ogg --from-bar 8 --to-bar 16 --metronome --assets assets/v1 --out preview.wav
rdnx-editor export-song-zip --chart chart.json --audio song.ogg --out song.zip
rdnx-editor analyze-tempo song.ogg
rdnx-editor analyze-sections song.ogg --chart chart.json
rdnx-editor extract-onsets song.ogg --chart chart.json --from-bar 8 --to-bar 16 --band all --grid 16
rdnx-editor render-spectrogram song.ogg --chart chart.json --from-bar 8 --to-bar 12 --out spec.png
```

GUI 撤销栈、无头 `patch` 与实时 IPC `editor.apply_ops` 共用同一套原子 `EditOp` 操作：`add_note`、`add_hold`、`update_note`、`delete_notes`、`shift_range`、`mirror_range`、`quantize_range`、`set_metadata`。

## 运行期本机 IPC 与 MCP Server

带 `--ipc [PORT]` 启动（或在工具栏点击 **启动 IPC**）后，`rdnx-editor` 会在 `127.0.0.1` 监听 HTTP JSON-RPC 2.0：

- `GET /health`
- `POST /rpc`：`editor.get_state`、`editor.open`（在运行中的 GUI 窗口打开/新建谱面并挂载音频、封面、曲师与风格）、`editor.inspect`、`editor.validate`、`editor.query`、`editor.apply_ops`（直接进入 GUI Undo 栈，可随时 `Ctrl+Z` 撤回）、`editor.undo`、`editor.redo`、`editor.seek`、`editor.playback`、`editor.capture_preview`、`editor.render_audio`、`editor.export_chart`、`editor.export_song_zip`、`editor.analyze_tempo`、`editor.analyze_sections`、`editor.extract_onsets`、`editor.render_spectrogram`。

[tools/editor/mcp_server.py](../../tools/editor/mcp_server.py) 提供零第三方依赖（仅 Python 标准库）的 stdio MCP Server，优先直连运行中的 `rdnx-editor` GUI，窗口未打开时自动回退到无头 CLI。除谱面编辑与预览工具外，还暴露采音与音频分析辅助工具（`audio_estimate_tempo`、`audio_analyze_sections`、`audio_extract_onsets`、`audio_render_spectrogram` 以及可选对接本地 Demucs 并带 WAV 缓存的分轨工具 `audio_separate_stems`）：

```sh
python tools/editor/mcp_server.py --ipc-url http://127.0.0.1:47820
```
