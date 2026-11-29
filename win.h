#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef _WIN32
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <winhttp.h>
#include <wincred.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
typedef DWORD D; typedef WORD U; typedef BOOL B; typedef WPARAM UP; typedef LPARAM IP;
typedef void *H; typedef WCHAR W; typedef LPCWSTR S;
#define HKCU HKEY_CURRENT_USER
typedef HWND GUIWINDOW; typedef UINT GUIMESSAGE;
typedef HKEY REGHANDLE; typedef HWAVEIN MICROPHONE; typedef WINHTTP_WEB_SOCKET_BUFFER_TYPE FRAME_TYPE;
typedef WNDCLASSW CLASS; typedef GUITHREADINFO FOCUS; typedef MONITORINFO MONITOR;
typedef CREDENTIALW CRED; typedef WAVEFORMATEX WAVEFMT; typedef CRITICAL_SECTION LOCK;
#else
typedef uint32_t D; typedef uint16_t U; typedef int B; typedef uintptr_t UP; typedef intptr_t IP;
typedef void *H; typedef __WCHAR_TYPE__ W; typedef const W *S;
typedef H GUIWINDOW; typedef D GUIMESSAGE;
typedef H REGHANDLE; typedef H MICROPHONE; typedef int FRAME_TYPE;
typedef struct {int x,y;} POINT;
typedef struct {int left,top,right,bottom;} RECT;
typedef struct {H hwnd;D message;UP w;IP l;D time;POINT pt;D priv;} MSG;
typedef IP (*Proc)(H,D,UP,IP);
typedef struct {D style;Proc lpfnWndProc;int classExtra,windowExtra;H hInstance,hIcon,hCursor,hbrBackground;S menu,lpszClassName;} CLASS;
typedef struct {D cbSize,flags; H hwndActive,hwndFocus,capture,menu,move,caret; RECT rc;} FOCUS;
typedef struct {D cbSize;RECT monitor,rcWork;D flags;} MONITOR;
typedef struct {D type; union {struct {U wVk,scan;D dwFlags,time;UP info;} ki;unsigned char padding[32];};} INPUT;
typedef struct {D flags,Type;W *TargetName,*comment;uint64_t written;D CredentialBlobSize;unsigned char *CredentialBlob;D Persist,attributes;H attribute;W *alias,*UserName;} CRED;
typedef struct {U tag,channels;D rate,avg;U align,bits,extra;} WAVEFMT;
typedef struct {char *lpData;D dwBufferLength,dwBytesRecorded;UP user;D dwFlags,loops;H next;UP reserved;} WAVEHDR;
typedef struct {uint64_t word[5];} LOCK;
_Static_assert(sizeof(INPUT)==40 && sizeof(CRED)==80 && sizeof(MSG)==48 && sizeof(WAVEHDR)==48 && sizeof(FOCUS)==72,"Win64 ABI");
extern void *malloc(size_t),*calloc(size_t,size_t),*realloc(void*,size_t),free(void*);
extern void *memcpy(void*,const void*,size_t),*memset(void*,int,size_t);
extern size_t strlen(const char*),wcslen(S);
extern int strcmp(const char*,const char*),_wcsicmp(S,S),wcscmp(S,S),memcmp(const void*,const void*,size_t);
extern W *wcscpy(W*,S),*wcscat(W*,S);
extern int _snprintf(char*,size_t,const char*,...);
extern D GetLastError(void),GetCurrentProcessId(void);
extern uint64_t GetTickCount64(void);
extern H GetModuleHandleW(S),GetCommandLineW(void);
extern void ExitProcess(D),Sleep(D);
extern int MultiByteToWideChar(D,D,const char*,int,W*,int),WideCharToMultiByte(D,D,S,int,char*,int,const char*,B*);
extern H GlobalAlloc(D,size_t),GlobalLock(H),GlobalFree(H);extern B GlobalUnlock(H);
extern B CloseHandle(H);extern H CreateThread(H,size_t,D(*)(H),H,D,D*);extern D WaitForSingleObject(H,D);
extern void InitializeCriticalSection(LOCK*),EnterCriticalSection(LOCK*),LeaveCriticalSection(LOCK*),DeleteCriticalSection(LOCK*);
extern H CreateMutexW(H,B,S);
extern D GetModuleFileNameW(H,W*,D),GetEnvironmentVariableW(S,W*,D),GetFileAttributesW(S);
extern B CreateDirectoryW(S,H),DeleteFileW(S),RemoveDirectoryW(S),MoveFileExW(S,S,D);
extern H CreateFileW(S,D,D,H,D,D,H);extern B WriteFile(H,const void*,D,D*,H),FlushFileBuffers(H);
extern D RegCreateKeyExW(H,S,D,W*,D,D,H,H*,D*),RegCloseKey(H),RegSetValueExW(H,S,D,D,const void*,D),RegGetValueW(H,S,S,D,D*,void*,D*),RegDeleteTreeW(H,S);
extern B CredReadW(S,D,D,CRED**),CredWriteW(CRED*,D);extern void CredFree(H);
extern H CreateWindowExW(D,S,S,D,int,int,int,int,H,H,H,H);
extern U RegisterClassW(const CLASS*);
extern IP DefWindowProcW(H,D,UP,IP),SendMessageW(H,D,UP,IP),DispatchMessageW(const MSG*);
extern B PostMessageW(H,D,UP,IP),TranslateMessage(const MSG*),GetMessageW(MSG*,H,D,D),IsDialogMessageW(H,MSG*);
extern void PostQuitMessage(int);
extern H LoadCursorW(H,S),LoadIconW(H,S),GetStockObject(int),GetForegroundWindow(void),GetFocus(void),SetFocus(H);
extern B ShowWindow(H,int),SetWindowTextW(H,S),DestroyWindow(H),EnableWindow(H,B),SetForegroundWindow(H),GetGUIThreadInfo(D,FOCUS*),SetLayeredWindowAttributes(H,D,unsigned char,D),SetProcessDPIAware(void);
extern int GetWindowTextW(H,W*,int),MessageBoxW(H,S,S,D);
extern B RegisterHotKey(H,int,D,D),UnregisterHotKey(H,int);
extern H FindWindowW(S,S),MonitorFromWindow(H,D);
extern B GetMonitorInfoW(H,MONITOR*);extern UP SetTimer(H,UP,D,H);
extern B OpenClipboard(H),EmptyClipboard(void),CloseClipboard(void);
extern H SetClipboardData(D,H);
extern unsigned SendInput(unsigned,INPUT*,int);extern short GetAsyncKeyState(int);
extern H ShellExecuteW(H,S,S,S,S,int);
extern B PlaySoundW(S,H,D);
extern D waveInOpen(H*,D,const WAVEFMT*,UP,UP,D),waveInPrepareHeader(H,WAVEHDR*,D),waveInUnprepareHeader(H,WAVEHDR*,D),waveInAddBuffer(H,WAVEHDR*,D),waveInStart(H),waveInReset(H),waveInClose(H);
extern H WinHttpOpen(S,D,S,S,D),WinHttpConnect(H,S,U,D),WinHttpOpenRequest(H,S,S,S,S,S*,D),WinHttpWebSocketCompleteUpgrade(H,UP);
extern B WinHttpSetTimeouts(H,int,int,int,int),WinHttpSetOption(H,D,void*,D),WinHttpSendRequest(H,S,D,void*,D,D,UP),WinHttpReceiveResponse(H,H),WinHttpCloseHandle(H),WinHttpQueryHeaders(H,D,S,void*,D*,D*),WinHttpReadData(H,void*,D,D*);
extern D WinHttpWebSocketReceive(H,void*,D,D*,int*),WinHttpWebSocketSend(H,int,void*,D),WinHttpWebSocketShutdown(H,U,void*,D);
extern B CryptBinaryToStringA(const unsigned char*,D,D,char*,D*);
#define HKCU ((H)(IP)(int32_t)0x80000001u)
#endif
#define APP L"Just Talk"
#define CFG L"Software\\JustTalk"
#define CLASSNAME L"JustTalk.Settings.v1"
#define UI 0x40000000u|0x10000000u
