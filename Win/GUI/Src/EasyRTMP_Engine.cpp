/*
	Copyright (c) 2013-2026 EasyDarwin.ORG.  All rights reserved.
	Github: https://github.com/EasyDarwin
	WEChat: EasyDarwin
	Website: http://www.easydarwin.org
*/
#include "EasyRTMP_MainWnd.h"
#include "SpsDecode.h"

#include <stdio.h>
#include <string.h>

#define PREVIEW_QUEUE_CAPACITY	4
#define PREVIEW_MAX_DECODE_FPS	60

static std::string WideToUtf8(const std::wstring& ws)
{
	if (ws.empty())
	{
		return std::string();
	}
	int len = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), NULL, 0, NULL, NULL);
	if (len <= 0)
	{
		return std::string();
	}
	std::string out;
	out.resize((size_t)len);
	WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), &out[0], len, NULL, NULL);
	return out;
}

static const wchar_t* VideoCodecNameW(unsigned int codec)
{
	switch (codec)
	{
	case EASY_SDK_VIDEO_CODEC_H264:		return L"H.264";
	case EASY_SDK_VIDEO_CODEC_H265:		return L"H.265";
	case EASY_SDK_VIDEO_CODEC_MJPEG:	return L"MJPEG";
	case EASY_SDK_VIDEO_CODEC_MPEG4:	return L"MPEG-4";
	case 0x0E:							return L"RAW";
	default:							return L"未知";
	}
}

static const wchar_t* AudioCodecNameW(unsigned int codec)
{
	switch (codec)
	{
	case EASY_SDK_AUDIO_CODEC_AAC:		return L"AAC";
	case EASY_SDK_AUDIO_CODEC_G711U:	return L"G.711U";
	case EASY_SDK_AUDIO_CODEC_G711A:	return L"G.711A";
	case EASY_SDK_AUDIO_CODEC_G726:		return L"G.726";
	default:							return L"未知";
	}
}

static void GetMediaInfoCopy(CRITICAL_SECTION* cs, const EASY_MEDIA_INFO_T* src, EASY_MEDIA_INFO_T* dst)
{
	EnterCriticalSection(cs);
	memcpy(dst, src, sizeof(EASY_MEDIA_INFO_T));
	LeaveCriticalSection(cs);
}

// 解析一个 ADTS 帧的长度信息
// libEasyAACEncoder 输出的是 ADTS 流, 一次 Encode 可能返回多个 ADTS 帧;
// 必须按 ADTS 头中的 frame_length 逐帧拆分, 每帧去掉 ADTS 头后作为裸 AAC 帧推送。
// 若只去掉第一帧的 ADTS 头而把整段数据当成一帧, FLV 音频 tag 内会粘连多个裸帧,
// 平台解码器解析错位, 表现为杂音。
static bool ParseAdtsFrame(const unsigned char* p, unsigned int len, unsigned int* frameLen, unsigned int* headerLen)
{
	if (NULL == p || len < 7)
	{
		return false;
	}
	if (0xFF != p[0] || (p[1] & 0xF0) != 0xF0)
	{
		return false;
	}
	// protection_absent: 0 表示有 2 字节 CRC, ADTS 头为 9 字节; 否则为 7 字节
	unsigned int hdr = ((p[1] & 0x01) == 0) ? 9 : 7;
	unsigned int fl = ((unsigned int)(p[3] & 0x03) << 11) | ((unsigned int)p[4] << 3) | ((unsigned int)p[5] >> 5);
	if (fl <= hdr || fl > len)
	{
		return false;
	}
	*frameLen = fl;
	*headerLen = hdr;
	return true;
}

// ============================================================================
// 预览: 打开/关闭数据源
// ============================================================================

bool CEasyRTMPDemoWnd::OpenSourceInternal(const std::wstring& url, EASY_RTP_CONNECT_TYPE connType)
{
	m_previewStartTick = GetTickCount64();
	InterlockedExchange(&m_hasRenderedFrame, 0);
	InterlockedExchange(&m_recvVideoFrames, 0);
	InterlockedExchange(&m_recvAudioFrames, 0);
	m_foundKeyframe = false;
	m_d3dInitFailed = false;
	m_previewWidth = 0;
	m_previewHeight = 0;
	m_renderStop = false;
	m_hasMediaInfo = false;

	EnterCriticalSection(&m_mediaCs);
	memset(&m_mediaInfo, 0, sizeof(m_mediaInfo));
	m_metadataDirty = false;
	m_uiVideoCodec = 0;
	m_uiWidth = 0;
	m_uiHeight = 0;
	m_uiFps = 0;
	LeaveCriticalSection(&m_mediaCs);

	// 先允许回调入队, 保证连接初期到达的首个关键帧不会丢失
	InterlockedExchange(&m_sourceActive, 1);

	// 先启动渲染线程, 首个关键帧到达后立即解码显示
	if (NULL == m_renderThread)
	{
		m_renderThread = CreateThread(NULL, 0, RenderThreadProc, this, 0, NULL);
		if (NULL == m_renderThread)
		{
			m_previewOpError = L"创建预览渲染线程失败";
			CloseSourceInternal();
			return false;
		}
	}

	if (NULL == m_streamClient)
	{
		int initRet = EasyStreamClient_Init(&m_streamClient, 0);
		if (0 != initRet || NULL == m_streamClient)
		{
			m_previewOpError = L"EasyStreamClient 初始化失败";
			CloseSourceInternal();
			return false;
		}

		EasyStreamClient_SetAudioEnable(m_streamClient, 1);
		EasyStreamClient_SetCallback(m_streamClient, StreamClientCallback);

		std::string urlUtf8 = WideToUtf8(url);
		ULONGLONG openStart = GetTickCount64();
		int openRet = EasyStreamClient_OpenStream(m_streamClient, &urlUtf8[0], connType, this, 1000, 20, 1);
		OutputLog(L"视频源打开返回: %d, 耗时 %llu ms", openRet, (unsigned long long)(GetTickCount64() - openStart));
		if (0 != openRet)
		{
			m_previewOpError = L"打开视频源失败，请检查地址是否正确";
			CloseSourceInternal();
			return false;
		}
	}

	return true;
}

// ============================================================================
// 本地摄像头/麦克风: 打开/关闭
// ============================================================================

