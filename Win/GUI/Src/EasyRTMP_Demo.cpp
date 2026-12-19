/*
	Copyright (c) 2013-2026 EasyDarwin.ORG.  All rights reserved.
	Github: https://github.com/EasyDarwin
	WEChat: EasyDarwin
	Website: http://www.easydarwin.org
*/
#include "EasyRTMP_MainWnd.h"

#include <objbase.h>

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow)
{
	UNREFERENCED_PARAMETER(hPrevInstance);
	UNREFERENCED_PARAMETER(lpCmdLine);

	// 高 DPI 感知, 界面按系统 DPI 缩放
	SetProcessDPIAware();

	INITCOMMONCONTROLSEX initCtrls;
	initCtrls.dwSize = sizeof(initCtrls);
	initCtrls.dwICC = ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES;
	InitCommonControlsEx(&initCtrls);

	HRESULT hrCo = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

	CEasyRTMPDemoWnd mainWnd;
	if (!mainWnd.CreateMainWindow(hInstance, nCmdShow))
	{
		MessageBoxW(NULL, L"EasyRTMP推流演示 主窗口创建失败！", APP_NAME, MB_OK | MB_ICONERROR);
		if (SUCCEEDED(hrCo))
		{
			CoUninitialize();
		}
		return 1;
	}

	MSG msg;
	while (GetMessageW(&msg, NULL, 0, 0) > 0)
	{
		if (IsDialogMessageW(mainWnd.GetHwnd(), &msg))
		{
			continue;
		}
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	if (SUCCEEDED(hrCo))
	{
		CoUninitialize();
	}
	return (int)msg.wParam;
}
