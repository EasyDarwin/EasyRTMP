/*
	Copyright (c) 2013-2026 EasyDarwin.ORG.  All rights reserved.
	Github: https://github.com/EasyDarwin
	WEChat: EasyDarwin
	Website: http://www.easydarwin.org
*/
#include "EasyRTMP_MainWnd.h"

#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>
#include <richedit.h>

#define TIMER_STATS				1
#define LOG_MAX_CHARS			120000

static const COLORREF COLOR_BG = RGB(240, 242, 245);
static const COLORREF COLOR_CARD = RGB(255, 255, 255);
static const COLORREF COLOR_CARD_BORDER = RGB(223, 227, 234);
static const COLORREF COLOR_TEXT = RGB(34, 38, 46);
static const COLORREF COLOR_TEXT_SUB = RGB(110, 116, 128);
static const COLORREF COLOR_GREEN = RGB(103, 194, 58);
static const COLORREF COLOR_RED = RGB(245, 108, 108);
static const COLORREF COLOR_ORANGE = RGB(230, 162, 60);
static const COLORREF COLOR_GRAY = RGB(130, 136, 148);
static const COLORREF COLOR_BTN_DISABLED = RGB(196, 200, 206);
static const COLORREF COLOR_PREVIEW_BG = RGB(16, 18, 22);

static COLORREF DarkenColor(COLORREF c, double factor)
{
	int r = (int)(GetRValue(c) * factor);
	int g = (int)(GetGValue(c) * factor);
	int b = (int)(GetBValue(c) * factor);
	if (r > 255) r = 255;
	if (g > 255) g = 255;
	if (b > 255) b = 255;
	return RGB(r, g, b);
}

static std::wstring Utf8ToWide(const char* s)
{
	if (NULL == s || '\0' == s[0])
	{
		return std::wstring();
	}
	int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
	if (len <= 0)
	{
		return std::wstring();
	}
	std::wstring out;
	out.resize((size_t)len);
	MultiByteToWideChar(CP_UTF8, 0, s, -1, &out[0], len);
	while (!out.empty() && out.back() == L'\0')
	{
		out.pop_back();
	}
	return out;
}

static std::wstring GetControlText(HWND hWnd)
{
	if (NULL == hWnd)
	{
		return std::wstring();
	}
	int len = GetWindowTextLengthW(hWnd);
	if (len <= 0)
	{
		return std::wstring();
	}
	std::wstring text;
	text.resize((size_t)len + 1);
	GetWindowTextW(hWnd, &text[0], len + 1);
	text.resize((size_t)len);
	return text;
}

static std::wstring TrimText(const std::wstring& s)
{
	size_t b = 0;
	size_t e = s.size();
	while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r' || s[b] == L'\n'))
	{
		b++;
	}
	while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r' || s[e - 1] == L'\n'))
	{
		e--;
	}
	return s.substr(b, e - b);
}

// ============================================================================
// 构造/析构
// ============================================================================

CEasyRTMPDemoWnd::CEasyRTMPDemoWnd()
{
	m_hInst = NULL;
	m_hwnd = NULL;
	m_dpi = 96;

	m_hFontUI = NULL;
	m_hFontBold = NULL;
	m_hFontTitle = NULL;
	m_hFontBtn = NULL;
	m_hFontLog = NULL;
	m_hFontHint = NULL;
	m_hFontHintSub = NULL;
	m_hbrBg = NULL;
	m_hbrCard = NULL;
	m_hbrPreview = NULL;

	m_hPreview = NULL;
	m_hEditRtmp = NULL;
	m_hComboType = NULL;
	m_hEditSource = NULL;
	m_hBtnBrowse = NULL;
	m_hComboTransport = NULL;
	m_hEditBuffer = NULL;
	m_hBtnPreview = NULL;
	m_hBtnPush = NULL;
	m_hLog = NULL;
	m_hBtnClearLog = NULL;
	m_hBtnAbout = NULL;
	m_hLblCamera = NULL;
	m_hComboCamera = NULL;
	m_hLblMic = NULL;
	m_hComboMic = NULL;
	m_audioCaptureActive = 0;
	m_audioPtsMs = 0;
	m_audioStartTick = 0;
	m_localDeviceOpen = false;
	m_localVideoOpened = false;
	m_localAudioOpened = false;
	for (int i = 0; i < STAT_ROW_COUNT; i++)
	{
		m_hStatCap[i] = NULL;
		m_hStatVal[i] = NULL;
	}
	memset(&m_rcPreviewCard, 0, sizeof(m_rcPreviewCard));
	memset(&m_rcRightCard, 0, sizeof(m_rcRightCard));
	memset(&m_rcLogCard, 0, sizeof(m_rcLogCard));
	m_infoDividerY1 = 0;
	m_infoTitleY = 0;
	m_infoDividerY2 = 0;

	m_previewBtnColor = COLOR_GREEN;
	m_pushBtnColor = COLOR_GREEN;
	m_statusColor = COLOR_GRAY;

	m_previewing = false;
	m_previewBusy = false;
	m_previewBusyClosing = false;
	m_previewOpThread = NULL;
	m_previewOpResult = false;
	m_pendingConnType = EASY_RTP_OVER_TCP;

	m_streamClient = NULL;
	m_sourceActive = 0;
	m_previewStartTick = 0;
	m_hasRenderedFrame = 0;

	InitializeCriticalSection(&m_queueCs);
	InitializeConditionVariable(&m_queueCv);
	m_renderStop = false;
	m_renderThread = NULL;
	m_transcodeHandle = NULL;
	m_swsHandle = NULL;
	m_d3dHandle = NULL;
	memset(&m_renderRect, 0, sizeof(m_renderRect));
	m_foundKeyframe = false;
	m_d3dInitFailed = false;
	m_previewWidth = 0;
	m_previewHeight = 0;

	m_pushing = false;
	m_pushUiState = PUSH_UI_IDLE;
	InitializeCriticalSection(&m_pushCs);
	m_pusher = NULL;
	m_pushDesired = 0;
	m_pushConnected = 0;
	m_bufferKSize = 1024;
	m_pushStartTick = 0;
	m_pushConnectTick = 0;
	m_pushedBytes = 0;
	m_pushedVideoFrames = 0;
	m_pushedAudioFrames = 0;
	m_sendFailCount = 0;

	InitializeCriticalSection(&m_tsCs);
	m_pushTsBase = 0;
	m_srcPtsBase = 0;
	m_srcPtsBaseValid = 0;
	m_audioTsOffset = 0;

	InitializeCriticalSection(&m_mediaCs);
	memset(&m_mediaInfo, 0, sizeof(m_mediaInfo));
	m_metadataDirty = false;
	m_uiVideoCodec = 0;
	m_uiWidth = 0;
	m_uiHeight = 0;
	m_uiFps = 0;
	m_hasMediaInfo = false;

	m_recvVideoFrames = 0;
	m_recvAudioFrames = 0;
	m_lastStatTick = 0;
	m_lastStatBytes = 0;
	m_lastVideoFrames = 0;
	m_lastAudioFrames = 0;
	m_statKbps = 0.0;
	m_statFps = 0.0;
	m_stateChangeTick = 0;

	InitializeCriticalSection(&m_logCs);
	m_logPostPending = 0;

	InitializeCriticalSection(&m_audioCs);
	m_audioSampleRate = 8000;

	m_destroyed = false;
}

CEasyRTMPDemoWnd::~CEasyRTMPDemoWnd()
{
	DeleteCriticalSection(&m_tsCs);
	DeleteCriticalSection(&m_audioCs);
	DeleteCriticalSection(&m_logCs);
	DeleteCriticalSection(&m_mediaCs);
	DeleteCriticalSection(&m_pushCs);
	DeleteCriticalSection(&m_queueCs);
}

// ============================================================================
// 窗口创建
// ============================================================================

ATOM CEasyRTMPDemoWnd::RegisterMainClass(HINSTANCE hInst)
{
	WNDCLASSEXW wc;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = MainWndProc;
	wc.hInstance = hInst;
	wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDR_MAINFRAME), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
	wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDR_MAINFRAME), IMAGE_ICON, 16, 16, LR_SHARED);
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszClassName = L"EasyRTMPDemoMainWnd";
	return RegisterClassExW(&wc);
}

