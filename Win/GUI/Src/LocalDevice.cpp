/*
	Copyright (c) 2013-2026 EasyDarwin.ORG.  All rights reserved.
	Github: https://github.com/EasyDarwin
	WEChat: EasyDarwin
	Website: http://www.easydarwin.org
*/
#include "LocalDevice.h"

#include <initguid.h>
#include <dshow.h>
#include <string.h>

// ----------------------------------------------------------------------------
// AAC 编码器(libEasyAACEncoder.dll)
// ----------------------------------------------------------------------------
namespace {

typedef void* EasyAACEncoder_Handle;

enum AacLaw
{
	AAC_LAW_ULAW = 0,
	AAC_LAW_ALAW = 1,
	AAC_LAW_PCM16 = 2,
	AAC_LAW_G726 = 3
};

// 注意: 结构体必须使用默认对齐(pack(4)), 与 libEasyAACEncoder.dll 保持一致
// 若使用 pack(1) 会导致参数错位, 编码器静默无输出
// 与官方 InitParam 一致, 末尾带 G726 参数的 union(4 字节), 共 16 字节
#pragma pack(push, 4)
struct AacInitParam
{
	unsigned char ucAudioCodec;
	unsigned char ucAudioChannel;
	unsigned int  u32AudioSamplerate;
	unsigned int  u32PCMBitSize;
	unsigned int  u32G726RateBits;
};
#pragma pack(pop)

extern "C"
{
	typedef EasyAACEncoder_Handle (WINAPI *PFN_AacEncoderInit)(AacInitParam);
	typedef int (WINAPI *PFN_AacEncoderEncode)(EasyAACEncoder_Handle, unsigned char*, unsigned int, unsigned char*, unsigned int*);
	typedef void (WINAPI *PFN_AacEncoderRelease)(EasyAACEncoder_Handle);
}

struct AacEncoderApi
{
	HMODULE hDll;
	PFN_AacEncoderInit pInit;
	PFN_AacEncoderEncode pEncode;
	PFN_AacEncoderRelease pRelease;
	bool ok;

	AacEncoderApi() : hDll(NULL), pInit(NULL), pEncode(NULL), pRelease(NULL), ok(false)
	{
		hDll = LoadLibraryW(L"libEasyAACEncoder.dll");
		if (NULL == hDll)
		{
			return;
		}
		pInit = (PFN_AacEncoderInit)GetProcAddress(hDll, "Easy_AACEncoder_Init");
		pEncode = (PFN_AacEncoderEncode)GetProcAddress(hDll, "Easy_AACEncoder_Encode");
		pRelease = (PFN_AacEncoderRelease)GetProcAddress(hDll, "Easy_AACEncoder_Release");
		ok = (NULL != pInit && NULL != pEncode && NULL != pRelease);
	}
};

const AacEncoderApi& GetAacEncoderApi()
{
	static AacEncoderApi api;
	return api;
}

} // namespace

AacEncoder::AacEncoder()
{
	m_handle = NULL;
}

AacEncoder::~AacEncoder()
{
	Release();
}

bool AacEncoder::InitPcm16(unsigned int sampleRate)
{
	Release();
	const AacEncoderApi& api = GetAacEncoderApi();
	if (!api.ok)
	{
		return false;
	}
	AacInitParam param;
	memset(&param, 0, sizeof(param));
	// 重要: libEasyAACEncoder.dll 的 CreateDecodePcm 并未实现 Law_PCM16 分支,
	// 传 Law_PCM16 会被当作 G.711A 解码导致输出杂音; 故统一按 Law_ALaw 初始化,
	// 在 Encode 中把 PCM16 转为 A-law 后再送入编码器
	param.ucAudioCodec = AAC_LAW_ALAW;
	param.ucAudioChannel = 1;
	param.u32AudioSamplerate = sampleRate;
	param.u32PCMBitSize = 16;
	param.u32G726RateBits = 0;

	m_handle = api.pInit(param);
	return (NULL != m_handle);
}

