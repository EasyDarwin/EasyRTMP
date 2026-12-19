# EasyRTMP GUI Demo（Windows 图形界面调用示例）

程序名称：**EasyRTMP推流演示 v1.0.0.1**。

基于纯 Win32 + GDI 编写的 EasyRTMP 图形界面演示程序，参考 EasyGBD Windows Demo 的交互方式实现：选择本地视频文件、网络串流或本地 USB Camera / Microphone 作为音视频源，实时预览解码画面，并将音视频数据通过 `libeasyrtmp` 推送到 RTMP 服务器。

- 视频源拉取：`libEasyStreamClient`（支持本地文件、RTSP / RTMP / HTTP / M3U8，TCP / UDP 传输）
- 视频预览解码：`FFTransCode`（FFmpeg 解码为 YUY2）
- 画面渲染：`D3DRender`（Direct3D 9 渲染到预览窗口）
- 推流：`libeasyrtmp`（`EasyRTMP_Create / Connect / InitMetadata / SendPacket / GetBufInfo / Release`）
- 界面：不依赖 MFC，使用系统自带控件 + 自绘按钮，支持高 DPI 缩放

## 目录结构

```
Win/GUI/
├── Bin/                        运行目录（可执行文件、运行库 DLL、示例视频）
│   ├── EasyRTMP_Demo.exe
│   ├── EasyDarwin.mp4
│   ├── libeasyrtmp.dll / libEasyStreamClient.dll / libEasyAACEncoder.dll
│   ├── FFTransCode.dll / D3DRender.dll / d3dx9_43.dll
│   ├── avcodec-58.dll / avformat-58.dll / avfilter-7.dll / avutil-56.dll
│   ├── swscale-5.dll / swresample-3.dll / postproc-55.dll
│   └── libeay32.dll / ssleay32.dll / msvcp140.dll / vcruntime140*.dll
└── Src/                        源码与工程文件
    ├── EasyRTMP_Demo.sln       Visual Studio 解决方案（x64）
    ├── EasyRTMP_Demo.vcxproj   工程文件
    ├── EasyRTMP_Demo.cpp       程序入口（wWinMain）
    ├── EasyRTMP_MainWnd.h/.cpp 主窗口、控件布局、自绘、统计显示、日志、配置读写
    ├── EasyRTMP_Engine.cpp     拉流回调、解码渲染线程、媒体信息解析、RTMP 推流状态机
    ├── LocalDevice.h/.cpp      本地设备枚举、waveIn 麦克风采集、AAC 编码器封装
    ├── EasyRTMP_Demo.rc        图标 / 版本信息 / Manifest 资源
    ├── EasyRTMP_Demo.manifest  公共控件 v6、DPI 感知、asInvoker
    ├── resource.h              控件 ID 定义
    ├── res/EasyRTMP_Demo.ico   程序图标
    ├── EasyRTMPAPI.h / EasyTypes.h / EasyStreamClientAPI.h
    ├── SpsDecode.h / sps_pps.* / h265_* / bs.h   H.264/H.265 参数集解析
    ├── FFTranscode/            TransCodeAPI.h、FFTransCode.lib
    └── D3DRender/              D3DRenderAPI.h、VADef.h、D3DRender.lib
```

## 功能说明

1. **视频源设置**
   - 视频源类型：`网络串流` / `本地视频文件` / `本地摄像头/麦克风`
   - 视频源地址：本地文件可点击「浏览...」选择；网络串流支持 `rtsp://`、`rtmp://`、`http://`、`m3u8` 等地址
   - 本地摄像头/麦克风：自动枚举 DirectShow 摄像头与 waveIn 麦克风，分别选择后开启预览即可同时推送 H.264 视频和 AAC 音频（PCM 8000Hz/16bit/单声道 经 `libEasyAACEncoder` 转 AAC）
   - 选择网络串流或本地设备时「浏览...」按钮自动隐藏，视频源地址输入框与上方控件保持同宽
   - 传输方式：`TCP` / `UDP`（网络串流与本地摄像头时生效）
2. **预览**
   - 点击「开启预览」异步打开视频源，解码后的画面按比例渲染到左侧预览区域
   - 关闭预览时自动停止拉流并释放解码与渲染资源
3. **推流**
   - 填写 RTMP 推流地址（如 `rtmp://127.0.0.1:1935/live/test`）与推流缓冲（KB）
   - 点击「开始推流」后在预览的同时将原始 H.264/H.265 + AAC 等音视频帧推送出去，推流期间可继续预览
   - 支持断线重连提示、连接失败 / 推流错误自动停止、长时间无数据自动停止