ATOM CEasyRTMPDemoWnd::RegisterPreviewClass(HINSTANCE hInst)
{
	WNDCLASSEXW wc;
	memset(&wc, 0, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = CEasyRTMPDemoWnd::PreviewWndProc;
	wc.hInstance = hInst;
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.hbrBackground = NULL;
	wc.lpszClassName = L"EasyRTMPDemoPreviewWnd";
	return RegisterClassExW(&wc);
}

bool CEasyRTMPDemoWnd::CreateMainWindow(HINSTANCE hInst, int nCmdShow)
{
	m_hInst = hInst;

	HDC screenDc = GetDC(NULL);
	int dpi = GetDeviceCaps(screenDc, LOGPIXELSX);
	ReleaseDC(NULL, screenDc);
	if (dpi < 96)
	{
		dpi = 96;
	}
	m_dpi = dpi;

	if (0 == RegisterMainClass(hInst))
	{
		return false;
	}
	if (0 == RegisterPreviewClass(hInst))
	{
		return false;
	}

	DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
	RECT rc = { 0, 0, Dp(1100), Dp(780) };
	AdjustWindowRectEx(&rc, style, FALSE, 0);
	int w = rc.right - rc.left;
	int h = rc.bottom - rc.top;
	int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
	int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
	if (x < 0) x = 0;
	if (y < 0) y = 0;

	m_hwnd = CreateWindowExW(0, L"EasyRTMPDemoMainWnd", APP_DISPLAY_NAME,
		style, x, y, w, h, NULL, NULL, hInst, this);
	if (NULL == m_hwnd)
	{
		return false;
	}

	ShowWindow(m_hwnd, nCmdShow);
	UpdateWindow(m_hwnd);
	return true;
}

LRESULT CALLBACK CEasyRTMPDemoWnd::MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
	if (msg == WM_NCCREATE)
	{
		CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
		pThis = (CEasyRTMPDemoWnd*)cs->lpCreateParams;
		if (NULL != pThis)
		{
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
			pThis->m_hwnd = hwnd;
		}
	}
	if (NULL != pThis)
	{
		return pThis->HandleMessage(msg, wParam, lParam);
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK CEasyRTMPDemoWnd::PreviewWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
	if (msg == WM_NCCREATE)
	{
		CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
		pThis = (CEasyRTMPDemoWnd*)cs->lpCreateParams;
		if (NULL != pThis)
		{
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)pThis);
		}
	}
	if (NULL != pThis)
	{
		return pThis->HandlePreviewMessage(hwnd, msg, wParam, lParam);
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CEasyRTMPDemoWnd::HandlePreviewMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
	{
		PAINTSTRUCT ps;
		HDC dc = BeginPaint(hwnd, &ps);

		// D3D 正在渲染时保留其画面, 仅验证绘制区域
		if (1 == InterlockedCompareExchange(&m_hasRenderedFrame, 1, 1) &&
			1 == InterlockedCompareExchange(&m_sourceActive, 1, 1))
		{
			EndPaint(hwnd, &ps);
			return 0;
		}

		RECT rc;
		GetClientRect(hwnd, &rc);
		FillRect(dc, &rc, m_hbrPreview);

		bool waiting = (m_previewBusy && !m_previewBusyClosing) || m_previewing || (1 == InterlockedCompareExchange(&m_sourceActive, 1, 1));
		const wchar_t* title = NULL;
		const wchar_t* sub = NULL;
		if (m_d3dInitFailed)
		{
			title = L"视频渲染初始化失败";
			sub = L"请检查显卡驱动或 D3DRender / d3dx9_43 运行库";
		}
		else if (waiting)
		{
			title = L"正在等待视频帧...";
			sub = L"正在连接视频源，请稍候";
		}
		else
		{
			title = L"EasyRTMP 视频预览";
			sub = L"选择视频源后点击「开启预览」查看画面";
		}

		SetBkMode(dc, TRANSPARENT);
		int cy = (rc.top + rc.bottom) / 2;
		RECT rtTitle = { rc.left + Dp(20), cy - Dp(34), rc.right - Dp(20), cy - Dp(2) };
		HGDIOBJ oldFont = SelectObject(dc, m_hFontHint);
		SetTextColor(dc, RGB(150, 158, 172));
		DrawTextW(dc, title, -1, &rtTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

		RECT rtSub = { rc.left + Dp(20), cy + Dp(2), rc.right - Dp(20), cy + Dp(26) };
		SelectObject(dc, m_hFontHintSub);
		SetTextColor(dc, RGB(104, 112, 126));
		DrawTextW(dc, sub, -1, &rtSub, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
		SelectObject(dc, oldFont);

		EndPaint(hwnd, &ps);
		return 0;
	}

	default:
		break;
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// GDI / 控件创建
// ============================================================================

void CEasyRTMPDemoWnd::CreateFonts()
{
	HDC dc = GetDC(m_hwnd);
	int dpiY = GetDeviceCaps(dc, LOGPIXELSY);
	ReleaseDC(m_hwnd, dc);

	#define MAKE_FONT(pt, bold, face) CreateFontW(-MulDiv((pt), dpiY, 72), 0, 0, 0, (bold) ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE, \
		DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, (face))

	m_hFontUI = MAKE_FONT(9, false, L"Microsoft YaHei UI");
	m_hFontBold = MAKE_FONT(9, true, L"Microsoft YaHei UI");
	m_hFontTitle = MAKE_FONT(10, true, L"Microsoft YaHei UI");
	m_hFontBtn = MAKE_FONT(10, true, L"Microsoft YaHei UI");
	m_hFontLog = MAKE_FONT(9, false, L"Consolas");
	m_hFontHint = MAKE_FONT(16, true, L"Microsoft YaHei UI");
	m_hFontHintSub = MAKE_FONT(9, false, L"Microsoft YaHei UI");
	#undef MAKE_FONT

	m_hbrBg = CreateSolidBrush(COLOR_BG);
	m_hbrCard = CreateSolidBrush(COLOR_CARD);
	m_hbrPreview = CreateSolidBrush(COLOR_PREVIEW_BG);
}

void CEasyRTMPDemoWnd::DestroyGdiObjects()
{
	if (m_hFontUI) { DeleteObject(m_hFontUI); m_hFontUI = NULL; }
	if (m_hFontBold) { DeleteObject(m_hFontBold); m_hFontBold = NULL; }
	if (m_hFontTitle) { DeleteObject(m_hFontTitle); m_hFontTitle = NULL; }
	if (m_hFontBtn) { DeleteObject(m_hFontBtn); m_hFontBtn = NULL; }
	if (m_hFontLog) { DeleteObject(m_hFontLog); m_hFontLog = NULL; }
	if (m_hFontHint) { DeleteObject(m_hFontHint); m_hFontHint = NULL; }
	if (m_hFontHintSub) { DeleteObject(m_hFontHintSub); m_hFontHintSub = NULL; }
	if (m_hbrBg) { DeleteObject(m_hbrBg); m_hbrBg = NULL; }
	if (m_hbrCard) { DeleteObject(m_hbrCard); m_hbrCard = NULL; }
	if (m_hbrPreview) { DeleteObject(m_hbrPreview); m_hbrPreview = NULL; }
}

bool CEasyRTMPDemoWnd::CreateControls()
{
	// 预览窗口
	m_hPreview = CreateWindowExW(0, L"EasyRTMPDemoPreviewWnd", NULL, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
		0, 0, Dp(100), Dp(100), m_hwnd, NULL, m_hInst, this);

	// 右侧设置面板
	const wchar_t* capTexts[STAT_ROW_COUNT] = { L"状态:", L"视频编码:", L"分辨率:", L"帧率:", L"码率:", L"推流时长:", L"发送缓冲:" };
	const int capIds[STAT_ROW_COUNT] = { IDC_STATIC_STATUS_CAP, IDC_STATIC_CODEC_CAP, IDC_STATIC_RESOLUTION_CAP, IDC_STATIC_FPS_CAP, IDC_STATIC_BITRATE_CAP, IDC_STATIC_DURATION_CAP, IDC_STATIC_BUFFERINFO_CAP };
	const int valIds[STAT_ROW_COUNT] = { IDC_STATIC_STATUS, IDC_STATIC_CODEC, IDC_STATIC_RESOLUTION, IDC_STATIC_FPS, IDC_STATIC_BITRATE, IDC_STATIC_DURATION, IDC_STATIC_BUFFERINFO };
	const wchar_t* valTexts[STAT_ROW_COUNT] = { L"未推流", L"--", L"--", L"--", L"0 kbps", L"00:00:00", L"--" };

	HWND hLblRtmp = CreateWindowExW(0, L"STATIC", L"RTMP 推流地址:", WS_CHILD | WS_VISIBLE | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_RTMP_LABEL, m_hInst, NULL);
	SendMessageW(hLblRtmp, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hEditRtmp = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_EDIT_RTMP_URL, m_hInst, NULL);
	SendMessageW(m_hEditRtmp, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	HWND hLblType = CreateWindowExW(0, L"STATIC", L"视频源类型:", WS_CHILD | WS_VISIBLE | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_TYPE_LABEL, m_hInst, NULL);
	SendMessageW(hLblType, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hComboType = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
		0, 0, 10, Dp(140), m_hwnd, (HMENU)(INT_PTR)IDC_COMBO_SOURCE_TYPE, m_hInst, NULL);
	SendMessageW(m_hComboType, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);
	SendMessageW(m_hComboType, CB_ADDSTRING, 0, (LPARAM)L"网络串流 (RTSP/RTMP/HTTP)");
	SendMessageW(m_hComboType, CB_ADDSTRING, 0, (LPARAM)L"本地视频文件");
	SendMessageW(m_hComboType, CB_ADDSTRING, 0, (LPARAM)L"本地摄像头/麦克风");
	SendMessageW(m_hComboType, CB_SETCURSEL, SOURCE_TYPE_LOCAL_FILE, 0);

	HWND hLblSource = CreateWindowExW(0, L"STATIC", L"视频源地址:", WS_CHILD | WS_VISIBLE | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_SOURCE_LABEL, m_hInst, NULL);
	SendMessageW(hLblSource, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hEditSource = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | ES_AUTOHSCROLL,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_EDIT_SOURCE_URL, m_hInst, NULL);
	SendMessageW(m_hEditSource, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hBtnBrowse = CreateWindowExW(0, L"BUTTON", L"浏览...", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_BUTTON_BROWSE, m_hInst, NULL);
	SendMessageW(m_hBtnBrowse, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	// 本地摄像头/麦克风选择(仅当视频源类型为"本地摄像头/麦克风"时显示)
	m_hLblCamera = CreateWindowExW(0, L"STATIC", L"摄像头:", WS_CHILD | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_CAMERA_LABEL, m_hInst, NULL);
	SendMessageW(m_hLblCamera, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hComboCamera = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
		0, 0, 10, Dp(160), m_hwnd, (HMENU)(INT_PTR)IDC_COMBO_CAMERA, m_hInst, NULL);
	SendMessageW(m_hComboCamera, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hLblMic = CreateWindowExW(0, L"STATIC", L"麦克风:", WS_CHILD | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_MIC_LABEL, m_hInst, NULL);
	SendMessageW(m_hLblMic, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hComboMic = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
		0, 0, 10, Dp(160), m_hwnd, (HMENU)(INT_PTR)IDC_COMBO_MIC, m_hInst, NULL);
	SendMessageW(m_hComboMic, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	HWND hLblTransport = CreateWindowExW(0, L"STATIC", L"传输方式:", WS_CHILD | WS_VISIBLE | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_TRANSPORT_LABEL, m_hInst, NULL);
	SendMessageW(hLblTransport, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	HWND hLblBuffer = CreateWindowExW(0, L"STATIC", L"推流缓冲 (KB):", WS_CHILD | WS_VISIBLE | SS_LEFT,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_STATIC_BUFFER_LABEL, m_hInst, NULL);
	SendMessageW(hLblBuffer, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hComboTransport = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
		0, 0, 10, Dp(120), m_hwnd, (HMENU)(INT_PTR)IDC_COMBO_TRANSPORT, m_hInst, NULL);
	SendMessageW(m_hComboTransport, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);
	SendMessageW(m_hComboTransport, CB_ADDSTRING, 0, (LPARAM)L"TCP");
	SendMessageW(m_hComboTransport, CB_ADDSTRING, 0, (LPARAM)L"UDP");
	SendMessageW(m_hComboTransport, CB_SETCURSEL, 0, 0);

	m_hEditBuffer = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1024", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_EDIT_BUFFER, m_hInst, NULL);
	SendMessageW(m_hEditBuffer, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	for (int i = 0; i < STAT_ROW_COUNT; i++)
	{
		m_hStatCap[i] = CreateWindowExW(0, L"STATIC", capTexts[i], WS_CHILD | WS_VISIBLE | SS_LEFT,
			0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)capIds[i], m_hInst, NULL);
		SendMessageW(m_hStatCap[i], WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

		m_hStatVal[i] = CreateWindowExW(0, L"STATIC", valTexts[i], WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS,
			0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)valIds[i], m_hInst, NULL);
		SendMessageW(m_hStatVal[i], WM_SETFONT, (WPARAM)(i == STAT_ROW_STATUS ? m_hFontBold : m_hFontUI), TRUE);
	}

	m_hBtnPreview = CreateWindowExW(0, L"BUTTON", L"开启预览", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_BUTTON_PREVIEW, m_hInst, NULL);
	SendMessageW(m_hBtnPreview, WM_SETFONT, (WPARAM)m_hFontBtn, TRUE);

	m_hBtnPush = CreateWindowExW(0, L"BUTTON", L"开始推流", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_BUTTON_PUSH, m_hInst, NULL);
	SendMessageW(m_hBtnPush, WM_SETFONT, (WPARAM)m_hFontBtn, TRUE);

	// 日志
	LoadLibraryW(L"Msftedit.dll");
	m_hLog = CreateWindowExW(0, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | ES_NOHIDESEL,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_RICHEDIT_LOG, m_hInst, NULL);
	if (NULL != m_hLog)
	{
		SendMessageW(m_hLog, WM_SETFONT, (WPARAM)m_hFontLog, TRUE);
		SendMessageW(m_hLog, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(255, 255, 255));
		SendMessageW(m_hLog, EM_SETREADONLY, TRUE, 0);
	}

	m_hBtnClearLog = CreateWindowExW(0, L"BUTTON", L"清空日志", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_BUTTON_CLEAR_LOG, m_hInst, NULL);
	SendMessageW(m_hBtnClearLog, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	m_hBtnAbout = CreateWindowExW(0, L"BUTTON", L"关于我们", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
		0, 0, 10, 10, m_hwnd, (HMENU)(INT_PTR)IDC_BUTTON_ABOUT, m_hInst, NULL);
	SendMessageW(m_hBtnAbout, WM_SETFONT, (WPARAM)m_hFontUI, TRUE);

	return NULL != m_hPreview && NULL != m_hEditRtmp && NULL != m_hLog;
}

// ============================================================================
// 布局与绘制
// ============================================================================

void CEasyRTMPDemoWnd::Layout()
{
	RECT rcClient;
	GetClientRect(m_hwnd, &rcClient);
	int W = rcClient.right - rcClient.left;
	int H = rcClient.bottom - rcClient.top;
	if (W < Dp(700) || H < Dp(560))
	{
		return;
	}

	int margin = Dp(14);
	int gap = Dp(12);
	int rightW = Dp(350);
	int logH = Dp(170);

	m_rcPreviewCard.left = margin;
	m_rcPreviewCard.top = margin;
	m_rcPreviewCard.right = W - margin - gap - rightW;
	m_rcPreviewCard.bottom = H - margin - gap - logH;

	m_rcRightCard.left = W - margin - rightW;
	m_rcRightCard.top = margin;
	m_rcRightCard.right = W - margin;
	m_rcRightCard.bottom = m_rcPreviewCard.bottom;

	m_rcLogCard.left = margin;
	m_rcLogCard.top = m_rcPreviewCard.bottom + gap;
	m_rcLogCard.right = W - margin;
	m_rcLogCard.bottom = H - margin;

	// 预览区域
	int pvLeft = m_rcPreviewCard.left + Dp(12);
	int pvTop = m_rcPreviewCard.top + Dp(38);
	int pvRight = m_rcPreviewCard.right - Dp(12);
	int pvBottom = m_rcPreviewCard.bottom - Dp(12);
	if (pvRight - pvLeft < 10) pvRight = pvLeft + 10;
	if (pvBottom - pvTop < 10) pvBottom = pvTop + 10;
	MoveWindow(m_hPreview, pvLeft, pvTop, pvRight - pvLeft, pvBottom - pvTop, TRUE);

	// 右侧面板
	int rx = m_rcRightCard.left + Dp(18);
	int rw = (m_rcRightCard.right - m_rcRightCard.left) - Dp(36);
	int ry = m_rcRightCard.top;

	MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_RTMP_LABEL), rx, ry + Dp(44), rw, Dp(16), TRUE);
	MoveWindow(m_hEditRtmp, rx, ry + Dp(62), rw, Dp(26), TRUE);

	MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_TYPE_LABEL), rx, ry + Dp(96), rw, Dp(16), TRUE);
	MoveWindow(m_hComboType, rx, ry + Dp(114), rw, Dp(160), TRUE);

	// 本地摄像头/麦克风下拉(与"视频源地址"行占用同一区域, 按源类型切换显示)
	MoveWindow(m_hLblCamera, rx, ry + Dp(144), rw, Dp(16), TRUE);
	MoveWindow(m_hComboCamera, rx, ry + Dp(161), rw, Dp(160), TRUE);
	MoveWindow(m_hLblMic, rx, ry + Dp(190), rw, Dp(16), TRUE);
	MoveWindow(m_hComboMic, rx, ry + Dp(207), rw, Dp(160), TRUE);

	MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_SOURCE_LABEL), rx, ry + Dp(146), rw, Dp(16), TRUE);
	int browseW = Dp(64);
	// 视频源地址输入框与上方 RTMP 地址框、源类型下拉框同宽;
	// "浏览..."按钮内嵌在输入框右端, 以免缩短输入框
	MoveWindow(m_hEditSource, rx, ry + Dp(163), rw, Dp(26), TRUE);
	MoveWindow(m_hBtnBrowse, rx + rw - browseW - Dp(3), ry + Dp(165), browseW, Dp(22), TRUE);
	// "浏览..."按钮内嵌在输入框右端, 保持在输入框之上, 避免被输入框重绘覆盖
	SetWindowPos(m_hBtnBrowse, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	SendMessageW(m_hEditSource, EM_SETMARGINS, EC_RIGHTMARGIN, MAKELPARAM(0, browseW + Dp(6)));

	int half = (rw - Dp(10)) / 2;
	// 传输方式(TCP/UDP)只对"网络串流"拉流生效, 其他源类型隐藏后"推流缓冲"占满整行
	bool network = (SOURCE_TYPE_NETWORK == GetSourceTypeIndex());
	int bufX = network ? (rx + half + Dp(10)) : rx;
	int bufW = network ? (rw - half - Dp(10)) : rw;
	MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_TRANSPORT_LABEL), rx, ry + Dp(236), half, Dp(16), TRUE);
	MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_BUFFER_LABEL), bufX, ry + Dp(236), bufW, Dp(16), TRUE);
	MoveWindow(m_hComboTransport, rx, ry + Dp(253), half, Dp(120), TRUE);
	MoveWindow(m_hEditBuffer, bufX, ry + Dp(255), network ? Dp(90) : bufW, Dp(24), TRUE);

	m_infoDividerY1 = ry + Dp(284);
	m_infoTitleY = ry + Dp(290);

	int rowsY = ry + Dp(312);
	for (int i = 0; i < STAT_ROW_COUNT; i++)
	{
		MoveWindow(m_hStatCap[i], rx, rowsY + i * Dp(19), Dp(78), Dp(18), TRUE);
		MoveWindow(m_hStatVal[i], rx + Dp(84), rowsY + i * Dp(19), rw - Dp(84), Dp(18), TRUE);
	}

	m_infoDividerY2 = ry + Dp(448);
	MoveWindow(m_hBtnPreview, rx, ry + Dp(458), rw, Dp(34), TRUE);
	MoveWindow(m_hBtnPush, rx, ry + Dp(498), rw, Dp(38), TRUE);

	// 日志区域
	MoveWindow(m_hLog, m_rcLogCard.left + Dp(12), m_rcLogCard.top + Dp(34),
		(m_rcLogCard.right - m_rcLogCard.left) - Dp(24), (m_rcLogCard.bottom - m_rcLogCard.top) - Dp(46), TRUE);
	MoveWindow(m_hBtnClearLog, m_rcLogCard.right - Dp(12) - Dp(64), m_rcLogCard.top + Dp(8), Dp(64), Dp(22), TRUE);
	MoveWindow(m_hBtnAbout, m_rcLogCard.right - Dp(12) - Dp(64) - Dp(6) - Dp(72), m_rcLogCard.top + Dp(8), Dp(72), Dp(22), TRUE);
}

