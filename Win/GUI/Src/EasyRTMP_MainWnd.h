/*
	Copyright (c) 2013-2026 EasyDarwin.ORG.  All rights reserved.
	Github: https://github.com/EasyDarwin
	WEChat: EasyDarwin
	Website: http://www.easydarwin.org
*/
#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>

#include <deque>
#include <string>
#include <vector>

#include "EasyTypes.h"
#include "EasyRTMPAPI.h"
#include "EasyStreamClientAPI.h"
#include "FFTranscode/TransCodeAPI.h"
#include "D3DRender/D3DRenderAPI.h"
#include "LocalDevice.h"
#include "resource.h"

// 程序名称与版本号(与 EasyRTMP_Demo.rc 中的版本信息保持一致)
#define APP_NAME				L"EasyRTMP推流演示"
#define APP_VERSION				L"v1.0.0.1"
#define APP_DISPLAY_NAME		L"EasyRTMP推流演示 v1.0.0.1"

// 视频源类型(下拉框索引)
enum SourceTypeIndex
{
	SOURCE_TYPE_NETWORK = 0,		// 网络串流 (RTSP/RTMP/HTTP)
	SOURCE_TYPE_LOCAL_FILE = 1,		// 本地视频文件
	SOURCE_TYPE_LOCAL_DEVICE = 2	// 本地摄像头/麦克风
};

// 推流状态(UI 层)
#define WM_APP_PREVIEW_DONE		(WM_APP + 101)
#define WM_APP_PUSH_STATE		(WM_APP + 102)
#define WM_APP_LOG				(WM_APP + 103)

enum PushUiState
{
	PUSH_UI_IDLE = 0,
	PUSH_UI_CONNECTING,
	PUSH_UI_PUSHING,
	PUSH_UI_RECONNECTING
};

// 预览队列中的一帧
struct PreviewFrameItem
{
	std::vector<unsigned char> data;
	EASY_FRAME_INFO info;
	int rawVideo;
};

// 推流信息面板中的行
enum StatRow
{
	STAT_ROW_STATUS = 0,
	STAT_ROW_CODEC,
	STAT_ROW_RESOLUTION,
	STAT_ROW_FPS,
	STAT_ROW_BITRATE,
	STAT_ROW_DURATION,
	STAT_ROW_BUFFER,
	STAT_ROW_COUNT
};

class CEasyRTMPDemoWnd
{
public:
	CEasyRTMPDemoWnd();
	~CEasyRTMPDemoWnd();

	bool CreateMainWindow(HINSTANCE hInst, int nCmdShow);
	HWND GetHwnd() const { return m_hwnd; }

private:
	// ---------- 窗口过程 ----------
	static ATOM RegisterMainClass(HINSTANCE hInst);
	static ATOM RegisterPreviewClass(HINSTANCE hInst);
	static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
	static LRESULT CALLBACK PreviewWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
	LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
	LRESULT HandlePreviewMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