bool CEasyRTMPDemoWnd::OpenLocalAudioCapture()
{
	if (NULL == m_hComboMic)
	{
		return false;
	}
	int micSel = (int)SendMessageW(m_hComboMic, CB_GETCURSEL, 0, 0);
	if (micSel < 0 || micSel >= (int)m_audioDevices.size())
	{
		OutputLog(L"未检测到麦克风，仅采集摄像头画面");
		return false;
	}

	// libeasyrtmp 仅支持 AAC 音频, 故采集 PCM 后转码为 AAC
	if (!m_aacEncoder.InitPcm16(8000))
	{
		OutputLog(L"AAC 编码器初始化失败(libEasyAACEncoder.dll), 仅采集摄像头画面");
		return false;
	}

	EnterCriticalSection(&m_audioCs);
	m_audioPcmBuf.clear();
	m_audioAacBuf.clear();
	m_aacRawQueue.clear();
	m_audioSampleRate = 8000;
	LeaveCriticalSection(&m_audioCs);

	m_audioPtsMs = 0;
	m_audioStartTick = GetTickCount64();
	InterlockedExchange(&m_audioCaptureActive, 1);
	if (!m_audioCapture.Start(micSel, LocalAudioFrameProc, this))
	{
		InterlockedExchange(&m_audioCaptureActive, 0);
		m_aacEncoder.Release();
		OutputLog(L"打开麦克风失败: %ls", m_audioDevices[(size_t)micSel].c_str());
		return false;
	}

	m_localAudioOpened = true;
	OutputLog(L"麦克风采集已开启: %ls (PCM 8000Hz 16bit 单声道 -> AAC)", m_audioDevices[(size_t)micSel].c_str());

	// 音频媒体信息: AAC 8000Hz 单声道
	EASY_MEDIA_INFO_T info;
	memset(&info, 0, sizeof(info));
	info.u32AudioCodec = EASY_SDK_AUDIO_CODEC_AAC;
	info.u32AudioSamplerate = 8000;
	info.u32AudioChannel = 1;
	info.u32AudioBitsPerSample = 16;
	HandleMediaInfoEvent(&info);
	return true;
}

void CEasyRTMPDemoWnd::CloseLocalAudioCapture()
{
	InterlockedExchange(&m_audioCaptureActive, 0);
	m_audioCapture.Stop();
	m_aacEncoder.Release();
	EnterCriticalSection(&m_audioCs);
	m_audioPcmBuf.clear();
	m_audioAacBuf.clear();
	m_aacRawQueue.clear();
	LeaveCriticalSection(&m_audioCs);
	m_localAudioOpened = false;
}

void CALLBACK CEasyRTMPDemoWnd::LocalAudioFrameProc(void* userPtr, const unsigned char* pcm, int len, unsigned int sampleRate, unsigned int channels, unsigned int bitsPerSample)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)userPtr;
	if (NULL == pThis || NULL == pcm || len <= 0)
	{
		return;
	}
	pThis->HandleLocalAudioFrame(pcm, len, sampleRate, channels, bitsPerSample);
}

void CEasyRTMPDemoWnd::HandleLocalAudioFrame(const unsigned char* pcm, int len, unsigned int sampleRate, unsigned int channels, unsigned int bitsPerSample)
{
	if (0 == InterlockedCompareExchange(&m_audioCaptureActive, 1, 1))
	{
		return;
	}

	// 累积 PCM, 达到一定长度后编码为 AAC(libfaac 需要足够的数据量才能输出)
	unsigned int aacLen = 0;
	{
		EnterCriticalSection(&m_audioCs);
		m_audioPcmBuf.insert(m_audioPcmBuf.end(), pcm, pcm + len);
		if (m_audioPcmBuf.size() >= 8192)
		{
			unsigned int inBytes = (unsigned int)m_audioPcmBuf.size() & ~1u;	// 16bit PCM, 保持偶数
			m_audioAacBuf.resize(16384);
			aacLen = 0;
			int ret = m_aacEncoder.Encode(&m_audioPcmBuf[0], inBytes,
				&m_audioAacBuf[0], (unsigned int)m_audioAacBuf.size(), &aacLen);
			// 编码器已消费本次传入的全部 PCM(内部自行缓冲), 精确移除对应字节
			m_audioPcmBuf.erase(m_audioPcmBuf.begin(), m_audioPcmBuf.begin() + inBytes);
			if (ret > 0 && aacLen > 0)
			{
				// 编码器输出 ADTS 流(一次调用可能包含多个 ADTS 帧), 按 frame_length 逐帧拆分,
				// 去掉每帧 ADTS 头后作为裸 AAC 帧入队(一帧一个 FLV 音频 tag)
				unsigned int pos = 0;
				while (pos + 7 <= aacLen)
				{
					const unsigned char* p = &m_audioAacBuf[pos];
					unsigned int frameLen = 0;
					unsigned int headerLen = 0;
					if (!ParseAdtsFrame(p, aacLen - pos, &frameLen, &headerLen))
					{
						break;	// 失去同步或帧不完整, 丢弃剩余数据
					}
					const unsigned char* raw = p + headerLen;
					unsigned int rawLen = frameLen - headerLen;
					if (rawLen > 0xFFFF)
					{
						rawLen = 0xFFFF;
					}
					if (rawLen > 0)
					{
						m_aacRawQueue.push_back((unsigned char)(rawLen & 0xFF));
						m_aacRawQueue.push_back((unsigned char)((rawLen >> 8) & 0xFF));
						m_aacRawQueue.insert(m_aacRawQueue.end(), raw, raw + rawLen);
					}
					pos += frameLen;
				}
				// 队列上限保护, 防止推流阻塞时无限增长
				if (m_aacRawQueue.size() > 65536)
				{
					m_aacRawQueue.clear();
				}
			}
			else
			{
				aacLen = 0;
				// 编码失败时丢弃累积数据, 避免无限增长
				if (m_audioPcmBuf.size() > 65536)
				{
					m_audioPcmBuf.clear();
				}
			}
		}
		LeaveCriticalSection(&m_audioCs);
	}

	if (aacLen == 0)
	{
		return;
	}

	// 诊断: 首次编码出 AAC 时打印一次
	static LONG s_audioLogged = 0;
	if (0 == InterlockedExchangeAdd(&s_audioLogged, 1) - 1)
	{
		OutputLog(L"麦克风音频已编码为 AAC: %u 字节(ADTS 输出, 已拆分为裸帧)", aacLen);
	}

	// 从队列中取出所有待推送的裸 AAC 帧, 逐帧推流
	for (;;)
	{
		std::vector<unsigned char> rawFrame;
		{
			EnterCriticalSection(&m_audioCs);
			if (m_aacRawQueue.size() >= 2)
			{
				unsigned int frameLen = (unsigned int)m_aacRawQueue[0] | ((unsigned int)m_aacRawQueue[1] << 8);
				if (m_aacRawQueue.size() >= 2 + (size_t)frameLen)
				{
					rawFrame.assign(m_aacRawQueue.begin() + 2, m_aacRawQueue.begin() + 2 + frameLen);
					m_aacRawQueue.erase(m_aacRawQueue.begin(), m_aacRawQueue.begin() + 2 + frameLen);
				}
				else
				{
					m_aacRawQueue.clear();
				}
			}
			LeaveCriticalSection(&m_audioCs);
		}
		if (rawFrame.empty())
		{
			break;
		}

		InterlockedIncrement(&m_recvAudioFrames);

		EASY_FRAME_INFO fi;
		memset(&fi, 0, sizeof(fi));
		fi.codec = EASY_SDK_AUDIO_CODEC_AAC;
		fi.type = EASY_SDK_AUDIO_FRAME_FLAG;
		fi.sample_rate = sampleRate;
		fi.channels = channels;
		fi.bits_per_sample = bitsPerSample;
		fi.length = (unsigned int)rawFrame.size();
		fi.fps = 8;				// AAC 1024 采样点 @8kHz ≈ 128ms 一帧

		// PTS 按帧长递增: 1024 / 8000Hz = 128ms, 保证音视频时间轴一致
		int pts = InterlockedExchangeAdd(&m_audioPtsMs, 128) + 128;
		fi.pts = (unsigned int)pts;
		ULONGLONG elapsedMs = GetTickCount64() - m_audioStartTick;
		if (elapsedMs + 1000 < (ULONGLONG)pts)
		{
			InterlockedExchange(&m_audioPtsMs, (LONG)elapsedMs);
		}
		fi.timestamp_sec = (unsigned int)(pts / 1000);
		fi.timestamp_usec = (unsigned int)((pts % 1000) * 1000);

		UpdateMediaInfoFromAudio(fi);

		if (1 == InterlockedCompareExchange(&m_pushDesired, 1, 1))
		{
			PushFrameToRtmp(EASY_SDK_AUDIO_FRAME_FLAG, (void*)&rawFrame[0], fi);
		}
	}
}