void CEasyRTMPDemoWnd::DrawCard(HDC dc, const RECT& rc, const wchar_t* title)
{
	HBRUSH br = CreateSolidBrush(COLOR_CARD);
	HPEN pen = CreatePen(PS_SOLID, 1, COLOR_CARD_BORDER);
	HGDIOBJ oldBr = SelectObject(dc, br);
	HGDIOBJ oldPen = SelectObject(dc, pen);
	RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, Dp(10), Dp(10));
	SelectObject(dc, oldBr);
	SelectObject(dc, oldPen);
	DeleteObject(br);
	DeleteObject(pen);

	HGDIOBJ oldFont = SelectObject(dc, m_hFontTitle);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, COLOR_TEXT);
	RECT rt = { rc.left + Dp(16), rc.top + Dp(8), rc.right - Dp(16), rc.top + Dp(34) };
	DrawTextW(dc, title, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, oldFont);
}

void CEasyRTMPDemoWnd::PaintMain(HDC dc)
{
	RECT rcClient;
	GetClientRect(m_hwnd, &rcClient);
	FillRect(dc, &rcClient, m_hbrBg);

	DrawCard(dc, m_rcPreviewCard, L"视频预览");
	DrawCard(dc, m_rcRightCard, L"推流设置");
	DrawCard(dc, m_rcLogCard, L"运行日志");

	// 右侧面板分隔线与"推流信息"标题
	HGDIOBJ oldFont = SelectObject(dc, m_hFontBold);
	int rx = m_rcRightCard.left + Dp(18);
	int rw = (m_rcRightCard.right - m_rcRightCard.left) - Dp(36);
	HPEN pen = CreatePen(PS_SOLID, 1, RGB(232, 235, 241));
	HGDIOBJ oldPen = SelectObject(dc, pen);
	MoveToEx(dc, rx, m_infoDividerY1, NULL);
	LineTo(dc, rx + rw, m_infoDividerY1);
	MoveToEx(dc, rx, m_infoDividerY2, NULL);
	LineTo(dc, rx + rw, m_infoDividerY2);
	SelectObject(dc, oldPen);
	DeleteObject(pen);

	SelectObject(dc, m_hFontBold);
	SetTextColor(dc, COLOR_TEXT);
	RECT rtInfo = { rx, m_infoTitleY, rx + rw, m_infoTitleY + Dp(20) };
	DrawTextW(dc, L"推流信息", -1, &rtInfo, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, oldFont);
}