int AacEncoder::Encode(const unsigned char* inBuf, unsigned int inLen, unsigned char* outBuf, unsigned int outCapacity, unsigned int* outLen)
{
	if (NULL == outLen)
	{
		return 0;
	}
	*outLen = 0;
	if (NULL == m_handle || NULL == inBuf || 0 == inLen || NULL == outBuf || 0 == outCapacity)
	{
		return 0;
	}
	const AacEncoderApi& api = GetAacEncoderApi();
	if (!api.ok)
	{
		return 0;
	}
	// 16bit PCM(小端, 单声道) -> G.711 A-law(每样本 1 字节)
	unsigned int samples = inLen / 2;
	if (0 == samples)
	{
		return 0;
	}
	m_alawBuf.resize(samples);
	for (unsigned int i = 0; i < samples; i++)
	{
		short s = (short)((unsigned short)inBuf[i * 2] | ((unsigned short)inBuf[i * 2 + 1] << 8));
		m_alawBuf[i] = LinearToALaw(s);
	}
	return api.pEncode(m_handle, &m_alawBuf[0], samples, outBuf, outLen);
}

void AacEncoder::Release()
{
	if (NULL != m_handle)
	{
		const AacEncoderApi& api = GetAacEncoderApi();
		if (api.ok)
		{
			api.pRelease(m_handle);
		}
		m_handle = NULL;
	}
}

// ----------------------------------------------------------------------------
// 摄像头枚举: DirectShow 视频输入设备
// ----------------------------------------------------------------------------
void EnumLocalVideoDevices(std::vector<std::wstring>& names)
{
	names.clear();

	ICreateDevEnum* pDevEnum = NULL;
	HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, IID_ICreateDevEnum, (void**)&pDevEnum);
	if (FAILED(hr) || NULL == pDevEnum)
	{
		return;
	}

	IEnumMoniker* pEnum = NULL;
	hr = pDevEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &pEnum, 0);
	if (SUCCEEDED(hr) && NULL != pEnum)
	{
		IMoniker* pMoniker = NULL;
		while (S_OK == pEnum->Next(1, &pMoniker, NULL))
		{
			IPropertyBag* pPropBag = NULL;
			hr = pMoniker->BindToStorage(0, 0, IID_IPropertyBag, (void**)&pPropBag);
			if (SUCCEEDED(hr) && NULL != pPropBag)
			{
				VARIANT var;
				VariantInit(&var);
				var.vt = VT_BSTR;
				hr = pPropBag->Read(L"FriendlyName", &var, 0);
				if (SUCCEEDED(hr) && NULL != var.bstrVal)
				{
					names.push_back(var.bstrVal);
				}
				VariantClear(&var);
				pPropBag->Release();
			}
			pMoniker->Release();
		}
		pEnum->Release();
	}

	pDevEnum->Release();
}

// ----------------------------------------------------------------------------
// 麦克风枚举: waveIn 录音设备
// ----------------------------------------------------------------------------
void EnumLocalAudioDevices(std::vector<std::wstring>& names)
{
	names.clear();

	UINT num = waveInGetNumDevs();
	for (UINT i = 0; i < num; i++)
	{
		WAVEINCAPSW caps;
		memset(&caps, 0, sizeof(caps));
		if (MMSYSERR_NOERROR == waveInGetDevCapsW(i, &caps, sizeof(caps)))
		{
			names.push_back(caps.szPname);
		}
	}
}

int FindDeviceIndex(const std::vector<std::wstring>& names, const std::wstring& name)
{
	if (name.empty())
	{
		return -1;
	}
	for (size_t i = 0; i < names.size(); i++)
	{
		if (0 == _wcsicmp(names[i].c_str(), name.c_str()))
		{
			return (int)i;
		}
	}
	return -1;
}

// ----------------------------------------------------------------------------
// G.711U(mu-law) 编码(ITU-T G.711 / Sun 参考实现)
// ----------------------------------------------------------------------------
unsigned char LinearToMuLaw(short pcm)
{
	static const int segEnd[8] = { 0xFF, 0x1FF, 0x3FF, 0x7FF, 0xFFF, 0x1FFF, 0x3FFF, 0x7FFF };

	int val = pcm;
	unsigned char mask = 0xFF;
	if (val < 0)
	{
		mask = 0x7F;
		val = -val;
		if (val > 32767)
		{
			val = 32767;
		}
	}
	if (val > 32635)
	{
		val = 32635;
	}
	val += 0x84;

	int seg = 0;
	for (seg = 0; seg < 8; seg++)
	{
		if (val <= segEnd[seg])
		{
			break;
		}
	}
	if (seg >= 8)
	{
		return (unsigned char)(0x7F ^ mask);
	}
	unsigned char uval = (unsigned char)((seg << 4) | ((val >> (seg + 3)) & 0x0F));
	return (unsigned char)(uval ^ mask);
}

