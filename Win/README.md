# EasyRTMP Windows 调用示例

本目录包含 EasyRTMP 在 Windows 平台上的两套调用示例：

| 目录 | 说明 |
| --- | --- |
| [CLI](CLI/README.md) | 命令行调用示例：`easyrtmp_demo.exe`，读取本地文件或网络流并推送到 RTMP 服务器 |
| [GUI](GUI/README.md) | 图形界面调用示例：`EasyRTMP推流演示 v1.0.0.1`（EasyRTMP_Demo.exe），支持网络串流 / 本地视频 / 本地 USB Camera + Microphone 音视频源、实时预览、RTMP 推流、统计信息、运行日志与「关于我们」 |

- **CLI Demo**：保留原有命令行示例，源码与可执行程序归档在 `CLI` 目录，使用 Visual Studio 打开 `CLI/easyrtmp_demo.vcxproj` 编译。
- **GUI Demo**：新增的纯 Win32 图形界面程序，源码与工程文件位于 `GUI/Src`，运行文件位于 `GUI/Bin`，使用 Visual Studio 打开 `GUI/Src/EasyRTMP_Demo.sln` 编译。

两者底层均调用 `libeasyrtmp` 完成 RTMP 推流；GUI Demo 额外使用 `libEasyStreamClient` 拉流、`FFTransCode` 解码预览、`D3DRender` 渲染画面，并通过 DirectShow / waveIn 枚举和采集本地摄像头与麦克风，使用 `libEasyAACEncoder.dll` 将 PCM 编码为 AAC 后推流。