void CEasyRTMPDemoWnd::DrawOwnerButton(const DRAWITEMSTRUCT* dis)
{
	if (NULL == dis)
	{
		return;
	}
	int id = (int)dis->CtlID;
	bool disabled = (dis->itemState & ODS_DISABLED) != 0;
	bool pressed = (dis->itemState & ODS_SELECTED) != 0;

	COLORREF fill = COLOR_GREEN;
	COLORREF textColor = RGB(255, 255, 255);
	COLORREF borderColor = COLOR_GREEN;
	HFONT font = m_hFontBtn;

	if (id == IDC_BUTTON_PREVIEW)
	{
		fill = m_previewBtnColor;
		borderColor = fill;
	}
	else if (id == IDC_BUTTON_PUSH)
	{
		fill = m_pushBtnColor;
		borderColor = fill;
	}
	else
	{
		// 次要按钮: 白底描边
		fill = COLOR_CARD;
		textColor = RGB(72, 78, 90);
		borderColor = RGB(203, 208, 218);
		font = m_hFontUI;
	}

	if (disabled)
	{
		if (id == IDC_BUTTON_PREVIEW || id == IDC_BUTTON_PUSH)
		{
			fill = COLOR_BTN_DISABLED;
			borderColor = fill;
			textColor = RGB(248, 249, 250);
		}
		else
		{
			fill = RGB(246, 247, 250);
			borderColor = RGB(226, 230, 237);
			textColor = RGB(176, 181, 190);
		}
	}
	else if (pressed)
	{
		if (id == IDC_BUTTON_PREVIEW || id == IDC_BUTTON_PUSH)
		{
			fill = DarkenColor(fill, 0.88);
			borderColor = fill;
		}
		else
		{
			fill = RGB(236, 239, 244);
		}
	}

	HDC dc = dis->hDC;
	RECT rc = dis->rcItem;
	FillRect(dc, &rc, m_hbrCard);

	int radius = (id == IDC_BUTTON_BROWSE || id == IDC_BUTTON_CLEAR_LOG) ? Dp(6) : Dp(8);
	HBRUSH br = CreateSolidBrush(fill);
	HPEN pen = CreatePen(PS_SOLID, 1, borderColor);
	HGDIOBJ oldBr = SelectObject(dc, br);
	HGDIOBJ oldPen = SelectObject(dc, pen);
	RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
	SelectObject(dc, oldBr);
	SelectObject(dc, oldPen);
	DeleteObject(br);
	DeleteObject(pen);

	wchar_t text[128] = { 0 };
	GetWindowTextW(dis->hwndItem, text, (int)(sizeof(text) / sizeof(text[0])));
	HGDIOBJ oldFont = SelectObject(dc, font);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, textColor);
	RECT rt = rc;
	DrawTextW(dc, text, -1, &rt, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, oldFont);
}

// ============================================================================
// 控件状态与统计信息
// ============================================================================

