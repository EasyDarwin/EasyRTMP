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
#include <mmsystem.h>

#include <string>
#include <vector>

// ============================================================================
// 本地音视频设备(USB Camera / Microphone)
// ============================================================================

// 枚举本地摄像头(DirectShow 视频输入设备)的 FriendlyName
void EnumLocalVideoDevices(std::vector<std::wstring>& names);

// 枚举本地麦克风(waveIn 录音设备)的名称
void EnumLocalAudioDevices(std::vector<std::wstring>& names);

// 在设备列表中找到与名称匹配的索引(找不到返回 -1)
int FindDeviceIndex(const std::vector<std::wstring>& names, const std::wstring& name);

// G.711U(mu-law) 编码: 16bit PCM -> 8bit mu-law
unsigned char LinearToMuLaw(short pcm);

// G.711A(A-law) 编码: 16bit PCM -> 8bit A-law
unsigned char LinearToALaw(short pcm);

// ============================================================================
// AAC 编码器(libEasyAACEncoder.dll): PCM16 -> AAC(ADTS)
// libeasyrtmp 推流仅支持 AAC 音频, 故本地麦克风采集后需转码为 AAC
// 注意: libEasyAACEncoder.dll 并不真正支持 Law_PCM16(内部会落入 G.711A 解码分支),
//       因此这里先在本地把 PCM16 转为 G.711A, 再以 Law_ALaw 方式送入编码器
// ============================================================================
class AacEncoder
{
public:
	AacEncoder();
	~AacEncoder();

	// 使用 16bit PCM 输入创建编码器(sampleRate: 8000), Encode 时内部转 G.711A 后编码
	bool InitPcm16(unsigned int sampleRate);

	// 输入 16bit PCM 数据并编码, 输出 AAC(ADTS) 数据(返回写入 outLen 的字节数, 0 表示本次无输出)
	int Encode(const unsigned char* inBuf, unsigned int inLen, unsigned char* outBuf, unsigned int outCapacity, unsigned int* outLen);

	void Release();

private:
	void* m_handle;
	std::vector<unsigned char> m_alawBuf;	// PCM16 -> A-law 转换缓冲
};

// ============================================================================
// 麦克风采集(waveIn): 采集 PCM 8000Hz / 16bit / 单声道
// 回调输出 20ms 一帧的原始 PCM(320 字节), 由上层转码为 AAC 后推流
// ============================================================================
typedef void (CALLBACK *LocalAudioFrameCallback)(void* userPtr, const unsigned char* pcm, int len, unsigned int sampleRate, unsigned int channels, unsigned int bitsPerSample);

class WaveInAudioCapture
{
public:
	WaveInAudioCapture();
	~WaveInAudioCapture();

	// 打开指定录音设备并开始采集(deviceIndex 为 waveIn 设备索引)
	bool Start(int deviceIndex, LocalAudioFrameCallback cb, void* userPtr);

	// 停止采集并释放资源(可在任意线程调用)
	void Stop();

	bool IsRunning() const { return m_running; }

private:
	enum { BUFFER_COUNT = 8 };

	static void CALLBACK WaveInProc(HWAVEIN hwi, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2);
	void OnBufferDone(WAVEHDR* hdr);

	HANDLE m_event;
	volatile LONG m_stop;
	volatile LONG m_running;
	HWAVEIN m_hwi;
	WAVEHDR m_headers[BUFFER_COUNT];
	unsigned char m_buffers[BUFFER_COUNT][640];	// 每块 40ms 的 16bit PCM = 8000 * 2 * 0.04 = 640 字节
	int m_bufferSize;
	LocalAudioFrameCallback m_callback;
	void* m_userPtr;

	// 不足一帧的残留 PCM 数据
	unsigned char m_residual[640];
	int m_residualLen;
};
