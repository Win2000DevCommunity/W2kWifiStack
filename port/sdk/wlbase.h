/* wlbase.h - minimal freestanding Win32 subset for the W2K wireless compat layer.
 *
 * Clean-room: declares only the Windows types and the system-DLL entry points
 * this project calls. No Microsoft SDK/DDK headers are used or required. All
 * APIs are declared with the real stdcall convention so the generated import
 * libraries (undecorated names, @N linker symbols) bind to the genuine W2K
 * system DLLs. Targets Windows 2000 SP4 + Update Rollup 1 (NT 5.0).
 */
#ifndef WLBASE_H
#define WLBASE_H

#define WINAPI   __stdcall
#define APIENTRY __stdcall
#define CALLBACK __stdcall
#define WINAPIV  __cdecl
#define CONST    const
#define VOID     void
#define FAR
#define NEAR
#define IN
#define OUT
#define OPTIONAL

typedef void                *PVOID, *LPVOID, *HANDLE;
typedef HANDLE              *PHANDLE;
typedef unsigned char       BYTE, UCHAR, *PBYTE, *PUCHAR, *LPBYTE, BOOLEAN;
typedef unsigned short      WORD, USHORT, *PUSHORT, WCHAR, *PWCHAR;
typedef unsigned int        UINT, *PUINT;
typedef int                 BOOL, INT;
typedef long                LONG, *PLONG;
typedef unsigned long       DWORD, ULONG, *PDWORD, *PULONG, *LPDWORD;
typedef DWORD               *DWORD_PTR;        /* 32-bit target */
typedef unsigned __int64    ULONGLONG, ULONG64;
typedef __int64             LONGLONG, LONG64;
typedef char                CHAR, *PCHAR, *PSTR, *LPSTR;
typedef const char          *PCSTR, *LPCSTR;
typedef WCHAR               *PWSTR, *LPWSTR;
typedef const WCHAR         *PCWSTR, *LPCWSTR;
typedef long                HRESULT;
typedef DWORD               NTSTATUS;
typedef void                *HMODULE, *HINSTANCE, *HKEY, *PHKEY_dummy;
typedef HKEY                *PHKEY;
typedef void                *HWND, *HICON;
typedef DWORD               ACCESS_MASK, REGSAM;

#define TRUE  1
#define FALSE 0
#define NULL  ((void*)0)
#define MAX_PATH 260

#define ERROR_SUCCESS               0L
#define ERROR_INVALID_PARAMETER     87L
#define ERROR_INVALID_HANDLE        6L
#define ERROR_NOT_ENOUGH_MEMORY     8L
#define ERROR_OUTOFMEMORY           14L
#define ERROR_NOT_SUPPORTED         50L
#define ERROR_NOT_FOUND             1168L
#define ERROR_NO_MATCH              1169L
#define ERROR_BUSY                  170L
#define ERROR_INSUFFICIENT_BUFFER   122L
#define ERROR_INVALID_STATE         5023L
#define ERROR_SERVICE_NOT_ACTIVE    1062L
#define ERROR_ACCESS_DENIED         5L
#define ERROR_GEN_FAILURE           31L
#define ERROR_CALL_NOT_IMPLEMENTED  120L

#define S_OK            ((HRESULT)0L)
#define S_FALSE         ((HRESULT)1L)
#define E_FAIL          ((HRESULT)0x80004005L)
#define E_INVALIDARG    ((HRESULT)0x80070057L)
#define E_OUTOFMEMORY   ((HRESULT)0x8007000EL)
#define E_HANDLE        ((HRESULT)0x80070006L)

#define APIimp __declspec(dllimport)