void CEasyRTMPDemoWnd::ApplyPlaceholders()
{
	int typeIndex = (int)SendMessageW(m_hComboType, CB_GETCURSEL, 0, 0);
	const wchar_t* cue = L"例如: rtsp://admin:admin@192.168.1.100/ch1";
	if (SOURCE_TYPE_LOCAL_FILE == typeIndex)
	{
		cue = L"请选择或输入本地视频文件路径";
	}
	SendMessageW(m_hEditSource, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
	SendMessageW(m_hEditRtmp, EM_SETCUEBANNER, TRUE, (LPARAM)L"例如: rtmp://127.0.0.1:1935/live/test");
}

int CEasyRTMPDemoWnd::GetSourceTypeIndex() const
{
	if (NULL == m_hComboType)
	{
		return SOURCE_TYPE_LOCAL_FILE;
	}
	int typeIndex = (int)SendMessageW(m_hComboType, CB_GETCURSEL, 0, 0);
	if (typeIndex < SOURCE_TYPE_NETWORK || typeIndex > SOURCE_TYPE_LOCAL_DEVICE)
	{
		typeIndex = SOURCE_TYPE_LOCAL_FILE;
	}
	return typeIndex;
}

bool CEasyRTMPDemoWnd::IsLocalDeviceType() const
{
	return SOURCE_TYPE_LOCAL_DEVICE == GetSourceTypeIndex();
}

void CEasyRTMPDemoWnd::UpdateSourceTypeUi()
{
	int typeIndex = GetSourceTypeIndex();
	bool localDevice = (SOURCE_TYPE_LOCAL_DEVICE == typeIndex);
	bool localFile = (SOURCE_TYPE_LOCAL_FILE == typeIndex);

	// 网络串流 / 本地摄像头麦克风: 隐藏"视频源地址"输入框与"浏览..."按钮
	int showSource = localDevice ? SW_HIDE : SW_SHOW;
	ShowWindow(GetDlgItem(m_hwnd, IDC_STATIC_SOURCE_LABEL), showSource);
	ShowWindow(m_hEditSource, showSource);
	ShowWindow(m_hBtnBrowse, localFile ? SW_SHOW : SW_HIDE);
	// "浏览..."按钮与输入框右端重叠, 必须置于输入框之上:
	// 否则输入框获得焦点重绘(如显示焦点下划线)时会盖住按钮, 导致按钮"消失"
	if (localFile)
	{
		SetWindowPos(m_hBtnBrowse, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}
	// 内嵌"浏览..."按钮时输入框右侧留空; 按钮隐藏后取消留白
	SendMessageW(m_hEditSource, EM_SETMARGINS, EC_RIGHTMARGIN,
		MAKELPARAM(0, localFile ? Dp(70) : 0));

	// 本地摄像头/麦克风: 显示摄像头与麦克风下拉
	int showDevice = localDevice ? SW_SHOW : SW_HIDE;
	ShowWindow(m_hLblCamera, showDevice);
	ShowWindow(m_hComboCamera, showDevice);
	ShowWindow(m_hLblMic, showDevice);
	ShowWindow(m_hComboMic, showDevice);

	// 传输方式(TCP/UDP)只对"网络串流"拉流生效(指定 RTSP/RTP 走 TCP 还是 UDP),
	// 推流固定走 RTMP/TCP; 本地文件/本地摄像头时隐藏该选项, 并让"推流缓冲"占满整行
	bool network = (SOURCE_TYPE_NETWORK == typeIndex);
	ShowWindow(GetDlgItem(m_hwnd, IDC_STATIC_TRANSPORT_LABEL), network ? SW_SHOW : SW_HIDE);
	ShowWindow(m_hComboTransport, network ? SW_SHOW : SW_HIDE);
	if (m_rcRightCard.right > m_rcRightCard.left)
	{
		int rx = m_rcRightCard.left + Dp(18);
		int rw = (m_rcRightCard.right - m_rcRightCard.left) - Dp(36);
		int ry = m_rcRightCard.top;
		int half = (rw - Dp(10)) / 2;
		int bufX = network ? (rx + half + Dp(10)) : rx;
		int bufW = network ? (rw - half - Dp(10)) : rw;
		MoveWindow(GetDlgItem(m_hwnd, IDC_STATIC_BUFFER_LABEL), bufX, ry + Dp(236), bufW, Dp(16), TRUE);
		MoveWindow(m_hEditBuffer, bufX, ry + Dp(255), network ? Dp(90) : bufW, Dp(24), TRUE);
	}
}

void CEasyRTMPDemoWnd::UpdateControlStates()
{
	bool previewing = m_previewing;
	bool pushing = m_pushing;
	bool busy = m_previewBusy;
	bool sourceLocked = previewing || busy || pushing;
	int typeIndex = GetSourceTypeIndex();
	bool localDevice = (SOURCE_TYPE_LOCAL_DEVICE == typeIndex);
	bool localFile = (SOURCE_TYPE_LOCAL_FILE == typeIndex);

	EnableWindow(m_hComboType, !sourceLocked);
	EnableWindow(m_hEditSource, !sourceLocked);
	// "浏览..."按钮仅在视频源类型为本地视频文件时显示并可用
	EnableWindow(m_hBtnBrowse, localFile && !sourceLocked);
	EnableWindow(m_hComboCamera, localDevice && !sourceLocked);
	EnableWindow(m_hComboMic, localDevice && !sourceLocked);
	EnableWindow(m_hComboTransport, (SOURCE_TYPE_NETWORK == typeIndex) && !sourceLocked);
	EnableWindow(m_hEditRtmp, !pushing && !busy);
	EnableWindow(m_hEditBuffer, !pushing && !busy);
	UpdateSourceTypeUi();

	// 预览按钮
	EnableWindow(m_hBtnPreview, !busy && !pushing);
	if (busy)
	{
		SetWindowTextW(m_hBtnPreview, m_previewBusyClosing ? L"关闭中..." : L"开启中...");
		m_previewBtnColor = m_previewBusyClosing ? COLOR_RED : COLOR_GREEN;
	}
	else if (previewing)
	{
		SetWindowTextW(m_hBtnPreview, L"关闭预览");
		m_previewBtnColor = COLOR_RED;
	}
	else
	{
		SetWindowTextW(m_hBtnPreview, L"开启预览");
		m_previewBtnColor = COLOR_GREEN;
	}

	// 推流按钮
	EnableWindow(m_hBtnPush, !busy);
	if (pushing)
	{
		SetWindowTextW(m_hBtnPush, L"停止推流");
		m_pushBtnColor = COLOR_RED;
	}
	else
	{
		SetWindowTextW(m_hBtnPush, L"开始推流");
		m_pushBtnColor = COLOR_GREEN;
	}

	if (NULL != m_hBtnPreview)	InvalidateRect(m_hBtnPreview, NULL, FALSE);
	if (NULL != m_hBtnPush)		InvalidateRect(m_hBtnPush, NULL, FALSE);
	if (NULL != m_hBtnBrowse)	InvalidateRect(m_hBtnBrowse, NULL, FALSE);
	if (NULL != m_hBtnClearLog)	InvalidateRect(m_hBtnClearLog, NULL, FALSE);
	if (NULL != m_hBtnAbout)	InvalidateRect(m_hBtnAbout, NULL, FALSE);
}

void CEasyRTMPDemoWnd::SetStatusUi(PushUiState state, const wchar_t* text, COLORREF color)
{
	m_pushUiState = state;
	m_statusColor = color;
	if (NULL != m_hStatVal[STAT_ROW_STATUS])
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_STATUS], text);
		InvalidateRect(m_hStatVal[STAT_ROW_STATUS], NULL, TRUE);
	}
}

void CEasyRTMPDemoWnd::ResetStats()
{
	m_pushedBytes = 0;
	m_pushedVideoFrames = 0;
	m_pushedAudioFrames = 0;
	m_lastStatBytes = 0;
	m_lastVideoFrames = 0;
	m_lastAudioFrames = 0;
	m_statKbps = 0.0;
	m_lastStatTick = GetTickCount64();
}

void CEasyRTMPDemoWnd::UpdateStatsUi()
{
	wchar_t buf[128] = { 0 };

	unsigned int codec = 0;
	int width = 0;
	int height = 0;
	EnterCriticalSection(&m_mediaCs);
	codec = m_uiVideoCodec;
	width = m_uiWidth;
	height = m_uiHeight;
	LeaveCriticalSection(&m_mediaCs);

	// 视频编码
	if (m_previewing && codec != 0)
	{
		const wchar_t* name = L"--";
		switch (codec)
		{
		case EASY_SDK_VIDEO_CODEC_H264:		name = L"H.264"; break;
		case EASY_SDK_VIDEO_CODEC_H265:		name = L"H.265"; break;
		case EASY_SDK_VIDEO_CODEC_MJPEG:	name = L"MJPEG"; break;
		case EASY_SDK_VIDEO_CODEC_MPEG4:	name = L"MPEG-4"; break;
		case 0x0E:							name = L"RAW"; break;
		default: break;
		}
		SetWindowTextW(m_hStatVal[STAT_ROW_CODEC], name);
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_CODEC], L"--");
	}

	// 分辨率
	if (m_previewing && width > 0 && height > 0)
	{
		swprintf(buf, 128, L"%d x %d", width, height);
		SetWindowTextW(m_hStatVal[STAT_ROW_RESOLUTION], buf);
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_RESOLUTION], L"--");
	}

	// 帧率
	if (m_previewing && m_statFps > 0.05)
	{
		swprintf(buf, 128, L"%.1f fps", m_statFps);
		SetWindowTextW(m_hStatVal[STAT_ROW_FPS], buf);
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_FPS], L"--");
	}

	// 码率
	if (m_pushing)
	{
		swprintf(buf, 128, L"%.0f kbps", m_statKbps);
		SetWindowTextW(m_hStatVal[STAT_ROW_BITRATE], buf);
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_BITRATE], L"0 kbps");
	}

	// 推流时长
	if (m_pushing)
	{
		ULONGLONG elapsed = GetTickCount64() - m_pushStartTick;
		unsigned long long totalSec = elapsed / 1000;
		unsigned long long hh = totalSec / 3600;
		unsigned long long mm = (totalSec % 3600) / 60;
		unsigned long long ss = totalSec % 60;
		swprintf(buf, 128, L"%02llu:%02llu:%02llu", hh, mm, ss);
		SetWindowTextW(m_hStatVal[STAT_ROW_DURATION], buf);
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_DURATION], L"00:00:00");
	}

	// 发送缓冲
	if (m_pushing)
	{
		int used = 0;
		int total = 0;
		EnterCriticalSection(&m_pushCs);
		if (NULL != m_pusher)
		{
			EasyRTMP_GetBufInfo(m_pusher, &used, &total);
		}
		LeaveCriticalSection(&m_pushCs);
		if (total > 65536)
		{
			used /= 1024;
			total /= 1024;
		}
		if (total > 0)
		{
			swprintf(buf, 128, L"%d / %d KB", used, total);
			SetWindowTextW(m_hStatVal[STAT_ROW_BUFFER], buf);
		}
		else
		{
			SetWindowTextW(m_hStatVal[STAT_ROW_BUFFER], L"--");
		}
	}
	else
	{
		SetWindowTextW(m_hStatVal[STAT_ROW_BUFFER], L"--");
	}
}

// ============================================================================
// 日志
// ============================================================================

void CEasyRTMPDemoWnd::OutputLog(const wchar_t* fmt, ...)
{
	if (NULL == fmt)
	{
		return;
	}
	wchar_t msg[2048] = { 0 };
	va_list args;
	va_start(args, fmt);
	vswprintf(msg, 2048, fmt, args);
	va_end(args);
	msg[2047] = L'\0';

	SYSTEMTIME st;
	GetLocalTime(&st);
	wchar_t line[2300] = { 0 };
	// 注意: 宽字符格式化统一使用 %ls, 避免不同 C 运行库对 %s 的宽窄语义差异
	swprintf(line, 2300, L"[%02d:%02d:%02d.%03d] ",
		(int)st.wHour, (int)st.wMinute, (int)st.wSecond, (int)st.wMilliseconds);
	wcscat(line, msg);
	wcscat(line, L"\r\n");

	// 同步写入日志文件(exe 同目录 EasyRTMP_Demo.log), 便于排查问题
	// 注意: 用 Win32 API 直接写 UTF-8 字节, 避免 CRT 宽字符流的编码差异
	{
		wchar_t logPath[MAX_PATH] = { 0 };
		if (GetModuleFileNameW(NULL, logPath, MAX_PATH) > 0)
		{
			wchar_t* pSlash = wcsrchr(logPath, L'\\');
			if (NULL != pSlash)
			{
				*(pSlash + 1) = L'\0';
			}
			wcscat(logPath, L"EasyRTMP_Demo_app.log");

			int nBytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
			if (nBytes > 1)
			{
				std::vector<char> utf8((size_t)nBytes);
				WideCharToMultiByte(CP_UTF8, 0, line, -1, &utf8[0], nBytes, NULL, NULL);

				HANDLE hFile = CreateFileW(logPath, FILE_APPEND_DATA,
					FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
					FILE_ATTRIBUTE_NORMAL, NULL);
				if (INVALID_HANDLE_VALUE != hFile)
				{
					DWORD written = 0;
					WriteFile(hFile, &utf8[0], (DWORD)(nBytes - 1), &written, NULL);
					CloseHandle(hFile);
				}
			}
		}
	}

	EnterCriticalSection(&m_logCs);
	m_logQueue.push_back(line);
	LeaveCriticalSection(&m_logCs);

	if (0 == InterlockedExchange(&m_logPostPending, 1))
	{
		if (NULL == m_hwnd || !PostMessageW(m_hwnd, WM_APP_LOG, 0, 0))
		{
			InterlockedExchange(&m_logPostPending, 0);
		}
	}
}