void CEasyRTMPDemoWnd::CloseSourceInternal()
{
	InterlockedExchange(&m_sourceActive, 0);

	// 本地摄像头/麦克风: 先停止麦克风采集(回调可能正在推流), 再关闭视频源
	if (m_localDeviceOpen || m_localAudioOpened)
	{
		CloseLocalAudioCapture();
		m_localDeviceOpen = false;
		m_localVideoOpened = false;
	}

	if (NULL != m_streamClient)
	{
		EasyStreamClient_Deinit(m_streamClient);
		m_streamClient = NULL;
	}

	if (NULL != m_renderThread)
	{
		EnterCriticalSection(&m_queueCs);
		m_renderStop = true;
		WakeAllConditionVariable(&m_queueCv);
		LeaveCriticalSection(&m_queueCs);

		WaitForSingleObject(m_renderThread, 5000);
		CloseHandle(m_renderThread);
		m_renderThread = NULL;
	}

	EnterCriticalSection(&m_queueCs);
	m_frameQueue.clear();
	m_renderStop = false;
	LeaveCriticalSection(&m_queueCs);

	CleanupRenderResources();

	InterlockedExchange(&m_hasRenderedFrame, 0);
}

void CEasyRTMPDemoWnd::CleanupRenderResources()
{
	if (NULL != m_transcodeHandle)
	{
		TransCode_Release(&m_transcodeHandle);
		m_transcodeHandle = NULL;
	}
	if (NULL != m_swsHandle)
	{
		TransCode_ReleaseSws(&m_swsHandle);
		m_swsHandle = NULL;
	}
	if (NULL != m_d3dHandle)
	{
		D3D_Release(&m_d3dHandle);
		m_d3dHandle = NULL;
	}
	memset(&m_renderRect, 0, sizeof(m_renderRect));
	m_foundKeyframe = false;
}

// ============================================================================
// 预览: 异步开关
// ============================================================================

void CEasyRTMPDemoWnd::StartPreviewOperation(bool open)
{
	if (m_previewBusy)
	{
		return;
	}

	if (!open && m_pushing)
	{
		MessageBoxW(m_hwnd, L"推流中，不可关闭预览！", APP_NAME, MB_OK | MB_ICONINFORMATION);
		return;
	}

	if (open)
	{
		int typeIndex = GetSourceTypeIndex();
		if (SOURCE_TYPE_LOCAL_DEVICE == typeIndex)
		{
			// 本地摄像头/麦克风: 取下拉框中选中的设备
			int camSel = (NULL != m_hComboCamera) ? (int)SendMessageW(m_hComboCamera, CB_GETCURSEL, 0, 0) : -1;
			int micSel = (NULL != m_hComboMic) ? (int)SendMessageW(m_hComboMic, CB_GETCURSEL, 0, 0) : -1;
			if (camSel < 0 || camSel >= (int)m_videoDevices.size())
			{
				MessageBoxW(m_hwnd, L"未检测到本地摄像头，请连接 USB Camera 后重试！", APP_NAME, MB_OK | MB_ICONINFORMATION);
				return;
			}
			m_pendingDeviceName = m_videoDevices[(size_t)camSel];
			m_pendingMicName.clear();
			if (micSel >= 0 && micSel < (int)m_audioDevices.size())
			{
				m_pendingMicName = m_audioDevices[(size_t)micSel];
			}
			// EasyStreamClient 本地摄像头地址格式: video=<摄像头 FriendlyName>
			m_pendingUrl = L"video=" + m_pendingDeviceName;
			m_pendingConnType = EASY_RTP_OVER_TCP;
		}
		else
		{
			wchar_t urlBuf[2048] = { 0 };
			GetWindowTextW(m_hEditSource, urlBuf, (int)(sizeof(urlBuf) / sizeof(urlBuf[0])));
			std::wstring url = urlBuf;
			while (!url.empty() && (url.back() == L' ' || url.back() == L'\t' || url.back() == L'\r' || url.back() == L'\n'))
			{
				url.pop_back();
			}
			while (!url.empty() && (url.front() == L' ' || url.front() == L'\t'))
			{
				url.erase(url.begin());
			}
			if (url.empty())
			{
				MessageBoxW(m_hwnd, L"请输入视频源地址或选择本地视频文件！", APP_NAME, MB_OK | MB_ICONINFORMATION);
				SetFocus(m_hEditSource);
				return;
			}

			if (SOURCE_TYPE_LOCAL_FILE == typeIndex)
			{
				std::wstring fullPath = url;
				if (fullPath.size() < 2 || fullPath[1] != L':')
				{
					// 相对路径按程序所在目录解析
					if (fullPath.find(L"://") == std::wstring::npos)
					{
						std::wstring candidate = GetExeDir() + fullPath;
						if (GetFileAttributesW(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
						{
							fullPath = candidate;
						}
					}
				}
				DWORD attr = GetFileAttributesW(fullPath.c_str());
				if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
				{
					MessageBoxW(m_hwnd, L"请选择有效的本地视频文件！", APP_NAME, MB_OK | MB_ICONINFORMATION);
					SetFocus(m_hEditSource);
					return;
				}
				url = fullPath;
			}
			else
			{
				if (url.size() < 4)
				{
					MessageBoxW(m_hwnd, L"请输入有效的视频源地址（rtsp://、rtmp://、http:// 等）！", APP_NAME, MB_OK | MB_ICONINFORMATION);
					SetFocus(m_hEditSource);
					return;
				}
			}

			int transport = (int)SendMessageW(m_hComboTransport, CB_GETCURSEL, 0, 0);
			m_pendingUrl = url;
			m_pendingConnType = (1 == transport) ? EASY_RTP_OVER_UDP : EASY_RTP_OVER_TCP;
		}
	}

	m_previewBusy = true;
	m_previewBusyClosing = !open;
	m_previewOpResult = false;
	m_previewOpError.clear();

	if (open)
	{
		if (m_pendingUrl.compare(0, 6, L"video=") == 0)
		{
			OutputLog(L"正在开启预览(本地摄像头): %ls, 麦克风: %ls", m_pendingDeviceName.c_str(),
				m_pendingMicName.empty() ? L"(无)" : m_pendingMicName.c_str());
		}
		else
		{
			OutputLog(L"正在开启预览: %ls", m_pendingUrl.c_str());
		}
	}
	else
	{
		OutputLog(L"正在关闭预览...");
	}

	UpdateControlStates();

	m_previewOpThread = CreateThread(NULL, 0, PreviewOpThreadProc, this, 0, NULL);
	if (NULL == m_previewOpThread)
	{
		m_previewBusy = false;
		UpdateControlStates();
		MessageBoxW(m_hwnd, L"创建预览操作线程失败！", APP_NAME, MB_OK | MB_ICONERROR);
	}
}

DWORD WINAPI CEasyRTMPDemoWnd::PreviewOpThreadProc(LPVOID lpParam)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)lpParam;
	if (NULL == pThis)
	{
		return 0;
	}

	bool result = true;
	if (!pThis->m_previewBusyClosing)
	{
		result = pThis->OpenSourceInternal(pThis->m_pendingUrl, pThis->m_pendingConnType);
		if (result)
		{
			// 本地摄像头: 视频流打开成功后启动麦克风采集(G.711U)
			pThis->m_localDeviceOpen = true;
			pThis->OpenLocalAudioCapture();
		}
		if (!result && pThis->m_previewOpError.empty())
		{
			pThis->m_previewOpError = L"打开视频源失败";
		}
	}
	else
	{
		pThis->CloseSourceInternal();
	}

	pThis->m_previewOpResult = result;
	PostMessageW(pThis->m_hwnd, WM_APP_PREVIEW_DONE, 0, 0);
	return 0;
}