4. **推流信息**
   - 状态（未推流 / 连接中 / 推流中 / 连接中断等待重连 / 连接失败 / 推流错误）
   - 视频编码、分辨率、帧率、码率、推流时长、发送缓冲（`EasyRTMP_GetBufInfo`）
5. **运行日志**
   - 带毫秒时间戳记录启动信息、拉流事件、媒体信息（编码 / 帧率 / 采样率 / 声道）、连接状态、错误原因等
   - 支持一键清空，日志过长自动截断；同时写入同目录 `EasyRTMP_Demo_app.log`，便于排查
6. **关于我们**
   - 右下角「关于我们」按钮弹出对话框，简要介绍 EasyDarwin 开源社区
7. **配置保存**
   - 退出时自动将推流地址、视频源类型与地址、摄像头/麦克风名称、传输方式、推流缓冲保存到可执行文件同目录的 `EasyRTMP_Demo.ini`，下次启动自动加载

## 使用步骤

1. 运行 `Bin\EasyRTMP_Demo.exe`
2. 确认「视频源类型」与「视频源地址」（默认使用同目录下的 `EasyDarwin.mp4`）
3. 点击「开启预览」，确认预览画面正常
4. 填写 RTMP 推流地址，点击「开始推流」，状态变为「推流中」并开始统计码率与发送缓冲
5. 点击「停止推流」结束推送；关闭窗口时若正在推流会二次确认

## 编译方法

### Visual Studio

使用 Visual Studio（建议 VS 2022 及以上，工具集 v143，x64 平台）打开 `Src\EasyRTMP_Demo.sln`，选择 `Debug|x64` 或 `Release|x64` 编译，输出目录为 `Win\GUI\Bin\`。

工程已配置：Unicode 字符集、`/utf-8` 源码字符集、C++17、附加包含目录 `FFTranscode` / `D3DRender`，链接 `libeasyrtmp.lib`、`libEasyStreamClient.lib`、`FFTransCode.lib`、`D3DRender.lib` 及系统库（含 `strmiids.lib`，用于 DirectShow 设备枚举）。AAC 编码通过运行时加载 `libEasyAACEncoder.dll` 实现，无需额外静态库。

`EasyRTMP_Demo.rc` 顶部声明了 `#pragma code_page(65001)`，确保资源中的中文（如「关于我们」对话框）按 UTF-8 编译；用 MinGW `windres` 编译时也可等价使用 `-c 65001` 参数，否则中文会变成乱码。

### MinGW-w64（可选）

在 `Win/GUI` 目录下执行（需 MinGW-w64 g++ 14+ 与 windres）：

```bash
cd Src
windres --target=pe-x86-64 -O coff -i EasyRTMP_Demo.rc -o obj.res
cd ..
g++ -std=c++17 -O2 -mwindows -municode -static \
    -finput-charset=UTF-8 -fwide-exec-charset=UTF-16LE \
    -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0601 \
    -ISrc -ISrc/FFTranscode -ISrc/D3DRender \
    Src/EasyRTMP_Demo.cpp Src/EasyRTMP_MainWnd.cpp Src/EasyRTMP_Engine.cpp \
    Src/LocalDevice.cpp Src/sps_pps.cpp Src/h265_stream.cpp Src/h265_sei.cpp obj.res \
    -o Bin/EasyRTMP_Demo.exe \
    Src/libeasyrtmp.lib Src/libEasyStreamClient.lib \
    Src/FFTranscode/FFTransCode.lib Src/D3DRender/D3DRender.lib \
    -lcomdlg32 -lcomctl32 -lgdi32 -luser32 -lole32 -loleaut32 -luuid -lshlwapi -lwinmm -lws2_32 -lstrmiids
```

## 注意事项

- 依赖库均为 x64 版本，请使用 x64 配置编译和运行。
- `Bin` 目录下已包含运行所需的全部 DLL；若拷贝到其他目录运行，请保证 DLL 与 exe 位于同一目录（含 `libEasyAACEncoder.dll`）。
- 本地摄像头/麦克风推流时，音频由 `libEasyAACEncoder.dll`（FAAC 内核）编码为 AAC 裸流后交给 `libeasyrtmp`，因此该 DLL 不可缺失。
- 推流前请确保 RTMP 服务器已启动且地址、端口、应用名、流名正确；可在本机部署 EasyDarwin（RTMP 默认端口 1935）后推流到 `rtmp://127.0.0.1:1935/live/test` 进行验证。
- 本地视频文件播放结束后，EasyStreamClient 会自动重连并从头继续播放，可用于持续推流演示。
- 推流地址、视频源等配置保存在 `EasyRTMP_Demo.ini`，删除该文件即可恢复默认配置。

> 命令行版本请参见 [Win/CLI](../CLI/README.md)。