void CEasyRTMPDemoWnd::FlushLogs()
{
	InterlockedExchange(&m_logPostPending, 0);

	std::deque<std::wstring> lines;
	EnterCriticalSection(&m_logCs);
	lines.swap(m_logQueue);
	LeaveCriticalSection(&m_logCs);

	if (lines.empty() || NULL == m_hLog)
	{
		return;
	}

	std::wstring text;
	for (std::deque<std::wstring>::iterator it = lines.begin(); it != lines.end(); ++it)
	{
		text += *it;
	}
	if ((int)text.size() > LOG_MAX_CHARS)
	{
		text = text.substr(text.size() - LOG_MAX_CHARS);
	}

	SendMessageW(m_hLog, EM_SETREADONLY, FALSE, 0);

	int curLen = GetWindowTextLengthW(m_hLog);
	int removeChars = curLen + (int)text.size() - LOG_MAX_CHARS;
	if (removeChars > 0 && curLen > 0)
	{
		if (removeChars > curLen)
		{
			removeChars = curLen;
		}
		SendMessageW(m_hLog, EM_SETSEL, 0, removeChars);
		SendMessageW(m_hLog, EM_REPLACESEL, FALSE, (LPARAM)L"");
	}

	int len = GetWindowTextLengthW(m_hLog);
	SendMessageW(m_hLog, EM_SETSEL, len, len);
	SendMessageW(m_hLog, EM_REPLACESEL, FALSE, (LPARAM)text.c_str());
	SendMessageW(m_hLog, EM_SETREADONLY, TRUE, 0);
	SendMessageW(m_hLog, EM_SETSEL, len + (int)text.size(), len + (int)text.size());
	SendMessageW(m_hLog, EM_SCROLLCARET, 0, 0);
}

void CEasyRTMPDemoWnd::OnClearLog()
{
	if (NULL != m_hLog)
	{
		SetWindowTextW(m_hLog, L"");
	}
	EnterCriticalSection(&m_logCs);
	m_logQueue.clear();
	LeaveCriticalSection(&m_logCs);
}

// ============================================================================
// 配置
// ============================================================================

std::wstring CEasyRTMPDemoWnd::GetExeDir() const
{
	wchar_t path[MAX_PATH] = { 0 };
	DWORD len = GetModuleFileNameW(NULL, path, MAX_PATH);
	if (len == 0 || len >= MAX_PATH)
	{
		return std::wstring();
	}
	wchar_t* p = wcsrchr(path, L'\\');
	if (NULL != p)
	{
		*(p + 1) = L'\0';
	}
	return std::wstring(path);
}

std::wstring CEasyRTMPDemoWnd::GetConfigPath() const
{
	return GetExeDir() + L"EasyRTMP_Demo.ini";
}

void CEasyRTMPDemoWnd::LoadConfig()
{
	m_iniPath = GetConfigPath();
	m_defaultSourcePath = GetExeDir() + L"EasyDarwin.mp4";

	wchar_t buf[2048] = { 0 };
	GetPrivateProfileStringW(L"Settings", L"RtmpUrl", L"rtmp://127.0.0.1:1935/live/test", buf, 2048, m_iniPath.c_str());
	SetWindowTextW(m_hEditRtmp, buf);

	int type = (int)GetPrivateProfileIntW(L"Settings", L"SourceType", SOURCE_TYPE_LOCAL_FILE, m_iniPath.c_str());
	if (type < SOURCE_TYPE_NETWORK || type > SOURCE_TYPE_LOCAL_DEVICE) type = SOURCE_TYPE_LOCAL_FILE;
	SendMessageW(m_hComboType, CB_SETCURSEL, type, 0);

	buf[0] = L'\0';
	GetPrivateProfileStringW(L"Settings", L"SourceUrl", m_defaultSourcePath.c_str(), buf, 2048, m_iniPath.c_str());
	SetWindowTextW(m_hEditSource, buf);

	int transport = (int)GetPrivateProfileIntW(L"Settings", L"Transport", 0, m_iniPath.c_str());
	if (transport < 0 || transport > 1) transport = 0;
	SendMessageW(m_hComboTransport, CB_SETCURSEL, transport, 0);

	int bufferKB = (int)GetPrivateProfileIntW(L"Settings", L"BufferKB", 1024, m_iniPath.c_str());
	if (bufferKB < 16) bufferKB = 16;
	if (bufferKB > 16384) bufferKB = 16384;
	swprintf(buf, 2048, L"%d", bufferKB);
	SetWindowTextW(m_hEditBuffer, buf);

	// 上次选择的本地摄像头 / 麦克风(设备列表中仍存在时恢复选中)
	m_savedCameraName.clear();
	m_savedMicName.clear();
	wchar_t devBuf[512] = { 0 };
	GetPrivateProfileStringW(L"Settings", L"CameraName", L"", devBuf, 512, m_iniPath.c_str());
	m_savedCameraName = devBuf;
	devBuf[0] = L'\0';
	GetPrivateProfileStringW(L"Settings", L"MicName", L"", devBuf, 512, m_iniPath.c_str());
	m_savedMicName = devBuf;
	RefreshLocalDevices(true);

	ApplyPlaceholders();
}

void CEasyRTMPDemoWnd::SaveConfig()
{
	if (m_iniPath.empty() || NULL == m_hEditRtmp)
	{
		return;
	}
	wchar_t buf[2048] = { 0 };

	GetWindowTextW(m_hEditRtmp, buf, 2048);
	WritePrivateProfileStringW(L"Settings", L"RtmpUrl", buf, m_iniPath.c_str());

	int type = GetSourceTypeIndex();
	swprintf(buf, 2048, L"%d", type);
	WritePrivateProfileStringW(L"Settings", L"SourceType", buf, m_iniPath.c_str());

	GetWindowTextW(m_hEditSource, buf, 2048);
	WritePrivateProfileStringW(L"Settings", L"SourceUrl", buf, m_iniPath.c_str());

	int transport = (int)SendMessageW(m_hComboTransport, CB_GETCURSEL, 0, 0);
	WritePrivateProfileStringW(L"Settings", L"Transport", (1 == transport) ? L"1" : L"0", m_iniPath.c_str());

	GetWindowTextW(m_hEditBuffer, buf, 2048);
	WritePrivateProfileStringW(L"Settings", L"BufferKB", buf[0] ? buf : L"1024", m_iniPath.c_str());

	// 保存本地摄像头 / 麦克风选择(记住设备名称, 插拔设备后索引可能变化)
	int camSel = (int)SendMessageW(m_hComboCamera, CB_GETCURSEL, 0, 0);
	if (camSel >= 0 && camSel < (int)m_videoDevices.size())
	{
		WritePrivateProfileStringW(L"Settings", L"CameraName", m_videoDevices[(size_t)camSel].c_str(), m_iniPath.c_str());
	}
	int micSel = (int)SendMessageW(m_hComboMic, CB_GETCURSEL, 0, 0);
	if (micSel >= 0 && micSel < (int)m_audioDevices.size())
	{
		WritePrivateProfileStringW(L"Settings", L"MicName", m_audioDevices[(size_t)micSel].c_str(), m_iniPath.c_str());
	}
}

// ============================================================================
// 按钮事件
// ============================================================================

void CEasyRTMPDemoWnd::OnPreviewButton()
{
	if (m_previewBusy)
	{
		return;
	}
	StartPreviewOperation(!m_previewing);
}