void CEasyRTMPDemoWnd::OnPreviewOpDone()
{
	if (NULL != m_previewOpThread)
	{
		WaitForSingleObject(m_previewOpThread, INFINITE);
		CloseHandle(m_previewOpThread);
		m_previewOpThread = NULL;
	}

	bool wasClosing = m_previewBusyClosing;
	bool result = m_previewOpResult;
	std::wstring error = m_previewOpError;
	m_previewBusy = false;

	if (!wasClosing)
	{
		if (result)
		{
			m_previewing = true;
			OutputLog(L"预览已开启");
		}
		else
		{
			m_previewing = false;
			CloseSourceInternal();
			if (!error.empty() && m_pendingUrl.compare(0, 6, L"video=") == 0)
			{
				OutputLog(L"本地摄像头打开失败, 稍后重试...");
				error.clear();
			}
			OutputLog(L"开启预览失败: %ls", error.empty() ? L"未知错误" : error.c_str());
			MessageBoxW(m_hwnd, error.empty() ? L"打开视频源失败" : error.c_str(), APP_NAME, MB_OK | MB_ICONWARNING);
		}
	}
	else
	{
		m_previewing = false;
		OutputLog(L"预览已关闭");
	}

	UpdateControlStates();
	UpdateStatsUi();
	if (NULL != m_hPreview)
	{
		InvalidateRect(m_hPreview, NULL, TRUE);
	}
}

// ============================================================================
// 预览: 回调、队列、渲染
// ============================================================================

int Easy_APICALL CEasyRTMPDemoWnd::StreamClientCallback(void* channelPtr, int frameType, void* pBuf, EASY_FRAME_INFO* frameInfo)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)channelPtr;
	if (NULL == pThis)
	{
		return 0;
	}
	// 媒体信息回调可能不带 EASY_FRAME_INFO, 单独处理
	if (frameType == EASY_SDK_MEDIA_INFO_FLAG)
	{
		pThis->HandleMediaInfoEvent((EASY_MEDIA_INFO_T*)pBuf);
		return 0;
	}
	if (NULL == frameInfo)
	{
		return 0;
	}
	pThis->HandleStreamFrame(frameType, pBuf, frameInfo);
	return 0;
}

void CEasyRTMPDemoWnd::HandleStreamFrame(int frameType, void* pBuf, EASY_FRAME_INFO* frameInfo)
{
	if (frameType == EASY_SDK_VIDEO_FRAME_FLAG)
	{
		if (NULL == pBuf || 0 == frameInfo->length)
		{
			return;
		}
		InterlockedIncrement(&m_recvVideoFrames);

		UpdateMediaInfoFromVideo(*frameInfo, (const unsigned char*)pBuf, frameInfo->length);

		if (1 == InterlockedCompareExchange(&m_sourceActive, 1, 1))
		{
			int rawVideo = (frameInfo->codec == 0x0E) ? 1 : 0;	// EASY_SDK_VIDEO_CODEC_RAWVIDEO
			EnqueuePreviewFrame(pBuf, *frameInfo, rawVideo);
		}

		if (1 == InterlockedCompareExchange(&m_pushDesired, 1, 1))
		{
			PushFrameToRtmp(frameType, pBuf, *frameInfo);
		}
	}
	else if (frameType == EASY_SDK_AUDIO_FRAME_FLAG)
	{
		if (NULL == pBuf || 0 == frameInfo->length)
		{
			return;
		}
		InterlockedIncrement(&m_recvAudioFrames);

		UpdateMediaInfoFromAudio(*frameInfo);

		if (1 == InterlockedCompareExchange(&m_pushDesired, 1, 1))
		{
			PushFrameToRtmp(frameType, pBuf, *frameInfo);
		}
	}
	else if (frameType == EASY_SDK_MEDIA_INFO_FLAG)
	{
		HandleMediaInfoEvent((EASY_MEDIA_INFO_T*)pBuf);
	}
	else if (frameType == EASY_SDK_EVENT_FRAME_FLAG)
	{
		if (0 == InterlockedCompareExchange(&m_sourceActive, 1, 1))
		{
			return;	// 主动关闭时产生的断开事件无需提示
		}
		switch (frameInfo->codec)
		{
		case EASY_STREAM_CLIENT_STATE_CONNECTING:
			OutputLog(L"视频源连接中...");
			break;
		case EASY_STREAM_CLIENT_STATE_CONNECTED:
			OutputLog(L"视频源连接成功");
			break;
		case EASY_STREAM_CLIENT_STATE_CONNECT_FAILED:
			OutputLog(L"视频源连接失败");
			break;
		case EASY_STREAM_CLIENT_STATE_CONNECT_ABORT:
			OutputLog(L"视频源连接异常中断");
			break;
		case EASY_STREAM_CLIENT_STATE_DISCONNECTED:
			OutputLog(L"视频源已断开连接");
			break;
		case EASY_STREAM_CLIENT_STATE_EXIT:
			OutputLog(L"视频源已退出");
			break;
		default:
			break;
		}
	}
}

void CEasyRTMPDemoWnd::EnqueuePreviewFrame(void* pBuf, const EASY_FRAME_INFO& fi, int rawVideo)
{
	if (NULL == pBuf || 0 == fi.length)
	{
		return;
	}

	PreviewFrameItem item;
	item.info = fi;
	item.rawVideo = rawVideo;
	const unsigned char* src = (const unsigned char*)pBuf;
	item.data.assign(src, src + fi.length);

	bool isKeyFrame = (rawVideo == 1) || fi.type == EASY_SDK_VIDEO_FRAME_I || fi.type == EASY_SDK_VIDEO_FRAME_J;

	EnterCriticalSection(&m_queueCs);
	if (!m_renderStop)
	{
		if (!rawVideo && isKeyFrame && !m_frameQueue.empty())
		{
			// 新关键帧到达时丢弃队列中的旧帧, 直接从最新关键帧开始解码
			m_frameQueue.clear();
		}
		if (m_frameQueue.size() < PREVIEW_QUEUE_CAPACITY)
		{
			m_frameQueue.push_back(item);
			WakeConditionVariable(&m_queueCv);
		}
	}
	LeaveCriticalSection(&m_queueCs);
}