// ----------------------------------------------------------------------------
// G.711A(A-law) 编码(ITU-T G.711 / Sun 参考实现)
// ----------------------------------------------------------------------------
unsigned char LinearToALaw(short pcm)
{
	static const int segEnd[8] = { 0x1F, 0x3F, 0x7F, 0xFF, 0x1FF, 0x3FF, 0x7FF, 0xFFF };

	int val = pcm;
	unsigned char mask = 0xD5;
	if (val < 0)
	{
		mask = 0x55;
		val = -val - 1;
	}
	val >>= 3;
	if (val > 0xFFF)
	{
		val = 0xFFF;
	}
	int seg = 0;
	for (seg = 0; seg < 8; seg++)
	{
		if (val <= segEnd[seg])
		{
			break;
		}
	}
	if (seg >= 8)
	{
		return (unsigned char)(0x7F ^ mask);
	}
	unsigned char aval = (unsigned char)(seg << 4);
	if (seg < 2)
	{
		aval |= (unsigned char)((val >> 1) & 0x0F);
	}
	else
	{
		aval |= (unsigned char)((val >> seg) & 0x0F);
	}
	return (unsigned char)(aval ^ mask);
}

// ----------------------------------------------------------------------------
// WaveInAudioCapture
// ----------------------------------------------------------------------------
WaveInAudioCapture::WaveInAudioCapture()
{
	m_event = NULL;
	m_callback = NULL;
	m_userPtr = NULL;
	m_stop = 0;
	m_running = 0;
	m_hwi = NULL;
	memset(m_headers, 0, sizeof(m_headers));
	memset(m_buffers, 0, sizeof(m_buffers));
	m_bufferSize = 0;
	m_callback = NULL;
	m_userPtr = NULL;
	memset(m_residual, 0, sizeof(m_residual));
	m_residualLen = 0;
}

WaveInAudioCapture::~WaveInAudioCapture()
{
	Stop();
}

void CALLBACK WaveInAudioCapture::WaveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2)
{
	UNREFERENCED_PARAMETER(hwi);
	UNREFERENCED_PARAMETER(dwParam2);
	if (WIM_DATA != uMsg)
	{
		return;
	}
	WaveInAudioCapture* pThis = (WaveInAudioCapture*)dwInstance;
	if (NULL == pThis || NULL == (WAVEHDR*)dwParam1)
	{
		return;
	}
	if (0 != pThis->m_stop)
	{
		return;
	}
	// 回调线程中完成 PCM 切片并交给上层(预览统计 / AAC 编码推流)
	pThis->OnBufferDone((WAVEHDR*)dwParam1);
}

void WaveInAudioCapture::OnBufferDone(WAVEHDR* hdr)
{
	DWORD bytes = hdr->dwBytesRecorded;
	if (0 == bytes || NULL == hdr->lpData)
	{
		return;
	}

	unsigned char pcm[1280 + 640];
	int total = 0;
	if (m_residualLen > 0)
	{
		memcpy(pcm, m_residual, (size_t)m_residualLen);
		total = m_residualLen;
		m_residualLen = 0;
	}
	DWORD copyLen = bytes;
	if (total + (int)copyLen > (int)sizeof(pcm))
	{
		copyLen = (DWORD)(sizeof(pcm) - total);
	}
	memcpy(pcm + total, hdr->lpData, copyLen);
	total += (int)copyLen;

	int frames = total / 320;	// 每 20ms = 320 字节 PCM
	int used = frames * 320;
	for (int f = 0; f < frames; f++)
	{
		if (NULL != m_callback && 0 == m_stop)
		{
			m_callback(m_userPtr, pcm + f * 320, 320, 8000, 1, 16);
		}
	}
	if (total > used)
	{
		m_residualLen = total - used;
		memcpy(m_residual, pcm + used, (size_t)m_residualLen);
	}

	// 必须把缓冲区重新提交给驱动, 否则缓冲区耗尽后 waveIn 不再产生回调
	if (0 == m_stop && NULL != m_hwi)
	{
		hdr->dwBytesRecorded = 0;
		hdr->dwFlags &= ~WHDR_DONE;
		waveInAddBuffer(m_hwi, hdr, sizeof(WAVEHDR));
	}
}

