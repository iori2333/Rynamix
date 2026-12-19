# BGA 视频

[English](../bga.md) | 简体中文

游玩时可随歌曲音频时间同步播放背景视频，保持宽高比并居中裁切铺满 16:9。背景设为视频而当前谱面无可用视频时回退显示封面。Windows、Android 与 HarmonyOS 各自使用原生硬件解码器；推荐使用无声 HEVC Main 10 MP4，分辨率与容器细节无需在 `song.json` 中额外声明。

## 在 `song.json` 中引用

在 `song.json` 的 `bga` 对象中指定 `file`（Schema：[`schemas/v1/song.schema.json`](../../schemas/v1/song.schema.json)）。普通相对路径从歌曲目录解析，`package:bga/<文件名>` 从曲包根目录解析，可供多首歌曲共享视频并各自设置循环点。

```json
{
  "bga": {
    "file": "package:bga/example.mp4",
    "loop": { "start": 12.5, "end": 36.5 }
  }
}
```

单个对象或单元素数组由所有难度共享；多元素数组须与 `charts` 等长并按下标对应。以下三难度依次使用封面、单次播放与自第 2 秒起循环：

```json
{
  "bga": [
    null,
    { "file": "bga/background.webm" },
    { "file": "bga/background.webm", "loop": { "start": 2, "end": 10 } }
  ]
}
```

省略 `bga` 时歌曲不归入 BGA 分类；声明 `"bga": null`（或单难度为 `null`）保留 BGA 分类并显示封面。详见[歌曲清单](music-packages.md#歌曲清单songjson)。

## 循环点

`loop` 可省略，省略时视频单次播放并在末尾保持最后一帧。声明时须提供以秒为单位的 `start` 与 `end`，满足 `0 <= start < end` 且不超过视频时长。播放从 `0` 至 `end` 后循环 `[start, end)`。暂停定格当前帧，重试回到 `0`，实时结束演出期间冻结画面。编码时建议在 `start` 处放置关键帧。