DWORD WINAPI CEasyRTMPDemoWnd::RenderThreadProc(LPVOID lpParam)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)lpParam;
	if (NULL == pThis)
	{
		return 0;
	}

	for (;;)
	{
		PreviewFrameItem item;
		EnterCriticalSection(&pThis->m_queueCs);
		while (!pThis->m_renderStop && pThis->m_frameQueue.empty())
		{
			SleepConditionVariableCS(&pThis->m_queueCv, &pThis->m_queueCs, INFINITE);
		}
		if (pThis->m_renderStop)
		{
			LeaveCriticalSection(&pThis->m_queueCs);
			break;
		}
		item = std::move(pThis->m_frameQueue.front());
		pThis->m_frameQueue.pop_front();
		LeaveCriticalSection(&pThis->m_queueCs);

		pThis->RenderVideo(item);
	}

	pThis->CleanupRenderResources();
	return 0;
}

void CEasyRTMPDemoWnd::RenderVideo(const PreviewFrameItem& item)
{
	if (item.data.empty() || NULL == m_hPreview)
	{
		return;
	}

	const EASY_FRAME_INFO& fi = item.info;
	unsigned char* outData = NULL;
	int outSize = 0;
	int width = 0;
	int height = 0;

	if (item.rawVideo)
	{
		if (NULL == m_swsHandle)
		{
			if (fi.width < 1 || fi.height < 1)
			{
				return;
			}
			// 原始 YUV420P 转 YUY2
			if (0 != TransCode_CreateSws(&m_swsHandle, fi.width, fi.height, 0, fi.width, fi.height, 1))
			{
				m_swsHandle = NULL;
				return;
			}
		}
		if (0 != TransCode_SwsScale(m_swsHandle, item.data.data(), &outData, &outSize))
		{
			return;
		}
		width = fi.width;
		height = fi.height;
	}
	else
	{
		if (NULL == m_transcodeHandle)
		{
			m_foundKeyframe = false;
			if (0 != TransCode_Create(&m_transcodeHandle) || NULL == m_transcodeHandle)
			{
				m_transcodeHandle = NULL;
				return;
			}
			// 解码输出 YUY2 (pixelFormat=1), 与 D3D_FORMAT_YUY2 对应
			int ret = TransCode_Init(m_transcodeHandle, 0, -1, 0, 0, 1, 0, -1, 25, 25, 1024 * 1024);
			if (0 != ret)
			{
				OutputLog(L"FFTransCode 初始化失败: %d", ret);
				TransCode_Release(&m_transcodeHandle);
				m_transcodeHandle = NULL;
				return;
			}
		}

		// 首个关键帧到达前跳过 P/B 帧
		if (!m_foundKeyframe && (fi.type == EASY_SDK_VIDEO_FRAME_P || fi.type == EASY_SDK_VIDEO_FRAME_B))
		{
			return;
		}

		char* rgbData = NULL;
		int keyFrame = 0;
		int ret = TransCode_TransCodeVideo(m_transcodeHandle, (const char*)item.data.data(), (int)item.data.size(),
			&width, &height, &rgbData, &outSize, &keyFrame,
			NULL, NULL, NULL, NULL, fi.pts, true);
		if (0 != ret || width < 1 || height < 1 || NULL == rgbData)
		{
			return;
		}
		if (outSize < width * height)
		{
			return;
		}
		outData = (unsigned char*)rgbData;
		m_foundKeyframe = true;
	}

	if (NULL == outData || width < 1 || height < 1)
	{
		return;
	}

	m_previewWidth = width;
	m_previewHeight = height;

	RECT rcDst;
	GetClientRect(m_hPreview, &rcDst);
	if (rcDst.right - rcDst.left < 2 || rcDst.bottom - rcDst.top < 2)
	{
		return;
	}

	// 窗口尺寸变化时重建 D3D 渲染表面
	if (!EqualRect(&rcDst, &m_renderRect))
	{
		if (NULL != m_d3dHandle)
		{
			D3D_Release(&m_d3dHandle);
			m_d3dHandle = NULL;
		}
		CopyRect(&m_renderRect, &rcDst);
	}

	if (NULL == m_d3dHandle && !m_d3dInitFailed)
	{
		D3D_FONT d3dFont;
		memset(&d3dFont, 0, sizeof(d3dFont));
		lstrcpynW(d3dFont.name, L"Arial", (int)(sizeof(d3dFont.name) / sizeof(d3dFont.name[0])));
		d3dFont.size = 36;
		d3dFont.width = 36;
		int ret = D3D_Initial(&m_d3dHandle, m_hPreview, width, height, 0, 1, D3D_FORMAT_YUY2, &d3dFont);
		if (0 != ret || NULL == m_d3dHandle)
		{
			m_d3dInitFailed = true;
			m_d3dHandle = NULL;
			OutputLog(L"D3DRender 初始化失败: %d", ret);
			return;
		}
	}

	if (NULL != m_d3dHandle)
	{
		RECT rcSrc = { 0, 0, width, height };
		int ret = D3D_UpdateData(m_d3dHandle, 0, outData, width, height, &rcSrc, NULL);
		if (0 != ret)
		{
			ret = D3D_UpdateData(m_d3dHandle, 0, outData, width, height, &rcSrc, NULL);
		}
		D3D_Render(m_d3dHandle, m_hPreview, 1, &rcDst, 0, NULL);

		if (0 == InterlockedExchange(&m_hasRenderedFrame, 1))
		{
			OutputLog(L"预览首帧显示耗时: %llu ms", (unsigned long long)(GetTickCount64() - m_previewStartTick));
		}
	}
}

// ============================================================================
// 媒体信息
// ============================================================================

