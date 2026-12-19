# EasyRTMP CLI Demo（Windows 命令行调用示例）

本目录是 EasyRTMP 的 Windows 命令行调用示例，通过 `libEasyStreamClient` 读取本地文件或网络流（RTSP / RTMP / HTTP / M3U8），再调用 `libeasyrtmp` 将音视频数据推送到 RTMP 服务器。

## 目录说明

| 文件 | 说明 |
| --- | --- |
| `main.cpp` | 命令行示例源码：拉流、解析媒体信息、回调推流、写文件 |
| `easyrtmp_demo.vcxproj` / `.filters` | Visual Studio 工程文件 |
| `easyrtmp_demo.exe` | 预编译的可执行程序（x64） |
| `libeasyrtmp.dll` / `libeasyrtmp.lib` | EasyRTMP 动态库及导入库 |
| `libEasyStreamClient.dll` / `.lib` | EasyStreamClient 拉流动态库及导入库 |
| `EasyRTMPAPI.h` / `EasyStreamClientAPI.h` / `EasyTypes.h` | 推流、拉流接口头文件 |
| `SpsDecode.h` / `sps_pps.*` / `h265_*` / `bs.h` | H.264/H.265 的 SPS/PPS/VPS 解析 |
| `av*.dll` / `sw*.dll` / `postproc-55.dll` / `libeay32.dll` / `ssleay32.dll` | FFmpeg 及 OpenSSL 运行库 |
| `EasyDarwin.mp4` | 示例本地视频源 |

## 命令行参数

```
easyrtmp_demo.exe -m tcp -d rtsp://srcAddr -s rtmp -f rtmp://dstAddr -t 30
```

| 参数 | 说明 |
| --- | --- |
| `-m` | 拉流传输方式：`tcp` 或 `udp` |
| `-d` | 输入源地址：支持 `rtsp`、`rtmp`、`http`、`m3u8` 及本地文件（如 `EasyDarwin.mp4`） |
| `-s` | 输出方式：`rtmp` 推流到 RTMP 服务器，`file` 保存为本地文件 |
| `-f` | 输出地址：`-s rtmp` 时为 RTMP 推流地址，`-s file` 时为输出文件名 |
| `-t` | 超时时间（秒），到时自动退出 |
| `-l` | 日志级别：`1` 仅控制台输出（默认），`2` 控制台 + 文件 |

### 示例

```bat
:: 拉取 RTSP 流并推送到 RTMP 服务器，运行 30 秒后退出
easyrtmp_demo.exe -m tcp -d rtsp://admin:admin@192.168.1.100/ch1 -s rtmp -f rtmp://127.0.0.1:1935/live/test -t 30

:: 使用自带示例视频文件推流
easyrtmp_demo.exe -m tcp -d EasyDarwin.mp4 -s rtmp -f rtmp://127.0.0.1:1935/live/test -t 30

:: 拉流保存为本地文件
easyrtmp_demo.exe -m tcp -d rtsp://192.168.1.100/ch1 -s file -f cam1_ch1 -t 30
```

## 编译方法

使用 Visual Studio（x64 配置）打开 `easyrtmp_demo.vcxproj` 直接编译即可；编译前请确保 `libeasyrtmp.lib`、`libEasyStreamClient.lib` 与工程在同一目录。

运行前请确认 `libeasyrtmp.dll`、`libEasyStreamClient.dll` 以及 FFmpeg / OpenSSL 相关 DLL 与 `easyrtmp_demo.exe` 位于同一目录。

> 图形界面版本请参见 [Win/GUI](../GUI/README.md)。