	// ---------- 界面 ----------
	int Dp(int v) const { return MulDiv(v, m_dpi, 96); }
	void CreateFonts();
	void DestroyGdiObjects();
	bool CreateControls();
	void Layout();
	void ApplyPlaceholders();
	void UpdateControlStates();
	void PaintMain(HDC dc);
	void DrawCard(HDC dc, const RECT& rc, const wchar_t* title);
	void DrawOwnerButton(const DRAWITEMSTRUCT* dis);
	void SetStatusUi(PushUiState state, const wchar_t* text, COLORREF color);
	void UpdateStatsUi();
	void OnPreviewButton();
	void OnPushButton();
	void OnClearLog();
	void OnSourceTypeChanged();
	void OnDeviceChanged();
	void BrowseSourceFile();
	void OnAboutButton();
	void RefreshLocalDevices(bool restoreSelection);
	void UpdateSourceTypeUi();
	int GetSourceTypeIndex() const;
	bool IsLocalDeviceType() const;
	static INT_PTR CALLBACK AboutDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam);

	// ---------- 预览 / 推流引擎 ----------
	static DWORD WINAPI PreviewOpThreadProc(LPVOID lpParam);
	static DWORD WINAPI RenderThreadProc(LPVOID lpParam);
	static int Easy_APICALL StreamClientCallback(void* channelPtr, int frameType, void* pBuf, EASY_FRAME_INFO* frameInfo);
	static int Easy_APICALL RtmpStateCallback(int frameType, char* pBuf, EASY_RTMP_STATE_T state, void* userPtr);

	bool OpenSourceInternal(const std::wstring& url, EASY_RTP_CONNECT_TYPE connType);
	void CloseSourceInternal();
	void StartPreviewOperation(bool open);
	void OnPreviewOpDone();
	bool OpenLocalAudioCapture();
	void CloseLocalAudioCapture();
	static void CALLBACK LocalAudioFrameProc(void* userPtr, const unsigned char* pcm, int len, unsigned int sampleRate, unsigned int channels, unsigned int bitsPerSample);
	void HandleLocalAudioFrame(const unsigned char* pcm, int len, unsigned int sampleRate, unsigned int channels, unsigned int bitsPerSample);
	void EnqueuePreviewFrame(void* pBuf, const EASY_FRAME_INFO& fi, int rawVideo);
	void RenderVideo(const PreviewFrameItem& item);
	void CleanupRenderResources();

	void HandleStreamFrame(int frameType, void* pBuf, EASY_FRAME_INFO* frameInfo);
	void HandleMediaInfoEvent(EASY_MEDIA_INFO_T* mediaInfo);
	void UpdateMediaInfoFromVideo(const EASY_FRAME_INFO& fi, const unsigned char* data, unsigned int len);
	void UpdateMediaInfoFromAudio(const EASY_FRAME_INFO& fi);
	void PushFrameToRtmp(int frameType, void* pBuf, const EASY_FRAME_INFO& fi);
	void StopPushInternal(bool userInitiated, const wchar_t* reason);
	void HandleRtmpState(EASY_RTMP_STATE_T state);
	PushUiState GetPushUiState() const { return m_pushUiState; }

	// ---------- 日志 / 配置 ----------
	void OutputLog(const wchar_t* fmt, ...);
	void FlushLogs();
	void LoadConfig();
	void SaveConfig();
	std::wstring GetConfigPath() const;
	std::wstring GetExeDir() const;
	void ResetStats();