void CEasyRTMPDemoWnd::HandleMediaInfoEvent(EASY_MEDIA_INFO_T* mediaInfo)
{
	if (NULL == mediaInfo)
	{
		return;
	}

	bool changed = false;
	bool logInfo = false;
	bool firstInfo = false;
	wchar_t summary[256] = { 0 };

	EnterCriticalSection(&m_mediaCs);

	if (mediaInfo->u32VideoCodec && m_mediaInfo.u32VideoCodec != mediaInfo->u32VideoCodec)
	{
		m_mediaInfo.u32VideoCodec = mediaInfo->u32VideoCodec;
		changed = true;
		logInfo = true;
	}
	if (mediaInfo->u32VideoFps)
	{
		if (m_mediaInfo.u32VideoFps != mediaInfo->u32VideoFps)
		{
			m_mediaInfo.u32VideoFps = mediaInfo->u32VideoFps;
			changed = true;
		}
		if (m_uiFps != (int)mediaInfo->u32VideoFps)
		{
			m_uiFps = (int)mediaInfo->u32VideoFps;
			logInfo = true;
		}
	}
	if (mediaInfo->u32VideoCodec)
	{
		m_uiVideoCodec = mediaInfo->u32VideoCodec;
	}
	if (mediaInfo->u32AudioCodec && m_mediaInfo.u32AudioCodec != mediaInfo->u32AudioCodec)
	{
		m_mediaInfo.u32AudioCodec = mediaInfo->u32AudioCodec;
		changed = true;
		logInfo = true;
	}
	if (mediaInfo->u32AudioSamplerate && m_mediaInfo.u32AudioSamplerate != mediaInfo->u32AudioSamplerate)
	{
		m_mediaInfo.u32AudioSamplerate = mediaInfo->u32AudioSamplerate;
		changed = true;
		logInfo = true;
	}
	if (mediaInfo->u32AudioChannel && m_mediaInfo.u32AudioChannel != mediaInfo->u32AudioChannel)
	{
		m_mediaInfo.u32AudioChannel = mediaInfo->u32AudioChannel;
		changed = true;
		logInfo = true;
	}
	if (mediaInfo->u32AudioBitsPerSample && m_mediaInfo.u32AudioBitsPerSample != mediaInfo->u32AudioBitsPerSample)
	{
		m_mediaInfo.u32AudioBitsPerSample = mediaInfo->u32AudioBitsPerSample;
		changed = true;
	}

	if (mediaInfo->u32VpsLength > 0 && mediaInfo->u32VpsLength <= sizeof(m_mediaInfo.u8Vps))
	{
		if (m_mediaInfo.u32VpsLength != mediaInfo->u32VpsLength || 0 != memcmp(m_mediaInfo.u8Vps, mediaInfo->u8Vps, mediaInfo->u32VpsLength))
		{
			memset(m_mediaInfo.u8Vps, 0, sizeof(m_mediaInfo.u8Vps));
			memcpy(m_mediaInfo.u8Vps, mediaInfo->u8Vps, mediaInfo->u32VpsLength);
			m_mediaInfo.u32VpsLength = mediaInfo->u32VpsLength;
			changed = true;
		}
	}
	if (mediaInfo->u32SpsLength > 0 && mediaInfo->u32SpsLength <= sizeof(m_mediaInfo.u8Sps))
	{
		if (m_mediaInfo.u32SpsLength != mediaInfo->u32SpsLength || 0 != memcmp(m_mediaInfo.u8Sps, mediaInfo->u8Sps, mediaInfo->u32SpsLength))
		{
			memset(m_mediaInfo.u8Sps, 0, sizeof(m_mediaInfo.u8Sps));
			memcpy(m_mediaInfo.u8Sps, mediaInfo->u8Sps, mediaInfo->u32SpsLength);
			m_mediaInfo.u32SpsLength = mediaInfo->u32SpsLength;
			changed = true;
		}
	}
	if (mediaInfo->u32PpsLength > 0 && mediaInfo->u32PpsLength <= sizeof(m_mediaInfo.u8Pps))
	{
		if (m_mediaInfo.u32PpsLength != mediaInfo->u32PpsLength || 0 != memcmp(m_mediaInfo.u8Pps, mediaInfo->u8Pps, mediaInfo->u32PpsLength))
		{
			memset(m_mediaInfo.u8Pps, 0, sizeof(m_mediaInfo.u8Pps));
			memcpy(m_mediaInfo.u8Pps, mediaInfo->u8Pps, mediaInfo->u32PpsLength);
			m_mediaInfo.u32PpsLength = mediaInfo->u32PpsLength;
			changed = true;
		}
	}
	if (mediaInfo->u32SeiLength > 0 && mediaInfo->u32SeiLength <= sizeof(m_mediaInfo.u8Sei))
	{
		if (m_mediaInfo.u32SeiLength != mediaInfo->u32SeiLength || 0 != memcmp(m_mediaInfo.u8Sei, mediaInfo->u8Sei, mediaInfo->u32SeiLength))
		{
			memset(m_mediaInfo.u8Sei, 0, sizeof(m_mediaInfo.u8Sei));
			memcpy(m_mediaInfo.u8Sei, mediaInfo->u8Sei, mediaInfo->u32SeiLength);
			m_mediaInfo.u32SeiLength = mediaInfo->u32SeiLength;
			changed = true;
		}
	}

	if (changed)
	{
		m_metadataDirty = true;
	}

	if (logInfo)
	{
		if (!m_hasMediaInfo)
		{
			m_hasMediaInfo = true;
			firstInfo = true;
		}
		if (m_mediaInfo.u32VideoCodec)
		{
			if (m_mediaInfo.u32AudioCodec)
			{
				swprintf(summary, 256, L"%ls媒体信息: 视频 %ls %ufps, 音频 %ls %uHz %uch",
					firstInfo ? L"" : L"更新",
					VideoCodecNameW(m_mediaInfo.u32VideoCodec), m_mediaInfo.u32VideoFps,
					AudioCodecNameW(m_mediaInfo.u32AudioCodec), m_mediaInfo.u32AudioSamplerate, m_mediaInfo.u32AudioChannel);
			}
			else
			{
				swprintf(summary, 256, L"%ls媒体信息: 视频 %ls %ufps, 无音频",
					firstInfo ? L"" : L"更新",
					VideoCodecNameW(m_mediaInfo.u32VideoCodec), m_mediaInfo.u32VideoFps);
			}
		}
		else
		{
			swprintf(summary, 256, L"%ls媒体信息: 音频 %ls %uHz %uch",
				firstInfo ? L"" : L"更新",
				AudioCodecNameW(m_mediaInfo.u32AudioCodec), m_mediaInfo.u32AudioSamplerate, m_mediaInfo.u32AudioChannel);
		}
	}

	LeaveCriticalSection(&m_mediaCs);

	if (logInfo && summary[0])
	{
		OutputLog(L"%ls", summary);
	}
}