void CEasyRTMPDemoWnd::OnPushButton()
{
	if (m_previewBusy)
	{
		return;
	}

	if (!m_pushing)
	{
		if (!m_previewing)
		{
			MessageBoxW(m_hwnd, L"请先开启预览，再开始推流！", APP_NAME, MB_OK | MB_ICONINFORMATION);
			return;
		}

		std::wstring url = TrimText(GetControlText(m_hEditRtmp));
		if (url.empty() ||
			(_wcsnicmp(url.c_str(), L"rtmp://", 7) != 0 && _wcsnicmp(url.c_str(), L"rtmps://", 8) != 0))
		{
			MessageBoxW(m_hwnd, L"请输入有效的 RTMP 推流地址，例如 rtmp://127.0.0.1:1935/live/test", APP_NAME, MB_OK | MB_ICONINFORMATION);
			SetFocus(m_hEditRtmp);
			return;
		}

		std::wstring bufText = TrimText(GetControlText(m_hEditBuffer));
		int bufferKB = _wtoi(bufText.c_str());
		if (bufferKB < 16 || bufferKB > 16384)
		{
			MessageBoxW(m_hwnd, L"推流缓冲大小请输入 16 ~ 16384 之间的整数（单位 KB）！", APP_NAME, MB_OK | MB_ICONINFORMATION);
			SetFocus(m_hEditBuffer);
			return;
		}

		std::string urlUtf8;
		int utf8Len = WideCharToMultiByte(CP_UTF8, 0, url.c_str(), (int)url.size(), NULL, 0, NULL, NULL);
		if (utf8Len > 0)
		{
			urlUtf8.resize((size_t)utf8Len);
			WideCharToMultiByte(CP_UTF8, 0, url.c_str(), (int)url.size(), &urlUtf8[0], utf8Len, NULL, NULL);
		}

		EnterCriticalSection(&m_pushCs);
		m_activeRtmpUrlUtf8 = urlUtf8;
		m_bufferKSize = bufferKB;
		m_pushedBytes = 0;
		m_pushedVideoFrames = 0;
		m_pushedAudioFrames = 0;
		m_sendFailCount = 0;
		InterlockedExchange(&m_pushConnected, 0);
		InterlockedExchange(&m_pushDesired, 1);
		LeaveCriticalSection(&m_pushCs);

		// 重置推流时间轴: 下一次开始推流时重新建立基准
		EnterCriticalSection(&m_tsCs);
		m_pushTsBase = 0;
		m_srcPtsBase = 0;
		m_srcPtsBaseValid = 0;
		m_audioTsOffset = 0;
		LeaveCriticalSection(&m_tsCs);

		m_pushing = true;
		m_pushStartTick = GetTickCount64();
		m_pushConnectTick = 0;
		m_stateChangeTick = m_pushStartTick;
		m_lastStatTick = m_pushStartTick;
		m_lastStatBytes = 0;
		m_lastVideoFrames = InterlockedCompareExchange(&m_recvVideoFrames, 0, 0);
		m_lastAudioFrames = InterlockedCompareExchange(&m_recvAudioFrames, 0, 0);
		m_statKbps = 0.0;

		SetStatusUi(PUSH_UI_CONNECTING, L"连接中...", COLOR_ORANGE);
		OutputLog(L"开始推流: %ls", url.c_str());

		UpdateControlStates();
		UpdateStatsUi();
	}
	else
	{
		StopPushInternal(true, NULL);
	}
}

void CEasyRTMPDemoWnd::RefreshLocalDevices(bool restoreSelection)
{
	if (NULL == m_hComboCamera || NULL == m_hComboMic)
	{
		return;
	}

	// 枚举前记录当前选择
	std::wstring wantCamera;
	std::wstring wantMic;
	if (restoreSelection)
	{
		wantCamera = m_savedCameraName;
		wantMic = m_savedMicName;
	}
	else
	{
		int sel = (int)SendMessageW(m_hComboCamera, CB_GETCURSEL, 0, 0);
		if (sel >= 0 && sel < (int)m_videoDevices.size())
		{
			wantCamera = m_videoDevices[(size_t)sel];
		}
		sel = (int)SendMessageW(m_hComboMic, CB_GETCURSEL, 0, 0);
		if (sel >= 0 && sel < (int)m_audioDevices.size())
		{
			wantMic = m_audioDevices[(size_t)sel];
		}
	}

	EnumLocalVideoDevices(m_videoDevices);
	EnumLocalAudioDevices(m_audioDevices);

	SendMessageW(m_hComboCamera, CB_RESETCONTENT, 0, 0);
	for (size_t i = 0; i < m_videoDevices.size(); i++)
	{
		SendMessageW(m_hComboCamera, CB_ADDSTRING, 0, (LPARAM)m_videoDevices[i].c_str());
	}
	if (m_videoDevices.empty())
	{
		SendMessageW(m_hComboCamera, CB_ADDSTRING, 0, (LPARAM)L"(未检测到摄像头)");
		SendMessageW(m_hComboCamera, CB_SETCURSEL, 0, 0);
		EnableWindow(m_hComboCamera, FALSE);
	}
	else
	{
		int idx = FindDeviceIndex(m_videoDevices, wantCamera);
		if (idx < 0)
		{
			idx = 0;
		}
		SendMessageW(m_hComboCamera, CB_SETCURSEL, idx, 0);
	}

	SendMessageW(m_hComboMic, CB_RESETCONTENT, 0, 0);
	for (size_t i = 0; i < m_audioDevices.size(); i++)
	{
		SendMessageW(m_hComboMic, CB_ADDSTRING, 0, (LPARAM)m_audioDevices[i].c_str());
	}
	if (m_audioDevices.empty())
	{
		SendMessageW(m_hComboMic, CB_ADDSTRING, 0, (LPARAM)L"(未检测到麦克风)");
		SendMessageW(m_hComboMic, CB_SETCURSEL, 0, 0);
		EnableWindow(m_hComboMic, FALSE);
	}
	else
	{
		int idx = FindDeviceIndex(m_audioDevices, wantMic);
		if (idx < 0)
		{
			idx = 0;
		}
		SendMessageW(m_hComboMic, CB_SETCURSEL, idx, 0);
	}
}

void CEasyRTMPDemoWnd::OnSourceTypeChanged()
{
	int typeIndex = GetSourceTypeIndex();
	std::wstring cur = TrimText(GetControlText(m_hEditSource));
	if (SOURCE_TYPE_NETWORK == typeIndex)
	{
		// 切换到网络串流: 清除本地文件路径
		if (!cur.empty() && cur.find(L"://") == std::wstring::npos)
		{
			SetWindowTextW(m_hEditSource, L"");
		}
	}
	else if (SOURCE_TYPE_LOCAL_FILE == typeIndex)
	{
		// 切换到本地文件: 清除网络地址
		if (cur.find(L"://") != std::wstring::npos)
		{
			SetWindowTextW(m_hEditSource, L"");
		}
	}
	else if (SOURCE_TYPE_LOCAL_DEVICE == typeIndex)
	{
		// 切换到本地摄像头/麦克风: 重新枚举设备
		RefreshLocalDevices(false);
	}
	ApplyPlaceholders();
	UpdateControlStates();
}

void CEasyRTMPDemoWnd::OnDeviceChanged()
{
	// 选择本地设备时记录设备名称, 便于保存配置
	int camSel = (int)SendMessageW(m_hComboCamera, CB_GETCURSEL, 0, 0);
	if (camSel >= 0 && camSel < (int)m_videoDevices.size())
	{
		m_savedCameraName = m_videoDevices[(size_t)camSel];
	}
	int micSel = (int)SendMessageW(m_hComboMic, CB_GETCURSEL, 0, 0);
	if (micSel >= 0 && micSel < (int)m_audioDevices.size())
	{
		m_savedMicName = m_audioDevices[(size_t)micSel];
	}
}

void CEasyRTMPDemoWnd::OnAboutButton()
{
	DialogBoxParamW(m_hInst, MAKEINTRESOURCEW(IDD_ABOUTBOX), m_hwnd, AboutDlgProc, 0);
}

