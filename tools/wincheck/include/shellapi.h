#pragma once
#include <windows.h>
__declspec(dllimport) LPWSTR *WINAPI CommandLineToArgvW(LPCWSTR, int *);
__declspec(dllimport) HINSTANCE WINAPI ShellExecuteA(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT);
#define SW_HIDE 0
#define SW_SHOWNORMAL 1