void CEasyRTMPDemoWnd::UpdateMediaInfoFromVideo(const EASY_FRAME_INFO& fi, const unsigned char* data, unsigned int len)
{
	if (0x0E == fi.codec)		// RAWVIDEO
	{
		EnterCriticalSection(&m_mediaCs);
		m_uiVideoCodec = 0x0E;		// RAWVIDEO
		if (fi.width > 0)	m_uiWidth = fi.width;
		if (fi.height > 0)	m_uiHeight = fi.height;
		LeaveCriticalSection(&m_mediaCs);
		return;
	}

	bool changed = false;
	EnterCriticalSection(&m_mediaCs);

	m_uiVideoCodec = fi.codec;
	if (m_mediaInfo.u32VideoCodec != fi.codec)
	{
		m_mediaInfo.u32VideoCodec = fi.codec;
		changed = true;
	}
	if (fi.width > 0)	m_uiWidth = fi.width;
	if (fi.height > 0)	m_uiHeight = fi.height;
	if (fi.fps > 0)		m_uiFps = fi.fps;

	if (fi.type == EASY_SDK_VIDEO_FRAME_I && NULL != data && len > 8)
	{
		if (fi.codec == EASY_SDK_VIDEO_CODEC_H265)
		{
			char vps[512] = { 0 };
			char sps[512] = { 0 };
			char pps[256] = { 0 };
			int vpsLen = 0, spsLen = 0, ppsLen = 0, startPos = 0;
			unsigned char profile = 0;
			GetH265VPSandSPSandPPS((char*)data, (int)len, vps, &vpsLen, sps, &spsLen, pps, &ppsLen, &startPos, &profile);

			if (vpsLen > 0 && vpsLen <= (int)sizeof(m_mediaInfo.u8Vps))
			{
				if ((int)m_mediaInfo.u32VpsLength != vpsLen || 0 != memcmp(m_mediaInfo.u8Vps, vps, vpsLen))
				{
					memset(m_mediaInfo.u8Vps, 0, sizeof(m_mediaInfo.u8Vps));
					memcpy(m_mediaInfo.u8Vps, vps, vpsLen);
					m_mediaInfo.u32VpsLength = (Easy_U32)vpsLen;
					changed = true;
				}
			}
			if (spsLen > 0 && spsLen <= (int)sizeof(m_mediaInfo.u8Sps))
			{
				if ((int)m_mediaInfo.u32SpsLength != spsLen || 0 != memcmp(m_mediaInfo.u8Sps, sps, spsLen))
				{
					memset(m_mediaInfo.u8Sps, 0, sizeof(m_mediaInfo.u8Sps));
					memcpy(m_mediaInfo.u8Sps, sps, spsLen);
					m_mediaInfo.u32SpsLength = (Easy_U32)spsLen;
					changed = true;
				}
			}
			if (ppsLen > 0 && ppsLen <= (int)sizeof(m_mediaInfo.u8Pps))
			{
				if ((int)m_mediaInfo.u32PpsLength != ppsLen || 0 != memcmp(m_mediaInfo.u8Pps, pps, ppsLen))
				{
					memset(m_mediaInfo.u8Pps, 0, sizeof(m_mediaInfo.u8Pps));
					memcpy(m_mediaInfo.u8Pps, pps, ppsLen);
					m_mediaInfo.u32PpsLength = (Easy_U32)ppsLen;
					changed = true;
				}
			}
		}
		else if (fi.codec == EASY_SDK_VIDEO_CODEC_H264)
		{
			char sps[512] = { 0 };
			char pps[256] = { 0 };
			int spsLen = 0, ppsLen = 0, startPos = 0;
			unsigned char profile = 0;
			if (0 == GetH264SPSandPPS((char*)data, (int)len, sps, &spsLen, pps, &ppsLen, &startPos, &profile))
			{
				if (spsLen > 0 && spsLen <= (int)sizeof(m_mediaInfo.u8Sps))
				{
					if ((int)m_mediaInfo.u32SpsLength != spsLen || 0 != memcmp(m_mediaInfo.u8Sps, sps, spsLen))
					{
						memset(m_mediaInfo.u8Sps, 0, sizeof(m_mediaInfo.u8Sps));
						memcpy(m_mediaInfo.u8Sps, sps, spsLen);
						m_mediaInfo.u32SpsLength = (Easy_U32)spsLen;
						changed = true;
					}
				}
				if (ppsLen > 0 && ppsLen <= (int)sizeof(m_mediaInfo.u8Pps))
				{
					if ((int)m_mediaInfo.u32PpsLength != ppsLen || 0 != memcmp(m_mediaInfo.u8Pps, pps, ppsLen))
					{
						memset(m_mediaInfo.u8Pps, 0, sizeof(m_mediaInfo.u8Pps));
						memcpy(m_mediaInfo.u8Pps, pps, ppsLen);
						m_mediaInfo.u32PpsLength = (Easy_U32)ppsLen;
						changed = true;
					}
				}
			}
		}
	}

	if (changed)
	{
		m_metadataDirty = true;
	}

	LeaveCriticalSection(&m_mediaCs);
}

void CEasyRTMPDemoWnd::UpdateMediaInfoFromAudio(const EASY_FRAME_INFO& fi)
{
	bool changed = false;
	EnterCriticalSection(&m_mediaCs);
	if (m_mediaInfo.u32AudioCodec != fi.codec)
	{
		m_mediaInfo.u32AudioCodec = fi.codec;
		changed = true;
	}
	if (fi.sample_rate && m_mediaInfo.u32AudioSamplerate != fi.sample_rate)
	{
		m_mediaInfo.u32AudioSamplerate = fi.sample_rate;
		changed = true;
	}
	if (fi.channels && m_mediaInfo.u32AudioChannel != fi.channels)
	{
		m_mediaInfo.u32AudioChannel = fi.channels;
		changed = true;
	}
	unsigned int bits = fi.bits_per_sample ? fi.bits_per_sample : 16;
	if (m_mediaInfo.u32AudioBitsPerSample != bits)
	{
		m_mediaInfo.u32AudioBitsPerSample = bits;
		changed = true;
	}
	if (changed)
	{
		m_metadataDirty = true;
	}
	LeaveCriticalSection(&m_mediaCs);
}

// ============================================================================
// 推流: EasyRTMP
// ============================================================================

int Easy_APICALL CEasyRTMPDemoWnd::RtmpStateCallback(int frameType, char* pBuf, EASY_RTMP_STATE_T state, void* userPtr)
{
	CEasyRTMPDemoWnd* pThis = (CEasyRTMPDemoWnd*)userPtr;
	if (NULL == pThis)
	{
		return 0;
	}
	pThis->HandleRtmpState(state);
	return 0;
}

void CEasyRTMPDemoWnd::HandleRtmpState(EASY_RTMP_STATE_T state)
{
	switch (state)
	{
	case EASY_RTMP_STATE_CONNECTING:
		OutputLog(L"EasyRTMP 连接中...");
		break;
	case EASY_RTMP_STATE_CONNECTED:
		InterlockedExchange(&m_pushConnected, 1);
		OutputLog(L"EasyRTMP 连接成功");
		break;
	case EASY_RTMP_STATE_PUSHING:
		break;
	case EASY_RTMP_STATE_CONNECT_FAILED:
		OutputLog(L"EasyRTMP 连接失败");
		break;
	case EASY_RTMP_STATE_CONNECT_ABORT:
		OutputLog(L"EasyRTMP 连接异常中断");
		break;
	case EASY_RTMP_STATE_DISCONNECTED:
		OutputLog(L"EasyRTMP 断开连接");
		break;
	case EASY_RTMP_STATE_ERROR:
		OutputLog(L"EasyRTMP 推流发生错误");
		break;
	default:
		break;
	}

	if (NULL != m_hwnd)
	{
		PostMessageW(m_hwnd, WM_APP_PUSH_STATE, (WPARAM)state, 0);
	}
}

