#pragma once
#include <corecrt.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <excpt.h>
#define WINAPI __stdcall
#define CALLBACK __stdcall
#define APIENTRY WINAPI
#define VOID void
#define CONST const
#define TRUE 1
#define FALSE 0
/* nomes comuns que o windows.h de verdade toma: aqui de proposito, para o choque aparecer */
#define far
#define near
#define IN
#define OUT
#define OPTIONAL
#define ERROR 0
#define DELETE 0x00010000L
#define NO_ERROR 0L
#ifndef WIN32_LEAN_AND_MEAN
#define small char
#define hyper __int64
#define interface struct
#endif
#define ABSOLUTE 1
#define RELATIVE 2
#define TRANSPARENT 1
#define OPAQUE 2
#define ALTERNATE 1
#define WINDING 2
#define DIFFERENCE 11
#define PASSTHROUGH 19
#define THIS void
#define STRICT 1
#define EXCEPTION_EXECUTE_HANDLER 1
#define SendMessage SendMessageA
#define CreateFile CreateFileA
#define GetObject GetObjectA
#define CreateWindow CreateWindowA
#define DrawText DrawTextA
#define GetMessage GetMessageA
#define CreateProcess CreateProcessA
#define FindText FindTextA
#define ReplaceText ReplaceTextA
#define LoadImage LoadImageA
#define GetUserName GetUserNameA
#define Yield()
typedef int BOOL; typedef unsigned char BYTE, UCHAR, BOOLEAN; typedef unsigned short WORD, USHORT, WCHAR_; typedef unsigned long DWORD, ULONG; typedef long LONG; typedef unsigned int UINT; typedef int INT; typedef short SHORT; typedef char CHAR; typedef float FLOAT; typedef __int64 LONGLONG, LONG64, INT64; typedef unsigned __int64 ULONGLONG, ULONG64, DWORD64, UINT64; typedef wchar_t WCHAR; typedef unsigned int UINT32; typedef int INT32;
typedef void *PVOID, *LPVOID, *HANDLE; typedef const void *LPCVOID; typedef char *LPSTR, *PSTR; typedef const char *LPCSTR, *PCSTR; typedef wchar_t *LPWSTR, *PWSTR; typedef const wchar_t *LPCWSTR, *PCWSTR; typedef DWORD *LPDWORD, *PDWORD; typedef BOOL *LPBOOL, *PBOOL; typedef LONG *LPLONG, *PLONG; typedef BYTE *LPBYTE, *PBYTE; typedef WORD *LPWORD; typedef HANDLE *PHANDLE, *LPHANDLE;
typedef unsigned __int64 ULONG_PTR, DWORD_PTR, SIZE_T, UINT_PTR; typedef __int64 LONG_PTR, INT_PTR, SSIZE_T; typedef DWORD_PTR *PDWORD_PTR; typedef LONG HRESULT; typedef LONG NTSTATUS; typedef DWORD ACCESS_MASK, COLORREF, LCID; typedef WORD ATOM;
#define DECLARE_HANDLE(n) struct n##__ { int unused; }; typedef struct n##__ *n
DECLARE_HANDLE(HINSTANCE); DECLARE_HANDLE(HWND); DECLARE_HANDLE(HKEY); DECLARE_HANDLE(HDC); DECLARE_HANDLE(HICON); DECLARE_HANDLE(HMENU); typedef HINSTANCE HMODULE; typedef HANDLE HGLOBAL, HLOCAL;
typedef INT_PTR(WINAPI *FARPROC)();
typedef union { struct { DWORD LowPart; LONG HighPart; }; struct { DWORD LowPart; LONG HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef union { struct { DWORD LowPart, HighPart; }; struct { DWORD LowPart, HighPart; } u; ULONGLONG QuadPart; } ULARGE_INTEGER, *PULARGE_INTEGER;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *LPFILETIME; typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME, *LPSYSTEMTIME;
typedef struct { DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle; } SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct { DWORD cb; LPSTR lpReserved, lpDesktop, lpTitle; DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags; WORD wShowWindow, cbReserved2; LPBYTE lpReserved2; HANDLE hStdInput, hStdOutput, hStdError; } STARTUPINFOA, *LPSTARTUPINFOA;
typedef struct { DWORD cb; LPWSTR lpReserved, lpDesktop, lpTitle; DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags; WORD wShowWindow, cbReserved2; LPBYTE lpReserved2; HANDLE hStdInput, hStdOutput, hStdError; } STARTUPINFOW, *LPSTARTUPINFOW;
typedef struct { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; } PROCESS_INFORMATION, *LPPROCESS_INFORMATION;
typedef struct { ULONG_PTR Internal, InternalHigh; union { struct { DWORD Offset, OffsetHigh; }; PVOID Pointer; }; HANDLE hEvent; } OVERLAPPED, *LPOVERLAPPED;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1; CHAR cFileName[260], cAlternateFileName[14]; } WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow; } BY_HANDLE_FILE_INFORMATION, *LPBY_HANDLE_FILE_INFORMATION;
typedef enum { GetFileExInfoStandard } GET_FILEEX_INFO_LEVELS;
typedef struct { DWORD dwLength, dwMemoryLoad; ULONGLONG ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual; } MEMORYSTATUSEX, *LPMEMORYSTATUSEX;
typedef struct { union { DWORD dwOemId; struct { WORD wProcessorArchitecture, wReserved; }; }; DWORD dwPageSize; LPVOID lpMinimumApplicationAddress, lpMaximumApplicationAddress; DWORD_PTR dwActiveProcessorMask; DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity; WORD wProcessorLevel, wProcessorRevision; } SYSTEM_INFO, *LPSYSTEM_INFO;
typedef struct { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; CHAR szCSDVersion[128]; } OSVERSIONINFOA;
typedef enum { RelationProcessorCore, RelationNumaNode, RelationCache, RelationProcessorPackage, RelationGroup, RelationAll = 0xffff } LOGICAL_PROCESSOR_RELATIONSHIP; typedef enum { CacheUnified, CacheInstruction, CacheData, CacheTrace } PROCESSOR_CACHE_TYPE;
typedef struct { BYTE Level, Associativity; WORD LineSize; DWORD Size; PROCESSOR_CACHE_TYPE Type; } CACHE_DESCRIPTOR;
typedef struct { ULONG_PTR ProcessorMask; LOGICAL_PROCESSOR_RELATIONSHIP Relationship; union { struct { BYTE Flags; } ProcessorCore; struct { DWORD NodeNumber; } NumaNode; CACHE_DESCRIPTOR Cache; ULONGLONG Reserved[2]; }; } SYSTEM_LOGICAL_PROCESSOR_INFORMATION, *PSYSTEM_LOGICAL_PROCESSOR_INFORMATION;
typedef struct { PVOID VirtualAddress; SIZE_T NumberOfBytes; } WIN32_MEMORY_RANGE_ENTRY, *PWIN32_MEMORY_RANGE_ENTRY;
typedef struct { PVOID Ptr; } SRWLOCK, *PSRWLOCK; typedef struct { PVOID Ptr; } CONDITION_VARIABLE, *PCONDITION_VARIABLE; typedef union { PVOID Ptr; } INIT_ONCE, *PINIT_ONCE; typedef struct { PVOID DebugInfo; LONG LockCount, RecursionCount; HANDLE OwningThread, LockSemaphore; ULONG_PTR SpinCount; } CRITICAL_SECTION, *LPCRITICAL_SECTION;
#define SRWLOCK_INIT {0}
#define CONDITION_VARIABLE_INIT {0}
#define INIT_ONCE_STATIC_INIT {0}
typedef struct { LONGLONG PerProcessUserTimeLimit_, PerJobUserTimeLimit_; DWORD LimitFlags; SIZE_T MinimumWorkingSetSize, MaximumWorkingSetSize; DWORD ActiveProcessLimit; ULONG_PTR Affinity; DWORD PriorityClass, SchedulingClass; } JOBOBJECT_BASIC_LIMIT_INFORMATION;
typedef struct { ULONGLONG ReadOperationCount, WriteOperationCount, OtherOperationCount, ReadTransferCount, WriteTransferCount, OtherTransferCount; } IO_COUNTERS;
typedef struct { JOBOBJECT_BASIC_LIMIT_INFORMATION BasicLimitInformation; IO_COUNTERS IoInfo; SIZE_T ProcessMemoryLimit, JobMemoryLimit, PeakProcessMemoryUsed, PeakJobMemoryUsed; } JOBOBJECT_EXTENDED_LIMIT_INFORMATION;
typedef struct { LARGE_INTEGER TotalUserTime, TotalKernelTime, ThisPeriodTotalUserTime, ThisPeriodTotalKernelTime; DWORD TotalPageFaultCount, TotalProcesses, ActiveProcesses, TotalTerminatedProcesses; } JOBOBJECT_BASIC_ACCOUNTING_INFORMATION;
#define FILE_APPEND_DATA 0x0004
typedef enum { JobObjectBasicAccountingInformation = 1, JobObjectBasicLimitInformation = 2, JobObjectExtendedLimitInformation = 9 } JOBOBJECTINFOCLASS;
typedef struct { SHORT X, Y; } COORD; typedef struct { SHORT Left, Top, Right, Bottom; } SMALL_RECT; typedef struct { COORD dwSize, dwCursorPosition; WORD wAttributes; SMALL_RECT srWindow; COORD dwMaximumWindowSize; } CONSOLE_SCREEN_BUFFER_INFO, *PCONSOLE_SCREEN_BUFFER_INFO;
typedef DWORD(WINAPI *LPTHREAD_START_ROUTINE)(LPVOID); typedef BOOL(WINAPI *PHANDLER_ROUTINE)(DWORD); typedef BOOL(CALLBACK *PINIT_ONCE_FN)(PINIT_ONCE, PVOID, PVOID *);
#define INFINITE 0xFFFFFFFF
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define MAX_PATH 260
#define FILE_ATTRIBUTE_READONLY 1
#define FILE_ATTRIBUTE_HIDDEN 2
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_TEMPORARY 0x100
#define FILE_ATTRIBUTE_REPARSE_POINT 0x400
#define FILE_FLAG_BACKUP_SEMANTICS 0x02000000
#define FILE_FLAG_OVERLAPPED 0x40000000
#define FILE_FLAG_NO_BUFFERING 0x20000000
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000
#define FILE_FLAG_RANDOM_ACCESS 0x10000000
#define FILE_FLAG_OPEN_REPARSE_POINT 0x00200000
#define FILE_FLAG_DELETE_ON_CLOSE 0x04000000
#define GENERIC_READ 0x80000000L
#define GENERIC_WRITE 0x40000000L
#define SYNCHRONIZE 0x00100000L
#define FILE_READ_ATTRIBUTES 0x80
#define FILE_LIST_DIRECTORY 1
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define FILE_SHARE_DELETE 4
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define PAGE_READONLY 2
#define PAGE_READWRITE 4
#define PAGE_WRITECOPY 8
#define PAGE_EXECUTE_READ 0x20
#define FILE_MAP_COPY 1
#define FILE_MAP_WRITE 2
#define FILE_MAP_READ 4
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_COPY_ALLOWED 2
#define MOVEFILE_WRITE_THROUGH 8
#define LOCKFILE_FAIL_IMMEDIATELY 1
#define LOCKFILE_EXCLUSIVE_LOCK 2
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258L
#define WAIT_FAILED 0xFFFFFFFF
#define STILL_ACTIVE 259
#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 4
#define ENABLE_VIRTUAL_TERMINAL_INPUT 0x200
#define ENABLE_LINE_INPUT 2
#define ENABLE_ECHO_INPUT 4
#define ENABLE_PROCESSED_INPUT 1
#define CP_ACP 0
#define CP_UTF8 65001
#define STARTF_USESHOWWINDOW 1
#define STARTF_USESTDHANDLES 0x100
#define CREATE_SUSPENDED 4
#define CREATE_NEW_PROCESS_GROUP 0x200
#define CREATE_NO_WINDOW 0x08000000
#define CREATE_BREAKAWAY_FROM_JOB 0x01000000
#define DETACHED_PROCESS 8
#define NORMAL_PRIORITY_CLASS 0x20
#define BELOW_NORMAL_PRIORITY_CLASS 0x4000
#define IDLE_PRIORITY_CLASS 0x40
#define HANDLE_FLAG_INHERIT 1
#define PROCESS_TERMINATE 1
#define PROCESS_QUERY_LIMITED_INFORMATION 0x1000
#define JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE 0x2000
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_HIGHEST 2
#define THREAD_PRIORITY_LOWEST (-2)
#define ERROR_SUCCESS 0L
#define ERROR_FILE_NOT_FOUND 2L
#define ERROR_PATH_NOT_FOUND 3L
#define ERROR_ACCESS_DENIED 5L
#define ERROR_SHARING_VIOLATION 32L
#define ERROR_LOCK_VIOLATION 33L
#define ERROR_FILE_EXISTS 80L
#define ERROR_BROKEN_PIPE 109L
#define ERROR_ALREADY_EXISTS 183L
#define ERROR_MORE_DATA 234L
#define HKEY_CURRENT_USER ((HKEY)(ULONG_PTR)0x80000001)
#define HKEY_LOCAL_MACHINE ((HKEY)(ULONG_PTR)0x80000002)
#define KEY_READ 0x20019
#define KEY_WOW64_64KEY 0x0100
#define KEY_WOW64_32KEY 0x0200
#define REG_SZ 1
#define REG_EXPAND_SZ 2
#define ERROR_IO_PENDING 997L
#define ERROR_TIMEOUT 1460L
#define CTRL_C_EVENT 0
#define CTRL_BREAK_EVENT 1
#define DUPLICATE_SAME_ACCESS 2
#define FORMAT_MESSAGE_FROM_SYSTEM 0x1000
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x200
#define FILE_TYPE_DISK 1
#define FILE_TYPE_CHAR 2
#define FILE_TYPE_PIPE 3
#define SYMBOLIC_LINK_FLAG_DIRECTORY 1
#define FILE_NOTIFY_CHANGE_FILE_NAME 1
#define FILE_NOTIFY_CHANGE_DIR_NAME 2
#define FILE_NOTIFY_CHANGE_SIZE 8
#define FILE_NOTIFY_CHANGE_LAST_WRITE 0x10
#define W(r) __declspec(dllimport) r WINAPI
W(DWORD) GetLastError(void); W(void) SetLastError(DWORD); W(BOOL) CloseHandle(HANDLE); W(void) Sleep(DWORD); W(BOOL) SwitchToThread(void);
W(HANDLE) CreateFileA(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); W(HANDLE) CreateFileW(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE); W(BOOL) ReadFile(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED); W(BOOL) WriteFile(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED); W(BOOL) FlushFileBuffers(HANDLE); W(BOOL) SetEndOfFile(HANDLE); W(BOOL) SetFilePointerEx(HANDLE, LARGE_INTEGER, PLARGE_INTEGER, DWORD); W(BOOL) GetFileSizeEx(HANDLE, PLARGE_INTEGER); W(DWORD) GetFileType(HANDLE); W(BOOL) GetOverlappedResult(HANDLE, LPOVERLAPPED, LPDWORD, BOOL); W(BOOL) CancelIo(HANDLE);
W(HANDLE) CreateFileMappingA(HANDLE, LPSECURITY_ATTRIBUTES, DWORD, DWORD, DWORD, LPCSTR); W(HANDLE) CreateFileMappingW(HANDLE, LPSECURITY_ATTRIBUTES, DWORD, DWORD, DWORD, LPCWSTR); W(LPVOID) MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, SIZE_T); W(BOOL) UnmapViewOfFile(LPCVOID); W(BOOL) FlushViewOfFile(LPCVOID, SIZE_T); W(BOOL) PrefetchVirtualMemory(HANDLE, ULONG_PTR, PWIN32_MEMORY_RANGE_ENTRY, ULONG); W(LPVOID) VirtualAlloc(LPVOID, SIZE_T, DWORD, DWORD); W(BOOL) VirtualFree(LPVOID, SIZE_T, DWORD); W(BOOL) VirtualLock(LPVOID, SIZE_T); W(BOOL) VirtualUnlock(LPVOID, SIZE_T); W(BOOL) VirtualProtect(LPVOID, SIZE_T, DWORD, PDWORD); W(BOOL) SetProcessWorkingSetSize(HANDLE, SIZE_T, SIZE_T);
W(BOOL) LockFileEx(HANDLE, DWORD, DWORD, DWORD, DWORD, LPOVERLAPPED); W(BOOL) UnlockFileEx(HANDLE, DWORD, DWORD, DWORD, LPOVERLAPPED); W(BOOL) MoveFileExA(LPCSTR, LPCSTR, DWORD); W(BOOL) DeleteFileA(LPCSTR); W(BOOL) CopyFileA(LPCSTR, LPCSTR, BOOL); W(BOOL) CreateDirectoryA(LPCSTR, LPSECURITY_ATTRIBUTES); W(BOOL) RemoveDirectoryA(LPCSTR); W(DWORD) GetFileAttributesA(LPCSTR); W(BOOL) SetFileAttributesA(LPCSTR, DWORD); W(BOOL) GetFileAttributesExA(LPCSTR, GET_FILEEX_INFO_LEVELS, LPVOID); W(BOOL) GetFileInformationByHandle(HANDLE, LPBY_HANDLE_FILE_INFORMATION); W(DWORD) GetFinalPathNameByHandleA(HANDLE, LPSTR, DWORD, DWORD); W(DWORD) GetFullPathNameA(LPCSTR, DWORD, LPSTR, LPSTR *); W(DWORD) GetTempPathA(DWORD, LPSTR); W(DWORD) GetLongPathNameA(LPCSTR, LPSTR, DWORD); W(BOOLEAN) CreateSymbolicLinkA(LPCSTR, LPCSTR, DWORD); W(BOOL) CreateHardLinkA(LPCSTR, LPCSTR, LPSECURITY_ATTRIBUTES); W(BOOL) GetDiskFreeSpaceExA(LPCSTR, PULARGE_INTEGER, PULARGE_INTEGER, PULARGE_INTEGER); W(BOOL) SetFileTime(HANDLE, const FILETIME *, const FILETIME *, const FILETIME *); W(BOOL) GetFileTime(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME);
W(HANDLE) FindFirstFileA(LPCSTR, LPWIN32_FIND_DATAA); W(BOOL) FindNextFileA(HANDLE, LPWIN32_FIND_DATAA); W(BOOL) FindClose(HANDLE); W(HANDLE) FindFirstChangeNotificationA(LPCSTR, BOOL, DWORD); W(BOOL) FindNextChangeNotification(HANDLE); W(BOOL) FindCloseChangeNotification(HANDLE); W(BOOL) ReadDirectoryChangesW(HANDLE, LPVOID, DWORD, BOOL, DWORD, LPDWORD, LPOVERLAPPED, void *);
W(BOOL) CreateProcessA(LPCSTR, LPSTR, LPSECURITY_ATTRIBUTES, LPSECURITY_ATTRIBUTES, BOOL, DWORD, LPVOID, LPCSTR, LPSTARTUPINFOA, LPPROCESS_INFORMATION); W(BOOL) TerminateProcess(HANDLE, UINT); W(BOOL) GetExitCodeProcess(HANDLE, LPDWORD); W(HANDLE) OpenProcess(DWORD, BOOL, DWORD); W(HANDLE) GetCurrentProcess(void); W(DWORD) GetCurrentProcessId(void); W(HANDLE) GetCurrentThread(void); W(DWORD) GetCurrentThreadId(void); W(DWORD) GetProcessId(HANDLE); W(BOOL) SetPriorityClass(HANDLE, DWORD); W(BOOL) GenerateConsoleCtrlEvent(DWORD, DWORD); W(BOOL) SetConsoleCtrlHandler(PHANDLER_ROUTINE, BOOL); W(DWORD) ResumeThread(HANDLE);
W(BOOL) GetProcessIoCounters(HANDLE, IO_COUNTERS *); W(BOOL) QueryFullProcessImageNameA(HANDLE, DWORD, LPSTR, PDWORD);
W(HANDLE) CreateJobObjectA(LPSECURITY_ATTRIBUTES, LPCSTR); W(BOOL) AssignProcessToJobObject(HANDLE, HANDLE); W(BOOL) SetInformationJobObject(HANDLE, JOBOBJECTINFOCLASS, LPVOID, DWORD); W(BOOL) QueryInformationJobObject(HANDLE, JOBOBJECTINFOCLASS, LPVOID, DWORD, LPDWORD); W(BOOL) ReadConsoleW(HANDLE, LPVOID, DWORD, LPDWORD, LPVOID); W(BOOL) TerminateJobObject(HANDLE, UINT);
W(HANDLE) CreateThread(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD); W(BOOL) SetThreadPriority(HANDLE, int); W(DWORD_PTR) SetThreadAffinityMask(HANDLE, DWORD_PTR); W(BOOL) GetThreadTimes(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME, LPFILETIME); W(BOOL) GetProcessTimes(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME, LPFILETIME); W(DWORD) WaitForSingleObject(HANDLE, DWORD); W(DWORD) WaitForMultipleObjects(DWORD, const HANDLE *, BOOL, DWORD); W(HANDLE) CreateMutexA(LPSECURITY_ATTRIBUTES, BOOL, LPCSTR); W(BOOL) ReleaseMutex(HANDLE); W(HANDLE) CreateEventA(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCSTR); W(BOOL) SetEvent(HANDLE); W(BOOL) ResetEvent(HANDLE);
W(void) AcquireSRWLockExclusive(PSRWLOCK); W(void) ReleaseSRWLockExclusive(PSRWLOCK); W(BOOLEAN) TryAcquireSRWLockExclusive(PSRWLOCK); W(void) InitializeSRWLock(PSRWLOCK); W(void) InitializeConditionVariable(PCONDITION_VARIABLE); W(BOOL) SleepConditionVariableSRW(PCONDITION_VARIABLE, PSRWLOCK, DWORD, ULONG); W(BOOL) SleepConditionVariableCS(PCONDITION_VARIABLE, LPCRITICAL_SECTION, DWORD); W(void) WakeConditionVariable(PCONDITION_VARIABLE); W(void) WakeAllConditionVariable(PCONDITION_VARIABLE); W(void) InitializeCriticalSection(LPCRITICAL_SECTION); W(void) EnterCriticalSection(LPCRITICAL_SECTION); W(BOOL) TryEnterCriticalSection(LPCRITICAL_SECTION); W(void) LeaveCriticalSection(LPCRITICAL_SECTION); W(void) DeleteCriticalSection(LPCRITICAL_SECTION); W(BOOL) InitOnceExecuteOnce(PINIT_ONCE, PINIT_ONCE_FN, PVOID, LPVOID *); W(BOOL) WaitOnAddress(volatile VOID *, PVOID, SIZE_T, DWORD); W(void) WakeByAddressAll(PVOID); W(void) WakeByAddressSingle(PVOID);
W(BOOL) CreatePipe(PHANDLE, PHANDLE, LPSECURITY_ATTRIBUTES, DWORD); W(BOOL) PeekNamedPipe(HANDLE, LPVOID, DWORD, LPDWORD, LPDWORD, LPDWORD); W(BOOL) SetHandleInformation(HANDLE, DWORD, DWORD); W(BOOL) DuplicateHandle(HANDLE, HANDLE, HANDLE, LPHANDLE, DWORD, BOOL, DWORD); W(HANDLE) GetStdHandle(DWORD); W(BOOL) SetStdHandle(DWORD, HANDLE); W(BOOL) SetNamedPipeHandleState(HANDLE, LPDWORD, LPDWORD, LPDWORD);
W(BOOL) GetConsoleMode(HANDLE, LPDWORD); W(BOOL) SetConsoleMode(HANDLE, DWORD); W(BOOL) SetConsoleOutputCP(UINT); W(BOOL) SetConsoleCP(UINT); W(BOOL) GetConsoleScreenBufferInfo(HANDLE, PCONSOLE_SCREEN_BUFFER_INFO); W(BOOL) SetEnvironmentVariableA(LPCSTR, LPCSTR); W(DWORD) GetEnvironmentVariableA(LPCSTR, LPSTR, DWORD); W(LPSTR) GetCommandLineA(void); W(LPWSTR) GetCommandLineW(void); W(LPSTR) GetEnvironmentStringsA(void);
W(BOOL) QueryPerformanceCounter(LARGE_INTEGER *); W(BOOL) QueryPerformanceFrequency(LARGE_INTEGER *); W(DWORD) GetTickCount(void); W(ULONGLONG) GetTickCount64(void); W(void) GetSystemTimeAsFileTime(LPFILETIME); W(void) GetSystemTimePreciseAsFileTime(LPFILETIME); W(void) GetLocalTime(LPSYSTEMTIME);
W(BOOL) GlobalMemoryStatusEx(LPMEMORYSTATUSEX); W(void) GetSystemInfo(LPSYSTEM_INFO); W(void) GetNativeSystemInfo(LPSYSTEM_INFO); W(BOOL) GetLogicalProcessorInformation(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION, PDWORD); W(DWORD) GetModuleFileNameA(HMODULE, LPSTR, DWORD); W(HMODULE) GetModuleHandleA(LPCSTR); W(HMODULE) LoadLibraryA(LPCSTR); W(BOOL) FreeLibrary(HMODULE); W(FARPROC) GetProcAddress(HMODULE, LPCSTR); W(BOOL) GetComputerNameA(LPSTR, LPDWORD); W(DWORD) FormatMessageA(DWORD, LPCVOID, DWORD, DWORD, LPSTR, DWORD, va_list *); W(HLOCAL) LocalFree(HLOCAL); W(DWORD) SearchPathA(LPCSTR, LPCSTR, LPCSTR, DWORD, LPSTR, LPSTR *);
W(UINT) GetDriveTypeA(LPCSTR); W(int) MultiByteToWideChar(UINT, DWORD, LPCSTR, int, LPWSTR, int); W(int) WideCharToMultiByte(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL); W(BOOL) Beep(DWORD, DWORD); W(BOOL) MessageBeep(UINT); W(BOOL) IsDebuggerPresent(void);
W(LONG) RegOpenKeyExA(HKEY, LPCSTR, DWORD, DWORD, HKEY *); W(LONG) RegEnumValueA(HKEY, DWORD, LPSTR, LPDWORD, LPDWORD, LPDWORD, BYTE *, LPDWORD); W(LONG) RegCloseKey(HKEY);
/* nomes de gdi, user e winbase que chocam com nomes curtos */
W(BOOL) Rectangle(HDC, int, int, int, int); W(BOOL) Ellipse(HDC, int, int, int, int); W(BOOL) Arc(HDC, int, int, int, int, int, int, int, int); W(BOOL) LineTo(HDC, int, int);
#undef W
LONG InterlockedIncrement(LONG volatile *); LONG InterlockedDecrement(LONG volatile *); LONG InterlockedExchange(LONG volatile *, LONG); LONG InterlockedExchangeAdd(LONG volatile *, LONG); LONG InterlockedCompareExchange(LONG volatile *, LONG, LONG); LONG64 InterlockedExchangeAdd64(LONG64 volatile *, LONG64); LONG64 InterlockedIncrement64(LONG64 volatile *); LONG64 InterlockedCompareExchange64(LONG64 volatile *, LONG64, LONG64);
#define YieldProcessor() __builtin_ia32_pause()
#define MemoryBarrier() __sync_synchronize()
#define ZeroMemory(p, n) memset((p), 0, (n))