bool WaveInAudioCapture::Start(int deviceIndex, LocalAudioFrameCallback cb, void* userPtr)
{
	Stop();

	if (deviceIndex < 0)
	{
		return false;
	}
	m_callback = cb;
	m_userPtr = userPtr;
	m_residualLen = 0;
	InterlockedExchange(&m_stop, 0);
	m_bufferSize = 640;		// 8000Hz * 16bit * 1ch * 40ms / 1000

	WAVEFORMATEX wfx;
	memset(&wfx, 0, sizeof(wfx));
	wfx.wFormatTag = WAVE_FORMAT_PCM;
	wfx.nChannels = 1;
	wfx.nSamplesPerSec = 8000;
	wfx.wBitsPerSample = 16;
	wfx.nBlockAlign = (WORD)(wfx.nChannels * wfx.wBitsPerSample / 8);
	wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
	wfx.cbSize = 0;

	MMRESULT mr = waveInOpen(&m_hwi, (UINT_PTR)deviceIndex, &wfx, (DWORD_PTR)WaveInProc, (DWORD_PTR)this, CALLBACK_FUNCTION);
	if (MMSYSERR_NOERROR != mr || NULL == m_hwi)
	{
		m_hwi = NULL;
		return false;
	}

	for (int i = 0; i < BUFFER_COUNT; i++)
	{
		WAVEHDR* hdr = &m_headers[i];
		memset(hdr, 0, sizeof(WAVEHDR));
		hdr->lpData = (LPSTR)m_buffers[i];
		hdr->dwBufferLength = (DWORD)m_bufferSize;
		mr = waveInPrepareHeader(m_hwi, hdr, sizeof(WAVEHDR));
		if (MMSYSERR_NOERROR != mr)
		{
			// 回滚已准备的头
			for (int j = 0; j < i; j++)
			{
				waveInUnprepareHeader(m_hwi, &m_headers[j], sizeof(WAVEHDR));
			}
			waveInClose(m_hwi);
			m_hwi = NULL;
			return false;
		}
		mr = waveInAddBuffer(m_hwi, hdr, sizeof(WAVEHDR));
		if (MMSYSERR_NOERROR != mr)
		{
			for (int j = 0; j <= i; j++)
			{
				waveInUnprepareHeader(m_hwi, &m_headers[j], sizeof(WAVEHDR));
			}
			waveInClose(m_hwi);
			m_hwi = NULL;
			return false;
		}
	}

	mr = waveInStart(m_hwi);
	if (MMSYSERR_NOERROR != mr)
	{
		waveInReset(m_hwi);
		for (int j = 0; j < BUFFER_COUNT; j++)
		{
			waveInUnprepareHeader(m_hwi, &m_headers[j], sizeof(WAVEHDR));
		}
		waveInClose(m_hwi);
		m_hwi = NULL;
		return false;
	}

	InterlockedExchange(&m_running, 1);
	return true;
}

void WaveInAudioCapture::Stop()
{
	InterlockedExchange(&m_stop, 1);
	InterlockedExchange(&m_running, 0);

	if (NULL != m_hwi)
	{
		waveInStop(m_hwi);
		waveInReset(m_hwi);
		for (int i = 0; i < BUFFER_COUNT; i++)
		{
			if (0 != (m_headers[i].dwFlags & WHDR_PREPARED))
			{
				waveInUnprepareHeader(m_hwi, &m_headers[i], sizeof(WAVEHDR));
			}
			memset(&m_headers[i], 0, sizeof(WAVEHDR));
		}
		waveInClose(m_hwi);
		m_hwi = NULL;
	}

	m_callback = NULL;
	m_userPtr = NULL;
	m_residualLen = 0;
}