/* ---- kernel32 ---- */
APIimp HMODULE WINAPI LoadLibraryW(LPCWSTR);
APIimp HMODULE WINAPI LoadLibraryA(LPCSTR);
APIimp HMODULE WINAPI GetModuleHandleW(LPCWSTR);
APIimp BOOL    WINAPI FreeLibrary(HMODULE);
APIimp PVOID   WINAPI GetProcAddress(HMODULE, LPCSTR);
APIimp HANDLE  WINAPI GetCurrentProcess(void);
APIimp DWORD   WINAPI GetCurrentProcessId(void);
APIimp BOOL    WINAPI CloseHandle(HANDLE);
APIimp DWORD   WINAPI GetLastError(void);
APIimp VOID    WINAPI SetLastError(DWORD);
APIimp VOID    WINAPI OutputDebugStringA(LPCSTR);
APIimp HANDLE  WINAPI GetProcessHeap(void);
APIimp PVOID   WINAPI HeapAlloc(HANDLE, DWORD, DWORD);
APIimp BOOL    WINAPI HeapFree(HANDLE, DWORD, PVOID);
APIimp PVOID   WINAPI HeapReAlloc(HANDLE, DWORD, PVOID, DWORD);
APIimp DWORD   WINAPI GetTickCount(void);
APIimp VOID    WINAPI Sleep(DWORD);
APIimp LONG    WINAPI InterlockedIncrement(PLONG);
APIimp LONG    WINAPI InterlockedDecrement(PLONG);
APIimp int     WINAPI MultiByteToWideChar(UINT,DWORD,LPCSTR,int,LPWSTR,int);
APIimp int     WINAPI WideCharToMultiByte(UINT,DWORD,LPCWSTR,int,LPSTR,int,LPCSTR,BOOL*);
APIimp int     WINAPI lstrlenW(LPCWSTR);
APIimp LPWSTR  WINAPI lstrcpynW(LPWSTR,LPCWSTR,int);
APIimp HANDLE  WINAPI CreateFileA(LPCSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL    WINAPI WriteFile(HANDLE,const void*,DWORD,LPDWORD,PVOID);
APIimp HANDLE  WINAPI CreateEventW(PVOID,BOOL,BOOL,LPCWSTR);
#define FILE_APPEND_DATA 0x0004
#define FILE_SHARE_RW    0x00000003
#define OPEN_ALWAYS      4
APIimp BOOL    WINAPI SetEvent(HANDLE);
APIimp DWORD   WINAPI WaitForSingleObject(HANDLE,DWORD);
#define HEAP_ZERO_MEMORY 0x00000008
#define INFINITE 0xFFFFFFFF

/* ---- advapi32 (registry) ---- */
APIimp LONG WINAPI RegOpenKeyExW(HKEY,LPCWSTR,DWORD,REGSAM,PHKEY);
APIimp LONG WINAPI RegCreateKeyExW(HKEY,LPCWSTR,DWORD,LPWSTR,DWORD,REGSAM,PVOID,PHKEY,LPDWORD);
APIimp LONG WINAPI RegQueryValueExW(HKEY,LPCWSTR,LPDWORD,LPDWORD,PBYTE,LPDWORD);
APIimp LONG WINAPI RegSetValueExW(HKEY,LPCWSTR,DWORD,DWORD,const BYTE*,DWORD);
APIimp LONG WINAPI RegEnumValueW(HKEY,DWORD,LPWSTR,LPDWORD,LPDWORD,LPDWORD,PBYTE,LPDWORD);
APIimp LONG WINAPI RegEnumKeyExW(HKEY,DWORD,LPWSTR,LPDWORD,LPDWORD,LPWSTR,LPDWORD,PVOID);
APIimp LONG WINAPI RegDeleteValueW(HKEY,LPCWSTR);
APIimp LONG WINAPI RegCloseKey(HKEY);
#define HKEY_LOCAL_MACHINE ((HKEY)(ULONG)0x80000002)
#define HKEY_CURRENT_USER  ((HKEY)(ULONG)0x80000001)
#define KEY_READ      0x20019
#define KEY_WRITE     0x20006
#define KEY_ALL_ACCESS 0xF003F
#define REG_SZ        1
#define REG_BINARY    3
#define REG_DWORD     4

/* ---- advapi32 (service control, for WZCSVC state check) ---- */
typedef struct _SERVICE_STATUS {
    DWORD dwServiceType, dwCurrentState, dwControlsAccepted, dwWin32ExitCode,
          dwServiceSpecificExitCode, dwCheckPoint, dwWaitHint;
} SERVICE_STATUS, *LPSERVICE_STATUS;
#define SC_MANAGER_CONNECT   0x0001
#define SERVICE_QUERY_STATUS 0x0004
#define SERVICE_RUNNING      0x00000004
APIimp HANDLE WINAPI OpenSCManagerW(LPCWSTR,LPCWSTR,DWORD);
APIimp HANDLE WINAPI OpenServiceW(HANDLE,LPCWSTR,DWORD);
APIimp BOOL   WINAPI QueryServiceStatus(HANDLE,LPSERVICE_STATUS);
APIimp BOOL   WINAPI CloseServiceHandle(HANDLE);

/* ---- ntdll ---- */
APIimp NTSTATUS WINAPI NtQueryInformationProcess(HANDLE,DWORD,PVOID,ULONG,PULONG);
APIimp ULONG    WINAPI RtlNtStatusToDosError(NTSTATUS);

#endif /* WLBASE_H */