INT_PTR CALLBACK CEasyRTMPDemoWnd::AboutDlgProc(HWND hDlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
	UNREFERENCED_PARAMETER(lParam);
	switch (msg)
	{
	case WM_INITDIALOG:
	{
		// 居中显示
		RECT rcDlg, rcOwner;
		GetWindowRect(hDlg, &rcDlg);
		HWND hOwner = GetWindow(hDlg, GW_OWNER);
		if (NULL != hOwner)
		{
			GetWindowRect(hOwner, &rcOwner);
			int x = rcOwner.left + ((rcOwner.right - rcOwner.left) - (rcDlg.right - rcDlg.left)) / 2;
			int y = rcOwner.top + ((rcOwner.bottom - rcOwner.top) - (rcDlg.bottom - rcDlg.top)) / 2;
			SetWindowPos(hDlg, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
		}
		// 加粗标题
		HWND hTitle = GetDlgItem(hDlg, IDC_ABOUT_TITLE);
		if (NULL != hTitle)
		{
			HFONT hFont = (HFONT)SendMessageW(hTitle, WM_GETFONT, 0, 0);
			LOGFONTW lf;
			if (NULL != hFont && GetObjectW(hFont, sizeof(lf), &lf))
			{
				lf.lfHeight = lf.lfHeight * 3 / 2;
				lf.lfWeight = FW_BOLD;
				HFONT hBig = CreateFontIndirectW(&lf);
				if (NULL != hBig)
				{
					SendMessageW(hTitle, WM_SETFONT, (WPARAM)hBig, TRUE);
				}
			}
		}
		return TRUE;
	}
	case WM_COMMAND:
		if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
		{
			EndDialog(hDlg, LOWORD(wParam));
			return TRUE;
		}
		break;
	case WM_CLOSE:
		EndDialog(hDlg, IDCANCEL);
		return TRUE;
	default:
		break;
	}
	return FALSE;
}

void CEasyRTMPDemoWnd::BrowseSourceFile()
{
	if (m_previewing || m_previewBusy || m_pushing)
	{
		return;
	}
	wchar_t filePath[2048] = { 0 };
	std::wstring cur = TrimText(GetControlText(m_hEditSource));
	if (!cur.empty() && cur.find(L"://") == std::wstring::npos)
	{
		wcsncpy(filePath, cur.c_str(), 2047);
	}
	else
	{
		wcsncpy(filePath, m_defaultSourcePath.c_str(), 2047);
	}

	OPENFILENAMEW ofn;
	memset(&ofn, 0, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = m_hwnd;
	ofn.lpstrFilter = L"视频文件 (*.mp4;*.flv;*.ts;*.mkv;*.avi;*.mov;*.wmv;*.m4v;*.mpg;*.mpeg;*.h264;*.h265;*.264;*.265)\0*.mp4;*.flv;*.ts;*.mkv;*.avi;*.mov;*.wmv;*.m4v;*.mpg;*.mpeg;*.h264;*.h265;*.264;*.265\0所有文件 (*.*)\0*.*\0\0";
	ofn.lpstrFile = filePath;
	ofn.nMaxFile = 2048;
	ofn.lpstrTitle = L"选择本地视频文件";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;

	if (GetOpenFileNameW(&ofn))
	{
		SendMessageW(m_hComboType, CB_SETCURSEL, SOURCE_TYPE_LOCAL_FILE, 0);
		SetWindowTextW(m_hEditSource, filePath);
		ApplyPlaceholders();
		UpdateControlStates();
	}
}

// ============================================================================
// 主窗口消息处理
// ============================================================================

LRESULT CEasyRTMPDemoWnd::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_CREATE:
	{
		CreateFonts();
		if (!CreateControls())
		{
			return -1;
		}
		LoadConfig();
		UpdateControlStates();
		Layout();
		UpdateStatsUi();
		SetTimer(m_hwnd, TIMER_STATS, 500, NULL);

		char ver[128] = { 0 };
		EasyRTMP_GetVersion(ver);
		OutputLog(L"%ls 已启动, EasyRTMP 版本: %ls", APP_DISPLAY_NAME, Utf8ToWide(ver).c_str());
		OutputLog(L"操作步骤: 选择视频源(网络串流 / 本地视频文件 / 本地摄像头与麦克风) → 开启预览 → 填写 RTMP 推流地址 → 开始推流");
		return 0;
	}

	case WM_SIZE:
		if (SIZE_MINIMIZED != wParam)
		{
			Layout();
			InvalidateRect(m_hwnd, NULL, TRUE);
		}
		return 0;

	case WM_GETMINMAXINFO:
	{
		MINMAXINFO* mmi = (MINMAXINFO*)lParam;
		RECT rc = { 0, 0, Dp(980), Dp(790) };
		AdjustWindowRectEx(&rc, GetWindowLongW(m_hwnd, GWL_STYLE), FALSE, GetWindowLongW(m_hwnd, GWL_EXSTYLE));
		mmi->ptMinTrackSize.x = rc.right - rc.left;
		mmi->ptMinTrackSize.y = rc.bottom - rc.top;
		return 0;
	}

	case WM_ERASEBKGND:
		return 1;

	case WM_PAINT:
	{
		PAINTSTRUCT ps;
		HDC dc = BeginPaint(m_hwnd, &ps);
		PaintMain(dc);
		EndPaint(m_hwnd, &ps);
		return 0;
	}

	case WM_CTLCOLORSTATIC:
	{
		HDC dc = (HDC)wParam;
		HWND ctl = (HWND)lParam;
		int id = (NULL != ctl) ? GetDlgCtrlID(ctl) : 0;
		SetBkMode(dc, TRANSPARENT);
		if (id == IDC_STATIC_STATUS)
		{
			SetTextColor(dc, m_statusColor);
		}
		else if (id >= IDC_STATIC_STATUS_CAP && id <= IDC_STATIC_BUFFERINFO_CAP)
		{
			SetTextColor(dc, COLOR_TEXT_SUB);
		}
		else
		{
			SetTextColor(dc, COLOR_TEXT);
		}
		return (LRESULT)m_hbrCard;
	}

	case WM_CTLCOLOREDIT:
	case WM_CTLCOLORLISTBOX:
	{
		HDC dc = (HDC)wParam;
		SetBkColor(dc, COLOR_CARD);
		SetTextColor(dc, COLOR_TEXT);
		return (LRESULT)m_hbrCard;
	}

	case WM_CTLCOLORBTN:
		return (LRESULT)m_hbrCard;

	case WM_DRAWITEM:
	{
		const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lParam;
		if (NULL != dis && (dis->CtlID == IDC_BUTTON_PREVIEW || dis->CtlID == IDC_BUTTON_PUSH ||
			dis->CtlID == IDC_BUTTON_BROWSE || dis->CtlID == IDC_BUTTON_CLEAR_LOG || dis->CtlID == IDC_BUTTON_ABOUT))
		{
			DrawOwnerButton(dis);
			return TRUE;
		}
		return FALSE;
	}

	case WM_COMMAND:
	{
		int id = LOWORD(wParam);
		int code = HIWORD(wParam);
		if (id == IDC_BUTTON_PREVIEW && code == BN_CLICKED)
		{
			OnPreviewButton();
		}
		else if (id == IDC_BUTTON_PUSH && code == BN_CLICKED)
		{
			OnPushButton();
		}
		else if (id == IDC_BUTTON_BROWSE && code == BN_CLICKED)
		{
			BrowseSourceFile();
		}
		else if (id == IDC_BUTTON_CLEAR_LOG && code == BN_CLICKED)
		{
			OnClearLog();
		}
		else if (id == IDC_BUTTON_ABOUT && code == BN_CLICKED)
		{
			OnAboutButton();
		}
		else if (id == IDC_COMBO_SOURCE_TYPE && code == CBN_SELCHANGE)
		{
			OnSourceTypeChanged();
		}
		else if ((id == IDC_COMBO_CAMERA || id == IDC_COMBO_MIC) && code == CBN_SELCHANGE)
		{
			OnDeviceChanged();
		}
		return 0;
	}

	case WM_TIMER:
		if (wParam == TIMER_STATS)
		{
			ULONGLONG now = GetTickCount64();
			double dt = (double)(now - m_lastStatTick) / 1000.0;
			if (dt >= 0.2)
			{
				LONG vf = InterlockedCompareExchange(&m_recvVideoFrames, 0, 0);
				m_statFps = (double)(vf - m_lastVideoFrames) / dt;
				m_lastVideoFrames = vf;

				if (m_pushing)
				{
					ULONGLONG bytes = 0;
					EnterCriticalSection(&m_pushCs);
					bytes = m_pushedBytes;
					LeaveCriticalSection(&m_pushCs);
					m_statKbps = (double)(bytes - m_lastStatBytes) * 8.0 / 1000.0 / dt;
					m_lastStatBytes = bytes;
				}
				else
				{
					m_statKbps = 0.0;
					m_lastStatBytes = 0;
				}
				m_lastStatTick = now;
			}

			if (m_pushing)
			{
				if (0 == InterlockedCompareExchange(&m_pushConnected, 1, 1))
				{
					// 已点击开始推流但一直未收到数据帧(例如文件已播放结束)
					if (now - m_pushStartTick > 8000)
					{
						StopPushInternal(false, L"等待视频源数据超时");
					}
				}
				else if (m_pushUiState == PUSH_UI_RECONNECTING && m_stateChangeTick > 0 && now - m_stateChangeTick > 15000)
				{
					StopPushInternal(false, L"重连超时");
				}
			}

			UpdateStatsUi();
		}
		return 0;

	case WM_APP_LOG:
		FlushLogs();
		return 0;

	case WM_APP_PREVIEW_DONE:
		OnPreviewOpDone();
		return 0;

	case WM_APP_PUSH_STATE:
	{
		EASY_RTMP_STATE_T state = (EASY_RTMP_STATE_T)wParam;
		if (!m_pushing)
		{
			return 0;
		}
		switch (state)
		{
		case EASY_RTMP_STATE_CONNECTING:
			m_stateChangeTick = GetTickCount64();
			SetStatusUi(PUSH_UI_CONNECTING, L"连接中...", COLOR_ORANGE);
			break;
		case EASY_RTMP_STATE_CONNECTED:
			m_pushConnectTick = GetTickCount64();
			m_stateChangeTick = m_pushConnectTick;
			SetStatusUi(PUSH_UI_PUSHING, L"推流中", COLOR_GREEN);
			break;
		case EASY_RTMP_STATE_PUSHING:
			if (m_pushUiState != PUSH_UI_PUSHING)
			{
				m_stateChangeTick = GetTickCount64();
				SetStatusUi(PUSH_UI_PUSHING, L"推流中", COLOR_GREEN);
			}
			break;
		case EASY_RTMP_STATE_CONNECT_FAILED:
			StopPushInternal(false, L"连接失败");
			break;
		case EASY_RTMP_STATE_CONNECT_ABORT:
			m_stateChangeTick = GetTickCount64();
			SetStatusUi(PUSH_UI_RECONNECTING, L"连接中断，等待重连...", COLOR_ORANGE);
			break;
		case EASY_RTMP_STATE_DISCONNECTED:
			m_stateChangeTick = GetTickCount64();
			SetStatusUi(PUSH_UI_RECONNECTING, L"连接已断开", COLOR_ORANGE);
			break;
		case EASY_RTMP_STATE_ERROR:
			StopPushInternal(false, L"推流错误");
			break;
		default:
			break;
		}
		return 0;
	}

	case WM_CLOSE:
		if (m_pushing)
		{
			int ret = MessageBoxW(m_hwnd, L"正在推流，确定要停止推流并退出吗？", APP_NAME, MB_YESNO | MB_ICONQUESTION);
			if (ret != IDYES)
			{
				return 0;
			}
		}
		DestroyWindow(m_hwnd);
		return 0;

	case WM_DESTROY:
	{
		KillTimer(m_hwnd, TIMER_STATS);

		SaveConfig();

		if (NULL != m_previewOpThread)
		{
			WaitForSingleObject(m_previewOpThread, INFINITE);
			CloseHandle(m_previewOpThread);
			m_previewOpThread = NULL;
			m_previewBusy = false;
		}

		if (m_pushing)
		{
			StopPushInternal(true, NULL);
		}
		CloseSourceInternal();

		DestroyGdiObjects();

		m_destroyed = true;
		PostQuitMessage(0);
		return 0;
	}

	default:
		break;
	}
	return DefWindowProcW(m_hwnd, msg, wParam, lParam);
}