void CEasyRTMPDemoWnd::PushFrameToRtmp(int frameType, void* pBuf, const EASY_FRAME_INFO& fi)
{
	EnterCriticalSection(&m_pushCs);

	if (0 == InterlockedCompareExchange(&m_pushDesired, 1, 1))
	{
		LeaveCriticalSection(&m_pushCs);
		return;
	}

	if (NULL == m_pusher)
	{
		m_pusher = EasyRTMP_Create();
		if (NULL == m_pusher)
		{
			OutputLog(L"EasyRTMP_Create 失败");
			InterlockedExchange(&m_pushDesired, 0);
			PostMessageW(m_hwnd, WM_APP_PUSH_STATE, (WPARAM)EASY_RTMP_STATE_ERROR, 0);
			LeaveCriticalSection(&m_pushCs);
			return;
		}

		EasyRTMP_SetCallback(m_pusher, RtmpStateCallback, this);

		Easy_Bool bRet = EasyRTMP_Connect(m_pusher, &m_activeRtmpUrlUtf8[0]);
		OutputLog(L"EasyRTMP_Connect 返回: %d", (int)bRet);
		if (!bRet)
		{
			OutputLog(L"EasyRTMP_Connect 调用失败, 请检查推流地址与网络");
			InterlockedExchange(&m_pushDesired, 0);
			EasyRTMP_Release(m_pusher);
			m_pusher = NULL;
			PostMessageW(m_hwnd, WM_APP_PUSH_STATE, (WPARAM)EASY_RTMP_STATE_CONNECT_FAILED, 0);
			LeaveCriticalSection(&m_pushCs);
			return;
		}

		EASY_MEDIA_INFO_T mediaInfo;
		GetMediaInfoCopy(&m_mediaCs, &m_mediaInfo, &mediaInfo);
		int initRet = EasyRTMP_InitMetadata(m_pusher, &mediaInfo, (Easy_U32)m_bufferKSize);
		if (initRet < 0)
		{
			OutputLog(L"EasyRTMP_InitMetadata 失败: %d", initRet);
		}
		EnterCriticalSection(&m_mediaCs);
		m_metadataDirty = false;
		LeaveCriticalSection(&m_mediaCs);
	}
	else
	{
		bool dirty = false;
		EnterCriticalSection(&m_mediaCs);
		dirty = m_metadataDirty;
		m_metadataDirty = false;
		LeaveCriticalSection(&m_mediaCs);

		if (dirty)
		{
			EASY_MEDIA_INFO_T mediaInfo;
			GetMediaInfoCopy(&m_mediaCs, &m_mediaInfo, &mediaInfo);
			int initRet = EasyRTMP_InitMetadata(m_pusher, &mediaInfo, (Easy_U32)m_bufferKSize);
			OutputLog(L"媒体参数更新, 重新初始化推流信息 (视频=%ls, 音频=%ls) 返回: %d",
				VideoCodecNameW(mediaInfo.u32VideoCodec), AudioCodecNameW(mediaInfo.u32AudioCodec), initRet);
		}
	}

	// ---------- 统一推流时间轴: 归一化 PTS ----------
	// libeasyrtmp 直接以 u32PTS(毫秒) 作为 FLV/RTMP 时间戳, 而 FLV tag 时间戳
	// 只有 24 位(上限约 16777215ms), 且各数据源的 PTS 起点差异很大(例如摄像头源
	// 首个视频帧 PTS 可能高达 4.5 亿毫秒), 因此统一换算为"自推流开始以来的毫秒数":
	//   视频帧: ts = fi.pts - 源首个视频帧 PTS + 推流起点
	//   音频帧: ts = 推流起点 + 该帧相对首个音频帧的偏移
	// 保证音视频处于同一时间轴、单调递增且不溢出。
	unsigned int outPts = 0;
	{
		EnterCriticalSection(&m_tsCs);

		// 推流起点: 首个音频帧与首个视频帧均以 0 为起点(各自独立基准, 与推流开始时刻对齐)
		if (frameType == EASY_SDK_VIDEO_FRAME_FLAG)
		{
			if (0 == m_srcPtsBaseValid)
			{
				m_srcPtsBase = fi.pts;
				m_srcPtsBaseValid = 1;
			}
			long long delta = (long long)fi.pts - (long long)m_srcPtsBase;
			if (delta < 0)
			{
				delta = 0;
			}
			// 极端情况下源时间戳异常跳变, 限制在 24 位范围内
			if (delta > 0xFFFFFF)
			{
				delta = 0xFFFFFF;
			}
			outPts = (unsigned int)delta;
		}
		else
		{
			// 音频帧(本地麦克风 AAC 或数据源自带音频)
			if (0 == m_audioTsOffset)
			{
				m_audioTsOffset = fi.pts;
			}
			long long delta = (long long)fi.pts - (long long)m_audioTsOffset;
			if (delta < 0)
			{
				delta = 0;
			}
			if (delta > 0xFFFFFF)
			{
				delta = 0xFFFFFF;
			}
			outPts = (unsigned int)delta;
		}
		LeaveCriticalSection(&m_tsCs);
	}

	EASY_AV_Frame avFrame;
	memset(&avFrame, 0, sizeof(avFrame));
	avFrame.u32AVFrameFlag = (Easy_U32)frameType;
	avFrame.u32AVFrameLen = fi.length;
	avFrame.pBuffer = (Easy_U8*)pBuf;
	avFrame.u32AVFrameType = fi.type;
	avFrame.u32PTS = outPts;
	avFrame.u32TimestampSec = outPts / 1000;
	avFrame.u32TimestampUsec = (outPts % 1000) * 1000;

	int sendRet = EasyRTMP_SendPacket(m_pusher, &avFrame);
	if (sendRet < 0)
	{
		m_sendFailCount++;
		if (m_sendFailCount <= 3 || (m_sendFailCount % 200) == 0)
		{
			OutputLog(L"EasyRTMP_SendPacket 失败: %d (连续失败 %d 次)", sendRet, m_sendFailCount);
		}
	}
	else
	{
		m_sendFailCount = 0;
		m_pushedBytes += fi.length;
		if (frameType == EASY_SDK_VIDEO_FRAME_FLAG)
		{
			m_pushedVideoFrames++;
		}
		else
		{
			m_pushedAudioFrames++;
		}
	}

	LeaveCriticalSection(&m_pushCs);
}

void CEasyRTMPDemoWnd::StopPushInternal(bool userInitiated, const wchar_t* reason)
{
	bool wasPushing = m_pushing;

	InterlockedExchange(&m_pushDesired, 0);

	EnterCriticalSection(&m_pushCs);
	if (NULL != m_pusher)
	{
		EasyRTMP_Release(m_pusher);
		m_pusher = NULL;
	}
	LeaveCriticalSection(&m_pushCs);

	InterlockedExchange(&m_pushConnected, 0);

	m_pushing = false;
	m_pushUiState = PUSH_UI_IDLE;
	m_sendFailCount = 0;

	if (wasPushing)
	{
		if (userInitiated)
		{
			OutputLog(L"推流已停止");
		}
		else if (NULL != reason && reason[0])
		{
			OutputLog(L"推流已停止: %ls", reason);
		}
	}

	if (!userInitiated && NULL != reason && reason[0])
	{
		SetStatusUi(PUSH_UI_IDLE, reason, RGB(245, 108, 108));
	}
	else
	{
		SetStatusUi(PUSH_UI_IDLE, L"未推流", RGB(130, 136, 148));
	}

	UpdateControlStates();
	UpdateStatsUi();
}