private:
	HINSTANCE m_hInst;
	HWND m_hwnd;
	int m_dpi;

	// GDI 对象
	HFONT m_hFontUI;
	HFONT m_hFontBold;
	HFONT m_hFontTitle;
	HFONT m_hFontBtn;
	HFONT m_hFontLog;
	HFONT m_hFontHint;
	HFONT m_hFontHintSub;
	HBRUSH m_hbrBg;
	HBRUSH m_hbrCard;
	HBRUSH m_hbrPreview;

	// 子控件
	HWND m_hPreview;
	HWND m_hEditRtmp;
	HWND m_hComboType;
	HWND m_hEditSource;
	HWND m_hBtnBrowse;
	HWND m_hComboTransport;
	HWND m_hEditBuffer;
	HWND m_hBtnPreview;
	HWND m_hBtnPush;
	HWND m_hStatCap[STAT_ROW_COUNT];
	HWND m_hStatVal[STAT_ROW_COUNT];
	HWND m_hLog;
	HWND m_hBtnClearLog;
	HWND m_hBtnAbout;

	// 本地摄像头/麦克风
	HWND m_hLblCamera;
	HWND m_hComboCamera;
	HWND m_hLblMic;
	HWND m_hComboMic;
	std::vector<std::wstring> m_videoDevices;
	std::vector<std::wstring> m_audioDevices;
	std::wstring m_savedCameraName;
	std::wstring m_savedMicName;
	WaveInAudioCapture m_audioCapture;
	AacEncoder m_aacEncoder;
	CRITICAL_SECTION m_audioCs;
	std::vector<unsigned char> m_audioPcmBuf;	// 累积的 PCM 数据(等待 AAC 编码)
	std::vector<unsigned char> m_audioAacBuf;	// AAC 编码输出
	std::vector<unsigned char> m_aacRawQueue;	// 待推流的裸 AAC 帧队列(每帧 2 字节长度 + 裸帧)
	unsigned int m_audioSampleRate;
	volatile LONG m_audioCaptureActive;	// 麦克风采集已启动, 回调可统计/推流
	LONG m_audioPtsMs;					// AAC 帧 PTS 累计(ms)
	ULONGLONG m_audioStartTick;
	bool m_localDeviceOpen;				// 当前预览源为本地摄像头/麦克风
	bool m_localVideoOpened;
	bool m_localAudioOpened;

	// 布局矩形(客户区坐标)
	RECT m_rcPreviewCard;
	RECT m_rcRightCard;
	RECT m_rcLogCard;
	int m_infoDividerY1;
	int m_infoTitleY;
	int m_infoDividerY2;

	// 按钮绘制状态
	COLORREF m_previewBtnColor;
	COLORREF m_pushBtnColor;
	COLORREF m_statusColor;

	// 配置
	std::wstring m_iniPath;
	std::wstring m_defaultSourcePath;

	// ---------- 预览运行状态 ----------
	bool m_previewing;				// 预览已开启(UI 状态)
	bool m_previewBusy;				// 正在开启/关闭预览
	bool m_previewBusyClosing;		// 正在执行的动作: true=关闭 false=开启
	HANDLE m_previewOpThread;
	bool m_previewOpResult;
	std::wstring m_previewOpError;
	std::wstring m_pendingUrl;
	std::wstring m_pendingDeviceName;	// 本地摄像头 FriendlyName
	std::wstring m_pendingMicName;		// 本地麦克风名称
	EASY_RTP_CONNECT_TYPE m_pendingConnType;

	Easy_Handle m_streamClient;
	volatile LONG m_sourceActive;	// 数据源已激活, 回调可入队/推流
	ULONGLONG m_previewStartTick;
	volatile LONG m_hasRenderedFrame;

	// 预览队列与渲染线程
	std::deque<PreviewFrameItem> m_frameQueue;
	CRITICAL_SECTION m_queueCs;
	CONDITION_VARIABLE m_queueCv;
	bool m_renderStop;
	HANDLE m_renderThread;
	TRANSCODE_HANDLE m_transcodeHandle;
	TRANSCODE_HANDLE m_swsHandle;
	D3D_HANDLE m_d3dHandle;
	RECT m_renderRect;
	bool m_foundKeyframe;
	bool m_d3dInitFailed;
	int m_previewWidth;
	int m_previewHeight;

	// ---------- 推流运行状态 ----------
	bool m_pushing;					// 用户已点击开始推流(含连接中)
	PushUiState m_pushUiState;
	CRITICAL_SECTION m_pushCs;
	Easy_Handle m_pusher;
	volatile LONG m_pushDesired;
	volatile LONG m_pushConnected;
	std::string m_activeRtmpUrlUtf8;
	int m_bufferKSize;
	ULONGLONG m_pushStartTick;
	ULONGLONG m_pushConnectTick;
	ULONGLONG m_pushedBytes;
	LONG m_pushedVideoFrames;
	LONG m_pushedAudioFrames;
	int m_sendFailCount;

	// ---------- 推流时间轴(统一音视频 PTS, 单位毫秒) ----------
	// libeasyrtmp 以 u32PTS(毫秒) 作为 FLV/RTMP 时间戳, 故需归一化:
	// 不同数据源(网络串流/本地文件/摄像头)的 PTS 起点差异很大, 统一换算为
	// "自推流开始以来的毫秒数", 保证音视频同步且时间戳不溢出 24 位 FLV 字段
	CRITICAL_SECTION m_tsCs;
	unsigned int m_pushTsBase;			// 推流时间轴起点(毫秒, 0 表示尚未建立)
	unsigned int m_srcPtsBase;			// 数据源首个视频帧的原始 PTS
	int m_srcPtsBaseValid;				// 是否已记录源 PTS 基准
	unsigned int m_audioTsOffset;		// 音频帧相对推流起点的偏移(毫秒)

	// 媒体信息(回调线程更新, UI/推流线程读取)
	CRITICAL_SECTION m_mediaCs;
	EASY_MEDIA_INFO_T m_mediaInfo;
	bool m_metadataDirty;
	unsigned int m_uiVideoCodec;
	int m_uiWidth;
	int m_uiHeight;
	int m_uiFps;
	bool m_hasMediaInfo;

	// 统计
	volatile LONG m_recvVideoFrames;
	volatile LONG m_recvAudioFrames;
	ULONGLONG m_lastStatTick;
	ULONGLONG m_lastStatBytes;
	LONG m_lastVideoFrames;
	LONG m_lastAudioFrames;
	double m_statKbps;
	double m_statFps;
	ULONGLONG m_stateChangeTick;

	// ---------- 日志 ----------
	CRITICAL_SECTION m_logCs;
	std::deque<std::wstring> m_logQueue;
	volatile LONG m_logPostPending;

	// 防止重复释放
	bool m_destroyed;
};
