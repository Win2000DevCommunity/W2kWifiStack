/* WiFi Wizard - native Win32 installer for the XP->W2K wireless UI port.
 * Classic "Software Update Installation Wizard" look: blue banner + globe emblem on
 * the left, Welcome / Installing / Finished pages, Back/Next/Cancel, progress bar.
 * Payload (the port DLLs/exes) is appended to this exe and extracted at install time
 * into %ProgramFiles%\WiFi Wizard, then the tray is registered for autostart.
 * Built freestanding (no CRT) with clang/lld-link. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

typedef UINT WPARAM; typedef LONG LPARAM; typedef LONG LRESULT;
typedef void *HDC,*HBRUSH,*HFONT,*HPEN,*HGDIOBJ,*HMENU,*HBITMAP;
typedef DWORD COLORREF;
typedef LRESULT (WINAPI *WNDPROC)(HWND,UINT,WPARAM,LPARAM);
typedef struct { LONG left,top,right,bottom; } RECT, *LPRECT;
typedef struct { LONG x,y; } POINTl;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore; BOOL fIncUpdate; BYTE rgb[32]; } PAINTSTRUCT;
typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra,cbWndExtra; HINSTANCE hInstance;
                 HICON hIcon; void* hCursor; HBRUSH hbrBackground; LPCWSTR lpszMenuName,lpszClassName; } WNDCLASSW;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINTl pt; } MSGm;

#define RGBv(r,g,b) ((COLORREF)((BYTE)(r)|((BYTE)(g)<<8)|((BYTE)(b)<<16)))

/* ---- kernel32 ---- */
APIimp VOID    WINAPI ExitProcess(UINT);
APIimp HMODULE WINAPI GetModuleHandleW(LPCWSTR);
APIimp HMODULE WINAPI LoadLibraryW(LPCWSTR);
APIimp PVOID   WINAPI GetProcAddress(HMODULE,LPCSTR);
APIimp DWORD   WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp HANDLE  WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL    WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp DWORD   WINAPI SetFilePointer(HANDLE,LONG,PLONG,DWORD);
APIimp DWORD   WINAPI GetFileSize(HANDLE,LPDWORD);
APIimp BOOL    WINAPI CreateDirectoryW(LPCWSTR,PVOID);
APIimp DWORD   WINAPI GetEnvironmentVariableW(LPCWSTR,LPWSTR,DWORD);
APIimp int     WINAPI lstrlenW(LPCWSTR);
APIimp LPWSTR  WINAPI lstrcpyW(LPWSTR,LPCWSTR);
APIimp LPWSTR  WINAPI lstrcpynW(LPWSTR,LPCWSTR,int);
APIimp BOOL    WINAPI CreateProcessW(LPCWSTR,LPWSTR,PVOID,PVOID,BOOL,DWORD,PVOID,LPCWSTR,PVOID,PVOID);
APIimp VOID    WINAPI Sleep(DWORD);
typedef struct { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                 WORD show, cbr2; PVOID r3; HANDLE in,out,err; } INST_STARTUPW;
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } INST_PROCINFO;

/* ---- user32 ---- */
APIimp WORD    WINAPI RegisterClassW(const WNDCLASSW*);
APIimp HWND    WINAPI CreateWindowExW(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,PVOID);
APIimp LRESULT WINAPI DefWindowProcW(HWND,UINT,WPARAM,LPARAM);
APIimp BOOL    WINAPI ShowWindow(HWND,int);
APIimp BOOL    WINAPI UpdateWindow(HWND);
APIimp BOOL    WINAPI GetMessageW(MSGm*,HWND,UINT,UINT);
APIimp BOOL    WINAPI TranslateMessage(const MSGm*);
APIimp LRESULT WINAPI DispatchMessageW(const MSGm*);
APIimp HDC     WINAPI BeginPaint(HWND,PAINTSTRUCT*);
APIimp BOOL    WINAPI EndPaint(HWND,const PAINTSTRUCT*);
APIimp int     WINAPI FillRect(HDC,const RECT*,HBRUSH);
APIimp int     WINAPI DrawTextW(HDC,LPCWSTR,int,LPRECT,UINT);
APIimp BOOL    WINAPI GetClientRect(HWND,LPRECT);
APIimp LRESULT WINAPI SendMessageW(HWND,UINT,WPARAM,LPARAM);
APIimp HWND    WINAPI FindWindowW(LPCWSTR,LPCWSTR);
APIimp BOOL    WINAPI PostMessageW(HWND,UINT,WPARAM,LPARAM);
APIimp BOOL    WINAPI SetWindowTextW(HWND,LPCWSTR);
APIimp BOOL    WINAPI EnableWindow(HWND,BOOL);
APIimp BOOL    WINAPI InvalidateRect(HWND,const RECT*,BOOL);
APIimp int     WINAPI MessageBoxW(HWND,LPCWSTR,LPCWSTR,UINT);
APIimp VOID    WINAPI PostQuitMessage(int);
APIimp BOOL    WINAPI DestroyWindow(HWND);
APIimp HANDLE  WINAPI LoadImageW(HINSTANCE,LPCWSTR,UINT,int,int,UINT);
APIimp int     WINAPI GetSystemMetrics(int);
APIimp BOOL    WINAPI MoveWindow(HWND,int,int,int,int,BOOL);
APIimp BOOL    WINAPI ExitWindowsEx(UINT,DWORD);

/* ---- gdi32 ---- */
APIimp HBRUSH  WINAPI CreateSolidBrush(COLORREF);
APIimp BOOL    WINAPI DeleteObject(HGDIOBJ);
APIimp HGDIOBJ WINAPI SelectObject(HDC,HGDIOBJ);
APIimp HFONT   WINAPI CreateFontW(int,int,int,int,int,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD,LPCWSTR);
APIimp int     WINAPI SetBkMode(HDC,int);
APIimp COLORREF WINAPI SetTextColor(HDC,COLORREF);
APIimp HGDIOBJ WINAPI GetStockObject(int);
APIimp HPEN    WINAPI CreatePen(int,int,COLORREF);
APIimp BOOL    WINAPI Ellipse(HDC,int,int,int,int);
APIimp BOOL    WINAPI Arc(HDC,int,int,int,int,int,int,int,int);
APIimp BOOL    WINAPI MoveToEx(HDC,int,int,POINTl*);
APIimp BOOL    WINAPI LineTo(HDC,int,int);
APIimp int     WINAPI StretchDIBits(HDC,int,int,int,int,int,int,int,int,const void*,const void*,UINT,DWORD);
typedef struct { DWORD biSize; LONG biWidth,biHeight; WORD biPlanes,biBitCount;
                 DWORD biCompression,biSizeImage; LONG biXPelsPerMeter,biYPelsPerMeter;
                 DWORD biClrUsed,biClrImportant; } BITMAPINFOHEADER;
#include "installer_banner.h"   /* the wireless setup banner (antenna + laptop) */

/* ---- advapi32 ---- */
APIimp LONG WINAPI RegCreateKeyExW(HKEY,LPCWSTR,DWORD,LPWSTR,DWORD,DWORD,PVOID,PHKEY,LPDWORD);
APIimp LONG WINAPI RegSetValueExW(HKEY,LPCWSTR,DWORD,DWORD,const BYTE*,DWORD);
APIimp LONG WINAPI RegCloseKey(HKEY);
APIimp BOOL WINAPI OpenProcessToken(HANDLE,DWORD,PHANDLE);
APIimp BOOL WINAPI LookupPrivilegeValueW(LPCWSTR,LPCWSTR,PVOID);
APIimp BOOL WINAPI AdjustTokenPrivileges(HANDLE,BOOL,PVOID,DWORD,PVOID,PVOID);
/* service control (install the wlset.sys kernel helper) */
APIimp HANDLE WINAPI OpenSCManagerW(LPCWSTR,LPCWSTR,DWORD);
APIimp HANDLE WINAPI OpenServiceW(HANDLE,LPCWSTR,DWORD);
APIimp HANDLE WINAPI CreateServiceW(HANDLE,LPCWSTR,LPCWSTR,DWORD,DWORD,DWORD,DWORD,LPCWSTR,LPCWSTR,PVOID,LPCWSTR,LPCWSTR,LPCWSTR);
APIimp BOOL   WINAPI StartServiceW(HANDLE,DWORD,PVOID);
APIimp BOOL   WINAPI CloseServiceHandle(HANDLE);
APIimp BOOL   WINAPI ControlService(HANDLE,DWORD,LPSERVICE_STATUS);   /* SERVICE_STATUS from wlbase.h */
APIimp BOOL   WINAPI ChangeServiceConfigW(HANDLE,DWORD,DWORD,DWORD,LPCWSTR,LPCWSTR,PVOID,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR);
#define SERVICE_NO_CHANGE 0xFFFFFFFFu
/* RegOpenKeyExW / RegDeleteValueW come from wlbase.h (remove the old tray Run value) */
/* kernel32 helpers for the driver copy */
APIimp BOOL   WINAPI CopyFileW(LPCWSTR,LPCWSTR,BOOL);
APIimp DWORD  WINAPI GetWindowsDirectoryW(LPWSTR,UINT);
APIimp DWORD  WINAPI GetLastError(void);

#define SC_MANAGER_ALL_ACCESS 0xF003F
#define SERVICE_ALL_ACCESS    0xF01FF
#define SERVICE_KERNEL_DRIVER 1
#define SERVICE_WIN32_OWN_PROCESS   0x00000010
#define SERVICE_INTERACTIVE_PROCESS 0x00000100
#define SERVICE_AUTO_START    2
#define SERVICE_ERROR_NORMAL  1
#define SERVICE_CONTROL_STOP_ 1
#define SERVICE_STOP_ACCESS   0x0020
#define TOKEN_ADJ_PRIV 0x20
#define TOKEN_QRY      0x08
#define SE_PRIV_ENABLED 0x02

/* token types for enabling SE_SHUTDOWN before ExitWindowsEx */
typedef struct { DWORD LowPart; LONG HighPart; } LUIDm;
typedef struct { LUIDm Luid; DWORD Attributes; } LUID_AND_ATTRm;
typedef struct { DWORD PrivilegeCount; LUID_AND_ATTRm Privileges[1]; } TOKEN_PRIVS;

/* ---- constants ---- */
#define WM_CREATE 1
#define WM_DESTROY 2
#define WM_PAINT 0xF
#define WM_COMMAND 0x111
#define WM_CLOSE 0x10
#define WS_CHILD 0x40000000
#define WS_VISIBLE 0x10000000
#define WS_TABSTOP 0x00010000
#define WS_CAPTION 0x00C00000
#define WS_SYSMENU 0x00080000
#define WS_MINIMIZEBOX 0x00020000
#define WS_CLIPCHILDREN 0x02000000
#define BS_PUSHBUTTON 0
#define BS_DEFPUSHBUTTON 1
#define BS_AUTOCHECKBOX 3
#define SW_SHOW 5
#define SW_HIDE 0
#define TRANSPARENT 1
#define DT_LEFT 0
#define DT_WORDBREAK 0x10
#define DT_NOPREFIX 0x800
#define BM_GETCHECK 0xF0
#define BM_SETCHECK 0xF1
#define PBM_SETRANGE32 0x406
#define PBM_SETPOS 0x402
#define GENERIC_READ 0x80000000
#define GENERIC_WRITE 0x40000000
#define FILE_SHARE_READ 1
#define OPEN_EXISTING 3
#define CREATE_ALWAYS 2
#define FILE_BEGIN 0
#define HKLM ((HKEY)0x80000002)
#define KEY_WRITE 0x20006
#define REG_SZ 1
#define IDBACK 1
#define IDNEXT 2
#define IDCANCEL 3
#define IDNORESTART 4
#define TOKEN_ADJUST_PRIVILEGES 0x20
#define TOKEN_QUERY 0x8
#define SE_PRIVILEGE_ENABLED 0x2
#define EWX_REBOOT 0x2
#define EWX_FORCEIFHUNG 0x10

static const WCHAR PRODUCT[] = L"WiFi Wizard";
static const WCHAR SUBTITLE[]= L"Wireless Networking for Windows 2000  v1.0";
static const WCHAR FOLDER[]  = L"WiFi Wizard";
static const WCHAR UNINSTEXE[]=L"uninst.exe";
static const WCHAR CPLFILE[] = L"wizcpl.cpl";
/* Control Panel registers extra applets listed under this key (value data = .cpl path) */
static const WCHAR CPLSKEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Control Panel\\Cpls";
/* Add/Remove Programs registration key */
static const WCHAR UNINSTKEY[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WiFiWizard";
static const WCHAR CFGKEY[]   =L"Software\\WiFiWizard";

static HANDLE g_log;
static void L(const char* s){ DWORD w; int n=0; while(s[n])n++; if(g_log&&g_log!=(HANDLE)-1) WriteFile(g_log,s,n,&w,0); }
static void LX(const char* s, DWORD v){ char b[13]; int i; const char* h="0123456789abcdef"; DWORD w;
    L(s); b[0]='=';b[1]='0';b[2]='x'; for(i=0;i<8;i++) b[3+i]=h[(v>>((7-i)*4))&0xf]; b[11]='\r';b[12]='\n';
    if(g_log&&g_log!=(HANDLE)-1) WriteFile(g_log,b,13,&w,0); }

static HINSTANCE g_hInst;
static HWND g_hMain, g_hBack, g_hNext, g_hCancel, g_hProg, g_hNoRestart;
static HFONT g_fBody, g_fBold, g_fBanner;
static HBRUSH g_brGray, g_brWhite;
static int  g_page = 0;            /* 0 welcome, 1 installing, 2 finish */
static int  g_installed = 0;
static WCHAR g_dir[300];           /* install directory */

/* ------------------------------------------------------------------ helpers */
static int wlen(const WCHAR* s){ int n=0; while(s[n]) n++; return n; }
static void wcat(WCHAR* d, const WCHAR* s){ int n=wlen(d),i=0; while(s[i]){ d[n+i]=s[i]; i++; } d[n+i]=0; }

/* ===================== upgrading over RUNNING components (u62) =====================
 * An update has to replace files that the running product holds open:
 *   wifisvc.exe               the auto-start service (LocalSystem)
 *   wifitray.exe              the logon tray
 *   ChooseWirelessNetwork.exe the network window (+ wzcdlg.dll, wzx.dll, xpsp2res.dll,
 *                             netshell.dll and the shim DLLs it has loaded)
 *   WiFiDebug.exe             the log collector
 *   wizcpl.cpl                loaded by rundll32/Explorer while Control Panel is open
 *   wlset.sys                 loaded by the kernel
 * Before u62 a file that was in use was skipped SILENTLY (CreateFileW failed, nothing was
 * reported) so the old component kept running, and a service that hung -- or crashed while
 * stopping and was held open by Dr. Watson -- was never dealt with.  Now:
 *   1. every program of ours is closed politely, then terminated if it does not exit;
 *      programs that merely LOAD one of our files (Explorer, rundll32) are never killed;
 *   2. every file goes through robust_write(): unchanged -> skipped; otherwise replaced,
 *      or renamed aside while in use, or swapped in at the next boot as a last resort;
 *   3. anything that needs a restart, or failed, is shown on the last page and written to
 *      <DataDir>\install.log. */
typedef HANDLE (WINAPI *pOpenProcess_t)(DWORD, BOOL, DWORD);
typedef HANDLE (WINAPI *pSnapshot_t)(DWORD, DWORD);
typedef BOOL   (WINAPI *pWalk_t)(HANDLE, PVOID);
typedef BOOL   (WINAPI *pSetAttr_t)(LPCWSTR, DWORD);
typedef BOOL   (WINAPI *pPeekMsg_t)(MSGm*, HWND, UINT, UINT, UINT);
typedef BOOL   (WINAPI *pEnumWin_t)(PVOID, LPARAM);
typedef DWORD  (WINAPI *pWinPid_t)(HWND, LPDWORD);
typedef HANDLE (WINAPI *pGetProp_t)(HWND, LPCWSTR);
typedef BOOL   (WINAPI *pQSSEx_t)(HANDLE, int, BYTE*, DWORD, LPDWORD);
APIimp BOOL WINAPI MoveFileExW(LPCWSTR, LPCWSTR, DWORD);
APIimp BOOL WINAPI DeleteFileW(LPCWSTR);
APIimp BOOL WINAPI TerminateProcess(HANDLE, UINT);
#define MOVEFILE_REPLACE_EXISTING_   1
#define MOVEFILE_DELAY_UNTIL_REBOOT_ 4
#define PROC_SYNC_TERMINATE (0x00100000 /*SYNCHRONIZE*/ | 0x0001 /*PROCESS_TERMINATE*/)

static pOpenProcess_t g_OpenProcess; static pSnapshot_t g_Snapshot;
static pWalk_t g_P32First, g_P32Next, g_M32First;
static pSetAttr_t g_SetAttr; static pPeekMsg_t g_Peek; static pEnumWin_t g_EnumWin;
static pWinPid_t g_WinPid; static pGetProp_t g_GetProp; static pQSSEx_t g_QSSEx;
static int  g_nReplaced, g_nUnchanged, g_nPending, g_nFailed;   /* robust_write results */
static WCHAR g_failedNames[600];                                 /* "a.dll, b.exe" for the UI */

static void resolve_upgrade_apis(void){
    HMODULE k = GetModuleHandleW(L"KERNEL32.DLL"), u = GetModuleHandleW(L"USER32.DLL");
    HMODULE a = GetModuleHandleW(L"ADVAPI32.DLL");
    if(!a) a = LoadLibraryW(L"ADVAPI32.DLL");
    if(k){ g_OpenProcess = (pOpenProcess_t)GetProcAddress(k, "OpenProcess");
           g_Snapshot    = (pSnapshot_t)GetProcAddress(k, "CreateToolhelp32Snapshot");
           g_P32First    = (pWalk_t)GetProcAddress(k, "Process32FirstW");
           g_P32Next     = (pWalk_t)GetProcAddress(k, "Process32NextW");
           g_M32First    = (pWalk_t)GetProcAddress(k, "Module32FirstW");
           g_SetAttr     = (pSetAttr_t)GetProcAddress(k, "SetFileAttributesW"); }
    if(u){ g_Peek    = (pPeekMsg_t)GetProcAddress(u, "PeekMessageW");
           g_EnumWin = (pEnumWin_t)GetProcAddress(u, "EnumWindows");
           g_WinPid  = (pWinPid_t)GetProcAddress(u, "GetWindowThreadProcessId");
           g_GetProp = (pGetProp_t)GetProcAddress(u, "GetPropW"); }
    if(a)  g_QSSEx   = (pQSSEx_t)GetProcAddress(a, "QueryServiceStatusEx");
}

/* log a wide string (ASCII-folded) to install.log */
static void LW(const WCHAR* s){
    char b[400]; int i;
    for(i=0; s[i] && i<399; i++) b[i] = (s[i] > 0 && s[i] < 128) ? (char)s[i] : '?';
    b[i] = 0; L(b);
}

/* Wait without freezing the wizard: do_install runs on the UI thread. */
static void pump_sleep(DWORD ms){
    DWORD t0 = GetTickCount();
    for(;;){
        MSGm m;
        if(g_Peek) while(g_Peek(&m, 0, 0, 0, 1 /*PM_REMOVE*/)){ TranslateMessage(&m); DispatchMessageW(&m); }
        if(GetTickCount() - t0 >= ms) break;
        Sleep(30);
    }
}

static WCHAR wlow(WCHAR c){ return (c>='A' && c<='Z') ? (WCHAR)(c+32) : c; }
static int wieq(const WCHAR* a, const WCHAR* b){
    int i; for(i=0; wlow(a[i]) == wlow(b[i]); i++) if(!a[i]) return 1; return 0; }
static int wieq_n(const WCHAR* a, const WCHAR* b, int n){
    int i; for(i=0; i<n; i++) if(wlow(a[i]) != wlow(b[i])) return 0; return 1; }
static const WCHAR* base_name(const WCHAR* p){
    const WCHAR* b = p; for(; *p; p++) if(*p == '\\' || *p == '/') b = p + 1; return b; }

/* Wait up to `ms` for process `pid` to exit by itself; terminate it if it does not. */
static void end_process(DWORD pid, DWORD ms, const char* what){
    HANDLE h; DWORD t0;
    if(!pid || pid == GetCurrentProcessId() || !g_OpenProcess) return;
    h = g_OpenProcess(PROC_SYNC_TERMINATE, 0, pid);
    if(!h){ L("  cannot open "); L(what); LX(" pid", pid); return; }
    t0 = GetTickCount();
    while(WaitForSingleObject(h, 0) != 0 /*WAIT_OBJECT_0*/){
        if(GetTickCount() - t0 >= ms){
            L("  terminating "); L(what); LX(" pid", pid);
            TerminateProcess(h, 1);
            WaitForSingleObject(h, 5000);
            break;
        }
        pump_sleep(100);
    }
    CloseHandle(h);
}

/* 1 if `path` already holds exactly `data` (then an in-use file needs no replacing at all). */
static int same_content(const WCHAR* path, const BYTE* data, DWORD len){
    BYTE chunk[4096]; DWORD off = 0, got, i; int same = 1;
    HANDLE h = CreateFileW(path, GENERIC_READ, 7 /*share read|write|delete*/, 0, OPEN_EXISTING, 0, 0);
    if(h == (HANDLE)-1) return 0;
    if(GetFileSize(h, 0) != len){ CloseHandle(h); return 0; }
    while(same && off < len){
        DWORD want = len - off; if(want > sizeof(chunk)) want = sizeof(chunk);
        if(!ReadFile(h, chunk, want, &got, 0) || got != want){ same = 0; break; }
        for(i=0; i<got; i++) if(chunk[i] != data[off+i]){ same = 0; break; }
        off += got;
    }
    CloseHandle(h);
    return same;
}

static int is_lock_error(DWORD e){ return e==5 /*ACCESS_DENIED*/ || e==32 /*SHARING_VIOLATION*/ || e==33 /*LOCK_VIOLATION*/; }

static void note_failed(const WCHAR* target){
    const WCHAR* b = base_name(target);
    g_nFailed++;
    if(wlen(g_failedNames) + wlen(b) + 3 < 600){ if(g_failedNames[0]) wcat(g_failedNames, L", "); wcat(g_failedNames, b); }
    L("  FAILED\r\n");
}

/* Put `data` at `target` even when the current file is in use.
 *   0  up to date now (unchanged, or replaced)
 *   1  new file in place / queued, a restart finishes it
 *  -1  failed (reported on the finish page) */
static int robust_write(const WCHAR* target, const BYTE* data, DWORD len){
    WCHAR tmp[440], old[460]; HANDLE o; DWORD w = 0, e = 0; int tries;
    L("  "); LW(target);
    if(same_content(target, data, len)){ g_nUnchanged++; L(" : unchanged\r\n"); return 0; }
    L("\r\n");
    lstrcpyW(tmp, target); wcat(tmp, L".new");
    o = CreateFileW(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0x80 /*NORMAL*/, 0);
    if(o == (HANDLE)-1){ LX("  cannot create temp file, err", GetLastError()); note_failed(target); return -1; }
    if(!WriteFile(o, data, len, &w, 0) || w != len){
        LX("  write failed (disk full?), err", GetLastError());
        CloseHandle(o); DeleteFileW(tmp); note_failed(target); return -1;
    }
    CloseHandle(o);
    if(g_SetAttr) g_SetAttr(target, 0x80);              /* clear read-only so it can be replaced */
    /* 1. normal replace -- retried while a program we just closed lets go of the file */
    for(tries=0; tries<12; tries++){
        if(MoveFileExW(tmp, target, MOVEFILE_REPLACE_EXISTING_)){ g_nReplaced++; L("  replaced\r\n"); return 0; }
        e = GetLastError();
        if(!is_lock_error(e)) break;
        pump_sleep(250);
    }
    LX("  file in use, err", e);
    /* 2. rename the in-use file aside (NT allows that for a running exe/dll/sys), move the
     *    new one in, and let Windows delete the old copy at the next boot */
    { const char* hx = "0123456789abcdef"; DWORD t = GetTickCount(); int k, b;
      lstrcpyW(old, target); wcat(old, L".old-");
      b = wlen(old); for(k=0; k<8; k++) old[b+k] = (WCHAR)hx[(t >> ((7-k)*4)) & 15]; old[b+8] = 0; }
    if(MoveFileExW(target, old, 0)){
        if(MoveFileExW(tmp, target, 0)){
            MoveFileExW(old, 0, MOVEFILE_DELAY_UNTIL_REBOOT_);
            g_nPending++; L("  replaced; old copy renamed aside, removed at restart\r\n");
            return 1;
        }
        MoveFileExW(old, target, 0);                      /* undo the rename */
    }
    /* 3. last resort: Windows swaps the file in at the next boot, before our service and
     *    driver start (the .new file stays as the source of that pending rename) */
    if(MoveFileExW(tmp, target, MOVEFILE_REPLACE_EXISTING_ | MOVEFILE_DELAY_UNTIL_REBOOT_)){
        g_nPending++; L("  queued: replaced at next restart\r\n");
        return 1;
    }
    LX("  could not queue for restart either, err", GetLastError());
    DeleteFileW(tmp);
    note_failed(target);
    return -1;
}

/* Remove leftovers of an earlier update in the install folder -- old copies renamed aside
 * (*.old-XXXXXXXX) and unused *.new files -- once nothing holds them any more. Anything
 * still locked is left for the delete-at-restart queued when it was renamed. */
typedef HANDLE (WINAPI *pFindFirst_t)(LPCWSTR, PVOID);
typedef BOOL   (WINAPI *pFindNext_t)(HANDLE, PVOID);
typedef BOOL   (WINAPI *pFindClose_t)(HANDLE);
static int wcontains_ci(const WCHAR* s, const WCHAR* sub){
    int n = wlen(sub); for(; *s; s++) if(wieq_n(s, sub, n)) return 1; return 0; }
static int wends_ci(const WCHAR* s, const WCHAR* suf){
    int a = wlen(s), b = wlen(suf); return a >= b && wieq_n(s + a - b, suf, b); }
static void cleanup_leftovers(const WCHAR* dir){
    HMODULE k = GetModuleHandleW(L"KERNEL32.DLL");
    pFindFirst_t ff; pFindNext_t fn; pFindClose_t fc;
    WCHAR pat[340], full[620]; BYTE fd[600]; HANDLE h;  /* WIN32_FIND_DATAW = 592 bytes */
    if(!k) return;
    ff = (pFindFirst_t)GetProcAddress(k, "FindFirstFileW");
    fn = (pFindNext_t)GetProcAddress(k, "FindNextFileW");
    fc = (pFindClose_t)GetProcAddress(k, "FindClose");
    if(!ff || !fn || !fc) return;
    lstrcpyW(pat, dir); wcat(pat, L"\\*");
    h = ff(pat, fd);
    if(h == (HANDLE)-1) return;
    do {
        const WCHAR* name = (const WCHAR*)(fd + 44);        /* cFileName */
        if(!(*(DWORD*)fd & 0x10 /*DIRECTORY*/) && (wcontains_ci(name, L".old-") || wends_ci(name, L".new"))){
            lstrcpyW(full, dir); wcat(full, L"\\"); wcat(full, name);
            if(DeleteFileW(full)){ L("  removed leftover "); LW(name); L("\r\n"); }
        }
    } while(fn(h, fd));
    fc(h);
}

static BYTE* read_whole_file(const WCHAR* path, DWORD* plen){
    HANDLE h = CreateFileW(path, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0);
    DWORD sz, got = 0; BYTE* b;
    if(h == (HANDLE)-1) return 0;
    sz = GetFileSize(h, 0);
    b = (BYTE*)HeapAlloc(GetProcessHeap(), 0, sz ? sz : 1);
    if(b && (!ReadFile(h, b, sz, &got, 0) || got != sz)){ HeapFree(GetProcessHeap(), 0, b); b = 0; }
    CloseHandle(h);
    *plen = sz;
    return b;
}

/* ------------------------------------------------------------- payload read */
/* archive trailer at EOF: 'W','F','W','Z', u32 archsize. archive = [u32 count]
 * then per file [u32 namelen][name ascii][u32 datalen][data]. */
static int extract_payload(void){
    WCHAR self[300]; HANDLE h; DWORD sz, got; BYTE* buf; BYTE tr[8]; DWORD archsz, p, i, count;
    HANDLE pheap = GetProcessHeap();
    GetModuleFileNameW(0, self, 300);
    h = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if(h==(HANDLE)-1) return 0;
    sz = GetFileSize(h, 0);
    SetFilePointer(h, (LONG)(sz-8), 0, FILE_BEGIN);
    ReadFile(h, tr, 8, &got, 0);
    if(!(tr[0]=='W'&&tr[1]=='F'&&tr[2]=='W'&&tr[3]=='Z')) return 0;
    archsz = tr[4]|(tr[5]<<8)|(tr[6]<<16)|((DWORD)tr[7]<<24);
    buf = (BYTE*)HeapAlloc(pheap, 0, archsz);
    if(!buf) return 0;
    SetFilePointer(h, (LONG)(sz-8-archsz), 0, FILE_BEGIN);
    ReadFile(h, buf, archsz, &got, 0);
    /* parse */
    p=0; count = buf[p]|(buf[p+1]<<8)|(buf[p+2]<<16)|((DWORD)buf[p+3]<<24); p+=4;
    for(i=0;i<count;i++){
        DWORD nl, dl, j; WCHAR dest[400];
        nl = buf[p]|(buf[p+1]<<8)|(buf[p+2]<<16)|((DWORD)buf[p+3]<<24); p+=4;
        lstrcpyW(dest, g_dir); wcat(dest, L"\\");
        { int base=wlen(dest); for(j=0;j<nl;j++) dest[base+j]=(WCHAR)buf[p+j]; dest[base+nl]=0; }
        p+=nl;
        dl = buf[p]|(buf[p+1]<<8)|(buf[p+2]<<16)|((DWORD)buf[p+3]<<24); p+=4;
        /* u62: was CreateFileW(CREATE_ALWAYS) -- which silently skipped any file in use */
        robust_write(dest, buf+p, dl);
        p += dl;
        /* progress */
        SendMessageW(g_hProg, PBM_SETPOS, (WPARAM)((i+1)*100/count), 0);
        UpdateWindow(g_hMain);
        pump_sleep(40);
    }
    HeapFree(pheap, 0, buf);
    CloseHandle(h);
    return 1;
}

static WCHAR g_dataDir[MAX_PATH + 40];

static void init_data_dir(void){
    WCHAR base[MAX_PATH], legacyDir[MAX_PATH], src[MAX_PATH + 40], dst[MAX_PATH + 40];
    HKEY k; DWORD disp;
    typedef BOOL (WINAPI *pInitSD)(PVOID, DWORD);
    typedef BOOL (WINAPI *pSetDacl)(PVOID, BOOL, PVOID, BOOL);
    typedef BOOL (WINAPI *pSetFSW)(LPCWSTR, DWORD, PVOID);
    HMODULE ha;
    /* Resolve %CommonAppData%\WiFi Wizard cleanly on any drive/language */
    if(wf_shell_folder_w(CSIDL_COMMON_APPDATA, base, MAX_PATH, 1)){
        wf_wcscpy(g_dataDir, (DWORD)(sizeof(g_dataDir)/sizeof(g_dataDir[0])), base);
        wf_wcscat(g_dataDir, (DWORD)(sizeof(g_dataDir)/sizeof(g_dataDir[0])), L"\\");
        wf_wcscat(g_dataDir, (DWORD)(sizeof(g_dataDir)/sizeof(g_dataDir[0])), FOLDER);
    } else {
        wf_get_data_dir(g_dataDir, (DWORD)(sizeof(g_dataDir)/sizeof(g_dataDir[0])));
    }
    wf_ensure_dir(g_dataDir);
    /* Grant standard logged-on users write access alongside LocalSystem service */
    ha = GetModuleHandleW(L"ADVAPI32.DLL");
    if(!ha) ha = LoadLibraryW(L"ADVAPI32.DLL");
    if(ha){
        pInitSD pIS = (pInitSD)GetProcAddress(ha, "InitializeSecurityDescriptor");
        pSetDacl pSD = (pSetDacl)GetProcAddress(ha, "SetSecurityDescriptorDacl");
        pSetFSW pFS = (pSetFSW)GetProcAddress(ha, "SetFileSecurityW");
        if(pIS && pSD && pFS){
            BYTE sd[64];
            if(pIS(sd, 1 /*SECURITY_DESCRIPTOR_REVISION*/) && pSD(sd, 1, 0, 0))
                pFS(g_dataDir, 4 /*DACL_SECURITY_INFORMATION*/, sd);
        }
    }
    if(RegCreateKeyExW(HKLM, CFGKEY, 0, 0, 0, KEY_WRITE, 0, &k, &disp) == 0){
        RegSetValueExW(k, L"DataDir", 0, REG_SZ, (const BYTE*)g_dataDir, (wlen(g_dataDir)+1)*2);
        RegCloseKey(k);
    }
    /* Migrate profiles/settings from legacy %SystemDrive%\van if upgrading from u58 */
    wf_get_system_drive(legacyDir, MAX_PATH);
    wf_wcscat(legacyDir, MAX_PATH, L"\\van");
    wf_wcscpy(src, MAX_PATH + 40, legacyDir); wf_wcscat(src, MAX_PATH + 40, L"\\profiles.dat");
    wf_wcscpy(dst, MAX_PATH + 40, g_dataDir); wf_wcscat(dst, MAX_PATH + 40, L"\\profiles.dat");
    CopyFileW(src, dst, 1 /*fail if exists*/);
    wf_wcscpy(src, MAX_PATH + 40, legacyDir); wf_wcscat(src, MAX_PATH + 40, L"\\advanced.dat");
    wf_wcscpy(dst, MAX_PATH + 40, g_dataDir); wf_wcscat(dst, MAX_PATH + 40, L"\\advanced.dat");
    CopyFileW(src, dst, 1);
}

/* register in Add/Remove Programs so the bundled uninstaller can be launched from there */
static void write_uninstall_key(void){
    HKEY k; WCHAR us[400]; DWORD disp, one=1;
    if(RegCreateKeyExW(HKLM, UNINSTKEY, 0,0,0,KEY_WRITE,0,&k,&disp)!=0) return;
    RegSetValueExW(k, L"DisplayName",     0, REG_SZ, (const BYTE*)PRODUCT, (wlen(PRODUCT)+1)*2);
    lstrcpyW(us, g_dir); wcat(us, L"\\"); wcat(us, UNINSTEXE);
    RegSetValueExW(k, L"UninstallString", 0, REG_SZ, (const BYTE*)us, (wlen(us)+1)*2);
    RegSetValueExW(k, L"InstallLocation", 0, REG_SZ, (const BYTE*)g_dir, (wlen(g_dir)+1)*2);
    if(g_dataDir[0])
        RegSetValueExW(k, L"DataDir",     0, REG_SZ, (const BYTE*)g_dataDir, (wlen(g_dataDir)+1)*2);
    RegSetValueExW(k, L"DisplayVersion",  0, REG_SZ, (const BYTE*)L"1.0", 4*2);
    RegSetValueExW(k, L"Publisher",       0, REG_SZ, (const BYTE*)PRODUCT, (wlen(PRODUCT)+1)*2);
    RegSetValueExW(k, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, 4);
    RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, 4);
    RegCloseKey(k);
}

/* enable the shutdown privilege and reboot Windows (classic hotfix finish behaviour) */
static void do_restart(void){
    HANDLE tok; TOKEN_PRIVS tp; LUIDm luid;
    if(OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY, &tok)){
        if(LookupPrivilegeValueW(0, L"SeShutdownPrivilege", &luid)){
            tp.PrivilegeCount=1; tp.Privileges[0].Luid=luid; tp.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(tok, 0, &tp, 0, 0, 0);
        }
        CloseHandle(tok);
    }
    ExitWindowsEx(EWX_REBOOT|EWX_FORCEIFHUNG, 0);
}

/* register the Control Panel applet so a "Wireless Networks" icon shows in Control Panel */
static void register_cpl(void){
    HKEY k; WCHAR cpath[400]; DWORD disp;
    lstrcpyW(cpath, g_dir); wcat(cpath, L"\\"); wcat(cpath, CPLFILE);
    if(RegCreateKeyExW(HKLM, CPLSKEY, 0,0,0,KEY_WRITE,0,&k,&disp)==0){
        RegSetValueExW(k, L"WiFiWizard", 0, REG_SZ, (const BYTE*)cpath, (wlen(cpath)+1)*2);
        RegCloseKey(k);
    }
}

/* Enable SeLoadDriverPrivilege so StartService can load a kernel driver. */
static void enable_load_driver_priv(void){
    HANDLE tok; BYTE luid[8];
    struct { DWORD count; BYTE luid[8]; DWORD attr; } tp;
    if(!OpenProcessToken((HANDLE)-1, TOKEN_ADJ_PRIV|TOKEN_QRY, &tok)) return;
    if(LookupPrivilegeValueW(0, L"SeLoadDriverPrivilege", luid)){
        int i; tp.count=1; for(i=0;i<8;i++) tp.luid[i]=luid[i]; tp.attr=SE_PRIV_ENABLED;
        AdjustTokenPrivileges(tok,0,&tp,sizeof(tp),0,0);
    }
    CloseHandle(tok);
}

/* Install wlset.sys as an auto-start kernel service: copy it into
 * system32\drivers and register + start the service. wzx hand-binds it to the
 * wireless adapter on connect (IOCTL_WLSET_BIND), so no NDIS bind list is
 * needed. Returns 1 on success. */
static int install_wlset_driver(void){
    WCHAR win[260], dst[320], src[320]; HANDLE scm, svc; BYTE* data; DWORD len = 0; int r;
    wf_get_windows_dir(win, 260);
    lstrcpyW(dst, win); wcat(dst, L"\\system32\\drivers\\wlset.sys");
    lstrcpyW(src, g_dir); wcat(src, L"\\wlset.sys");
    /* u62: the running driver is loaded by the kernel, so CopyFileW over it failed and we
     * returned before (re)registering the service. Use the same in-use-safe replace as the
     * payload: unchanged -> nothing to do; changed -> renamed aside or queued for the next
     * boot (an auto-start driver loads after the boot-time file swap). */
    data = read_whole_file(src, &len);
    if(!data){ L("driver: payload copy missing\r\n"); return 0; }
    L("driver:\r\n");
    r = robust_write(dst, data, len);
    HeapFree(GetProcessHeap(), 0, data);
    if(r < 0){ HANDLE t = CreateFileW(dst, GENERIC_READ, 7, 0, OPEN_EXISTING, 0, 0);
               if(t == (HANDLE)-1) return 0;               /* never register a service with no file */
               CloseHandle(t); }
    enable_load_driver_priv();
    scm=OpenSCManagerW(0,0,SC_MANAGER_ALL_ACCESS);
    if(!scm) return 0;
    svc=OpenServiceW(scm, L"wlset", SERVICE_ALL_ACCESS);
    if(!svc) svc=CreateServiceW(scm, L"wlset", L"WiFi Wizard Helper",
        SERVICE_ALL_ACCESS, SERVICE_KERNEL_DRIVER, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
        L"System32\\Drivers\\wlset.sys", 0,0,0,0,0);
    if(svc){ StartServiceW(svc,0,0); CloseServiceHandle(svc); }
    CloseServiceHandle(scm);
    return 1;
}

static const WCHAR SVCNAME[] = L"WiFiWizardSvc";   /* NOT "wzcsvc" -- W2K already has that */
static const WCHAR SVCEXE[]  = L"wifisvc.exe";     /* headless service (no user32/shell32) */
static const WCHAR TRAYEXE[] = L"wifitray.exe";    /* separate logon-session tray (has the GUI) */

/* On an UPDATE the WiFiWizard service is already running and holds wifisvc.exe open,
 * so we must STOP it before extracting the new binary. No-op on a first install.
 * u62: wait up to 10 s (was 3 s, then copy regardless), keep the wizard painted while
 * waiting, and if the service hangs -- or crashed while stopping and is held by Dr. Watson
 * -- terminate its process (PID from QueryServiceStatusEx) so wifisvc.exe is released. */
static void stop_wifisvc_service(void){
    HANDLE scm, svc; SERVICE_STATUS ss; DWORD pid = 0, t0;
    scm=OpenSCManagerW(0,0,SC_MANAGER_ALL_ACCESS);
    if(!scm) return;
    svc=OpenServiceW(scm, SVCNAME, SERVICE_ALL_ACCESS);
    if(svc){
        BYTE sp[64]; DWORD need = 0;
        if(g_QSSEx && g_QSSEx(svc, 0 /*SC_STATUS_PROCESS_INFO*/, sp, sizeof(sp), &need))
            pid = *(DWORD*)(sp + 28);                     /* SERVICE_STATUS_PROCESS.dwProcessId */
        if(QueryServiceStatus(svc, &ss) && ss.dwCurrentState != 1 /*STOPPED*/){
            L("service: stopping"); LX(" pid", pid);
            ControlService(svc, SERVICE_CONTROL_STOP_, &ss);   /* asks ServiceMain to quit */
            t0 = GetTickCount();
            while(GetTickCount() - t0 < 10000){
                if(QueryServiceStatus(svc, &ss) && ss.dwCurrentState == 1) break;
                pump_sleep(150);
            }
            if(ss.dwCurrentState != 1) L("service: did not report STOPPED within 10 s\r\n");
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    if(pid) end_process(pid, 3000, "service process");      /* exe really released */
}

/* ---- closing the other running components before the copy (u62) ---- */
static int enable_privilege(const WCHAR* name){
    HANDLE tok; TOKEN_PRIVS tp; LUIDm luid; int ok = 0;
    if(!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY, &tok)) return 0;
    if(LookupPrivilegeValueW(0, name, &luid)){
        tp.PrivilegeCount=1; tp.Privileges[0].Luid=luid; tp.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
        ok = AdjustTokenPrivileges(tok, 0, &tp, 0, 0, 0);
    }
    CloseHandle(tok);
    return ok;
}

/* Close every window of `cls` (our tray classes) and wait for its process to exit. */
static void close_windows_of_class(const WCHAR* cls){
    int n;
    for(n=0; n<8; n++){
        HWND w = FindWindowW(cls, 0); DWORD pid = 0;
        if(!w) break;
        if(g_WinPid) g_WinPid(w, &pid);
        L("closing "); LW(cls); LX(" pid", pid);
        PostMessageW(w, WM_CLOSE, 0, 0);
        if(pid) end_process(pid, 4000, "tray");
        else    pump_sleep(300);
    }
}

/* The network window (ChooseWirelessNetwork.exe) marks its window with the "W2KWifiVAN"
 * property. Ask it to close -- WM_CLOSE cancels the dialog and the program exits. */
static DWORD g_vanPids[8]; static int g_nVan;
static BOOL __stdcall van_close_cb(HWND w, LPARAM lp){
    DWORD pid = 0; int i;
    (void)lp;
    if(!g_GetProp || !g_GetProp(w, L"W2KWifiVAN")) return 1;
    if(g_WinPid) g_WinPid(w, &pid);
    PostMessageW(w, WM_CLOSE, 0, 0);
    for(i=0; i<g_nVan; i++) if(g_vanPids[i] == pid) return 1;
    if(pid && g_nVan < 8) g_vanPids[g_nVan++] = pid;
    return 1;
}
static void close_van_windows(void){
    int i;
    if(!g_EnumWin) return;
    g_nVan = 0;
    g_EnumWin((PVOID)van_close_cb, 0);
    for(i=0; i<g_nVan; i++){ LX("closing network window pid", g_vanPids[i]); end_process(g_vanPids[i], 4000, "network window"); }
}

/* Last sweep: any process whose program is one of ours (by name, so copies run from older
 * install folders count too), or that was started from the install folder, is ended.
 * Programs that only LOAD one of our files (Explorer/rundll32 with wizcpl.cpl) are left
 * alone -- robust_write() renames such a file aside instead. */
typedef struct { DWORD dwSize, cntUsage, th32ProcessID, th32DefaultHeapID, th32ModuleID, cntThreads,
                 th32ParentProcessID; LONG pcPriClassBase; DWORD dwFlags; WCHAR szExeFile[260]; } PROCENTRY32W_m;
typedef struct { DWORD dwSize, th32ModuleID, th32ProcessID, GlblcntUsage, ProccntUsage; BYTE* modBaseAddr;
                 DWORD modBaseSize; HMODULE hModule; WCHAR szModule[256]; WCHAR szExePath[260]; } MODENTRY32W_m;
static const WCHAR* const OUR_EXES[] = {
    L"wifisvc.exe", L"wifitray.exe", L"ChooseWirelessNetwork.exe", L"WiFiDebug.exe", L"WiFiTray.exe", 0 };
static int process_is_ours(DWORD pid, const WCHAR* exe){
    int i, r = 0, n = wlen(g_dir);
    for(i=0; OUR_EXES[i]; i++) if(wieq(base_name(exe), OUR_EXES[i])) return 1;
    if(g_Snapshot && g_M32First && n > 3){
        HANDLE ms = g_Snapshot(0x8 /*TH32CS_SNAPMODULE*/, pid);
        if(ms != (HANDLE)-1){
            MODENTRY32W_m me; BYTE* z = (BYTE*)&me; int k;
            for(k=0; k<(int)sizeof(me); k++) z[k] = 0;
            me.dwSize = sizeof(me);
            if(g_M32First(ms, &me) && wieq_n(me.szExePath, g_dir, n) && me.szExePath[n] == '\\') r = 1;
            CloseHandle(ms);
        }
    }
    return r;
}
static void end_our_processes(void){
    HANDLE s; PROCENTRY32W_m pe; DWORD self = GetCurrentProcessId(), pids[64]; int n = 0, i, k;
    if(!g_Snapshot || !g_P32First || !g_P32Next) return;
    s = g_Snapshot(0x2 /*TH32CS_SNAPPROCESS*/, 0);
    if(s == (HANDLE)-1) return;
    { BYTE* z = (BYTE*)&pe; for(k=0; k<(int)sizeof(pe); k++) z[k] = 0; }
    pe.dwSize = sizeof(pe);
    if(g_P32First(s, &pe)) do {
        if(pe.th32ProcessID && pe.th32ProcessID != self && n < 64 && process_is_ours(pe.th32ProcessID, pe.szExeFile)){
            pids[n++] = pe.th32ProcessID;
            L("still running: "); LW(pe.szExeFile); LX(" pid", pe.th32ProcessID);
        }
    } while(g_P32Next(s, &pe));
    CloseHandle(s);
    for(i=0; i<n; i++) end_process(pids[i], 1500, "component");
}

static void open_install_log(void){
    WCHAR p[MAX_PATH + 60];
    if(!g_dataDir[0]) return;
    lstrcpyW(p, g_dataDir); wcat(p, L"\\install.log");
    g_log = CreateFileW(p, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if(g_log == (HANDLE)-1) g_log = 0;
    L("=== WiFi Wizard setup u62 ===\r\nInstall folder: "); LW(g_dir); L("\r\n");
}

/* Finish-page wording when something was in use (empty = the normal text). */
static WCHAR g_finishText[720];
static void build_finish_text(void){
    g_finishText[0] = 0;
    if(g_nFailed > 0){
        WCHAR names[140]; int i, n = wlen(g_failedNames);
        for(i=0; i<n && i<120; i++) names[i] = g_failedNames[i];
        names[i] = 0;
        if(n > 120) wcat(names, L"...");
        lstrcpyW(g_finishText, L"Setup finished, but these files are in use and could not be\nupdated:  ");
        wcat(g_finishText, names);
        wcat(g_finishText, L"\n\nRestart Windows, then run Setup again to complete the update.\nDetails: install.log in the WiFi Wizard data folder.");
    } else if(g_nPending > 0){
        lstrcpyW(g_finishText, L"You have successfully completed the WiFi Wizard.\n\nSome files were in use; Windows finishes updating them when it\nrestarts. To restart Windows automatically, click Finish. If you\nwant to restart later, select the Do not restart now check box,\nand then click Finish.");
    }
}

/* Register wifisvc.exe as an interactive, auto-start Win32 service (LocalSystem) so it
 * runs at BOOT -- scanning in the background and auto-reconnecting -- and shows the tray
 * once the shell is up, exactly like XP's wzcsvc. Starts it immediately too, so the port
 * is live without a reboot. */
static int g_svc_running=0;
static int install_wifisvc_service(void){
    WCHAR bin[400]; HANDLE scm, svc;
    lstrcpyW(bin, L"\""); wcat(bin, g_dir); wcat(bin, L"\\"); wcat(bin, SVCEXE); wcat(bin, L"\"");
    scm=OpenSCManagerW(0,0,SC_MANAGER_ALL_ACCESS);
    if(!scm) return 0;
    svc=OpenServiceW(scm, SVCNAME, SERVICE_ALL_ACCESS);
    if(!svc)
        /* Fresh install: headless, non-interactive, auto-start (like XP's wzcsvc). */
        svc=CreateServiceW(scm, SVCNAME, L"WiFi Wizard Wireless Service",
            SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS,
            SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
            bin, 0,0,0,0 /*LocalSystem*/,0);
    else
        /* Update: a prior build registered this service as INTERACTIVE, which made
         * the boot-time process pull in user32/shell32 and fail to start. Flip it
         * to a plain headless Win32 service and repoint it at the new binary. */
        ChangeServiceConfigW(svc, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
            SERVICE_NO_CHANGE, bin, 0,0,0,0,0,0);
    if(svc){ if(StartServiceW(svc,0,0)) g_svc_running=1; CloseServiceHandle(svc); }
    CloseServiceHandle(scm);
    return 1;
}

/* Run-key setup. The service (SCM) can't reliably draw a tray icon at boot -- it lives in
 * a session with no shell -- so the TRAY is a logon instance of wifisvc.exe running in the
 * user's own session. A HKLM Run value launches it (as the user) at every logon. Also drop
 * the old standalone "WiFiTray" value so we never show two icons. */
static void set_tray_autostart(void){
    HKEY k; WCHAR cmd[400];
    /* QUOTE the path: g_dir is "...\WiFi Wizard" (has a space); an unquoted Run value with
     * a space does not launch at logon. */
    cmd[0]=L'"'; cmd[1]=0;
    wcat(cmd, g_dir); wcat(cmd, L"\\"); wcat(cmd, TRAYEXE); wcat(cmd, L"\"");  /* "...\wifitray.exe" */
    if(RegOpenKeyExW(HKLM, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_WRITE, &k)==0){
        RegDeleteValueW(k, L"WiFiTray");           /* legacy value that pointed at wifisvc.exe */
        RegSetValueExW(k, L"WiFiWizardTray", 0, REG_SZ, (const BYTE*)cmd, (wlen(cmd)+1)*2);
        RegCloseKey(k);
    }
}

static void do_install(void){
    WCHAR pf[260];
    /* install dir = %ProgramFiles%\WiFi Wizard */
    if(!wf_get_program_files(pf, 260)){
        if(!wf_get_system_drive(pf, 260)) wf_get_module_dir(0, pf, 260);
    }
    lstrcpyW(g_dir, pf); wcat(g_dir, L"\\"); wcat(g_dir, FOLDER);
    wf_ensure_dir(g_dir);
    init_data_dir();
    open_install_log();                       /* <DataDir>\install.log */
    resolve_upgrade_apis();
    enable_privilege(L"SeDebugPrivilege");    /* lets us end a hung LocalSystem service */
    SendMessageW(g_hProg, PBM_SETRANGE32, 0, 100);
    /* On an UPDATE the running product holds its files open; Windows refuses to overwrite
     * them, and before u62 they were skipped silently (the user kept running the OLD tray,
     * window or service). Close everything first -- politely, then by force -- and wait for
     * each process to really exit. All of this is a no-op on a first install. */
    L("--- closing running WiFi Wizard components ---\r\n");
    close_windows_of_class(L"W2KWifiTray");   /* legacy standalone tray */
    close_windows_of_class(L"W2KWifiSvc");    /* logon tray (wifitray.exe) */
    close_van_windows();                       /* "Choose a wireless network" window */
    stop_wifisvc_service();                    /* the service (escalates if it hangs) */
    end_our_processes();                       /* anything of ours still alive */
    cleanup_leftovers(g_dir);                  /* *.old-* / *.new from an earlier update */
    L("--- copying files ---\r\n");
    g_installed = extract_payload();
    if(g_installed){ set_tray_autostart(); write_uninstall_key(); register_cpl();
                     install_wlset_driver(); install_wifisvc_service();
        /* launch the TRAY now (wifitray.exe, not the service binary!), in THIS user's
         * session, so the icon appears without waiting for a re-logon. Launching wifisvc.exe
         * here was the old mistake -- it ran the service binary as a plain program, which
         * then had to hand off to the tray. Use CreateProcessW for full Unicode support. */
        { WCHAR exe[400], cmd[410]; INST_STARTUPW si; INST_PROCINFO pi; int i;
          for(i=0;i<(int)sizeof(si);i++) ((BYTE*)&si)[i]=0;
          for(i=0;i<(int)sizeof(pi);i++) ((BYTE*)&pi)[i]=0;
          si.cb = sizeof(si);
          lstrcpyW(exe, g_dir); wcat(exe, L"\\"); wcat(exe, TRAYEXE);
          cmd[0]=L'"'; cmd[1]=0; wcat(cmd, exe); wcat(cmd, L"\"");
          if(CreateProcessW(exe, cmd, 0, 0, 0, 0, 0, 0, &si, &pi)){
              if(pi.hThr) CloseHandle(pi.hThr);
              if(pi.hProc) CloseHandle(pi.hProc);
          }
        }
    }
    LX("summary: replaced", (DWORD)g_nReplaced); LX("summary: unchanged", (DWORD)g_nUnchanged);
    LX("summary: finished at restart", (DWORD)g_nPending); LX("summary: FAILED", (DWORD)g_nFailed);
    build_finish_text();
    if(g_log){ CloseHandle(g_log); g_log = 0; }
}

/* ------------------------------------------------------------------ drawing */
static void draw_text(HDC dc, const WCHAR* s, int x,int y,int w,int h, HFONT f, COLORREF col){
    RECT r; r.left=x; r.top=y; r.right=x+w; r.bottom=y+h;
    SelectObject(dc, f); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, col);
    DrawTextW(dc, s, -1, &r, DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
}
static void draw_banner(HDC dc, int bw, int bh){
    /* The genuine XP wireless setup banner (the antenna tile + laptop watermark
     * from xpsp2res.dll bitmap #300), stretched to fill the whole left section --
     * replacing the old hand-drawn globe. */
    unsigned char bi[40+1024]; int i;
    BITMAPINFOHEADER* h=(BITMAPINFOHEADER*)bi;
    h->biSize=40; h->biWidth=BANNER_W; h->biHeight=BANNER_H; h->biPlanes=1; h->biBitCount=8;
    h->biCompression=0; h->biSizeImage=0; h->biXPelsPerMeter=0; h->biYPelsPerMeter=0;
    h->biClrUsed=256; h->biClrImportant=256;
    for(i=0;i<1024;i++) bi[40+i]=banner_pal[i];
    StretchDIBits(dc, 0,0, bw,bh, 0,0, BANNER_W,BANNER_H,
                  banner_bits, bi, 0 /*DIB_RGB_COLORS*/, 0x00CC0020u /*SRCCOPY*/);
    /* product name low on the banner, over the dark-blue area */
    draw_text(dc, PRODUCT, 8, bh-64, bw-12, 44, g_fBanner, RGBv(255,255,255));
}
static void paint(HWND hwnd){
    PAINTSTRUCT ps; HDC dc; RECT rc; int W,H,bw,bh;
    dc=BeginPaint(hwnd,&ps); GetClientRect(hwnd,&rc); W=rc.right; H=rc.bottom;
    bw=150; bh=H-50;
    /* content white */
    { RECT r; r.left=bw; r.top=0; r.right=W; r.bottom=bh; FillRect(dc,&r,g_brWhite); }
    /* bottom bar gray + top etched line */
    { RECT r; r.left=0; r.top=bh; r.right=W; r.bottom=H; FillRect(dc,&r,g_brGray);
      { HPEN p1=CreatePen(0,1,RGBv(128,128,128)),p2=CreatePen(0,1,RGBv(255,255,255)); POINTl pt;
        HGDIOBJ o=SelectObject(dc,p1); MoveToEx(dc,0,bh,&pt); LineTo(dc,W,bh);
        SelectObject(dc,p2); MoveToEx(dc,0,bh+1,&pt); LineTo(dc,W,bh+1);
        SelectObject(dc,o); DeleteObject(p1); DeleteObject(p2); } }
    draw_banner(dc, bw, bh);
    /* page content (right of banner) */
    { int cx=bw+18, cw=W-bw-30; COLORREF blk=RGBv(0,0,0);
      if(g_page==0){
        draw_text(dc, L"Use this wizard to install the following software update:", cx, 18, cw, 40, g_fBody, blk);
        draw_text(dc, PRODUCT, cx, 58, cw, 20, g_fBold, blk);
        draw_text(dc, SUBTITLE, cx, 74, cw, 20, g_fBody, blk);
        draw_text(dc, L"Before you install this update, we recommend that you:", cx, 118, cw, 20, g_fBody, blk);
        draw_text(dc, L"    - Back up your system\n    - Close all open programs", cx, 138, cw, 40, g_fBody, blk);
        draw_text(dc, L"This installs the Windows XP wireless configuration interface\n(\"Choose a wireless network\") and its tray icon on Windows 2000.\n\nTo continue, click Next.", cx, 186, cw, 90, g_fBody, blk);
      } else if(g_page==1){
        draw_text(dc, L"Installing", cx, 18, cw, 20, g_fBold, blk);
        draw_text(dc, L"Please wait while the wizard installs the wireless networking\ncomponents. This may take a moment.", cx, 44, cw, 50, g_fBody, blk);
      } else {
        draw_text(dc, L"Completing the WiFi Wizard", cx, 18, cw, 20, g_fBold, blk);
        if(g_installed && g_finishText[0])
          draw_text(dc, g_finishText, cx, 48, cw, 136, g_fBody, blk);      /* u62: in-use files */
        else if(g_installed)
          draw_text(dc, L"You have successfully completed the WiFi Wizard.\n\nTo apply the changes, the wizard has to restart Windows. To\nrestart Windows automatically, click Finish. If you want to\nrestart later, select the Do not restart now check box, and\nthen click Finish.", cx, 48, cw, 132, g_fBody, blk);
        else
          draw_text(dc, L"Setup could not install the components (the payload could not\nbe read). Click Finish to exit.", cx, 48, cw, 60, g_fBody, blk);
      }
    }
    EndPaint(hwnd,&ps);
}

/* ------------------------------------------------------------------ wndproc */
static void go_page(int pg){
    g_page=pg;
    if(pg==1){ ShowWindow(g_hProg,SW_SHOW); ShowWindow(g_hNoRestart,SW_HIDE);
               EnableWindow(g_hBack,0); EnableWindow(g_hNext,0); }
    else if(pg==2){ ShowWindow(g_hProg,SW_HIDE); ShowWindow(g_hNoRestart, g_installed?SW_SHOW:SW_HIDE);
               EnableWindow(g_hBack,0); EnableWindow(g_hNext,1); SetWindowTextW(g_hNext,L"Finish");
               EnableWindow(g_hCancel,0); }
    InvalidateRect(g_hMain,0,1);
}
static LRESULT WINAPI WndProc(HWND hwnd, UINT m, WPARAM w, LPARAM l){
    if(m==WM_CREATE){
        int W=497,H=350,bw=150,bh=H-50;
        L("WM_CREATE\r\n");
        g_hBack  =CreateWindowExW(0,L"BUTTON",L"< Back",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,250,bh+13,73,23,hwnd,(HMENU)IDBACK,g_hInst,0);
        g_hNext  =CreateWindowExW(0,L"BUTTON",L"Next >",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,323,bh+13,73,23,hwnd,(HMENU)IDNEXT,g_hInst,0);
        g_hCancel=CreateWindowExW(0,L"BUTTON",L"Cancel",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_PUSHBUTTON,416,bh+13,73,23,hwnd,(HMENU)IDCANCEL,g_hInst,0);
        g_hProg  =CreateWindowExW(0,L"msctls_progress32",L"",WS_CHILD,bw+18,110,W-bw-40,18,hwnd,0,g_hInst,0);
        g_hNoRestart=CreateWindowExW(0,L"BUTTON",L"Do not restart now",WS_CHILD|BS_AUTOCHECKBOX,bw+18,190,W-bw-40,20,hwnd,(HMENU)IDNORESTART,g_hInst,0);
        SendMessageW(g_hBack,0x30/*WM_SETFONT*/,(WPARAM)g_fBody,1);
        SendMessageW(g_hNext,0x30,(WPARAM)g_fBody,1);
        SendMessageW(g_hCancel,0x30,(WPARAM)g_fBody,1);
        SendMessageW(g_hNoRestart,0x30,(WPARAM)g_fBody,1);
        EnableWindow(g_hBack,0);
        return 0;
    }
    if(m==WM_PAINT){ L("WM_PAINT\r\n"); paint(hwnd); L("paint done\r\n"); return 0; }
    if(m==WM_COMMAND){
        int id=(int)(w & 0xFFFF);
        if(id==IDCANCEL){ if(g_page!=1){ DestroyWindow(hwnd);} return 0; }
        if(id==IDNEXT){
            if(g_page==0){ go_page(1); UpdateWindow(hwnd); do_install(); go_page(2); }
            else if(g_page==2){
                if(g_installed){
                    int norestart = (SendMessageW(g_hNoRestart,BM_GETCHECK,0,0)==1);
                    if(norestart){
                        /* keep running without a reboot: the WiFiWizard service was already
                         * registered AND started by do_install(), so the tray icon + background
                         * scanning are live now. Nothing else to launch. */
                        DestroyWindow(hwnd);
                    } else {
                        do_restart();        /* reboot to apply; the tray autostarts on boot */
                        DestroyWindow(hwnd);
                    }
                } else {
                    DestroyWindow(hwnd);
                }
            }
            return 0;
        }
        return 0;
    }
    if(m==WM_CLOSE){ if(g_page!=1) DestroyWindow(hwnd); return 0; }
    if(m==WM_DESTROY){ PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd,m,w,l);
}

void __stdcall start(void){
    WNDCLASSW wc; MSGm msg; int sw,sh,x,y,W=497,H=350;
    HMODULE cc; typedef void(WINAPI*pI)(void);
    g_hInst=GetModuleHandleW(0);
    g_log=0;   /* production: logging disabled (set to a CreateFileA handle to debug) */
    L("=== INSTALLER start ===\r\n");
    /* common controls for the progress bar */
    cc=LoadLibraryW(L"comctl32.dll");
    if(cc){ pI ic=(pI)GetProcAddress(cc,"InitCommonControls"); if(ic) ic(); }
    L("comctl done\r\n");
    g_fBody  =CreateFontW(-11,0,0,0,400,0,0,0,1,0,0,0,0,L"Tahoma");
    g_fBold  =CreateFontW(-11,0,0,0,700,0,0,0,1,0,0,0,0,L"Tahoma");
    g_fBanner=CreateFontW(-15,0,0,0,700,0,0,0,1,0,0,0,0,L"Tahoma");
    g_brGray =CreateSolidBrush(RGBv(212,208,200));
    g_brWhite=CreateSolidBrush(RGBv(255,255,255));
    LX("fonts/brushes fBody",(DWORD)g_fBody);
    { BYTE* p=(BYTE*)&wc; int i; for(i=0;i<(int)sizeof(wc);i++) p[i]=0; }
    wc.lpfnWndProc=WndProc; wc.hInstance=g_hInst; wc.lpszClassName=L"WiFiWizardCls";
    wc.hbrBackground=g_brGray;
    wc.hCursor=0;
    LX("RegisterClass atom",(DWORD)RegisterClassW(&wc));
    sw=GetSystemMetrics(0); sh=GetSystemMetrics(1);
    /* account for window frame: client must be WxH, add caption+border (~ 6 + 25) */
    { int fw=W+6, fh=H+26; x=(sw-fw)/2; y=(sh-fh)/2;
      g_hMain=CreateWindowExW(0,L"WiFiWizardCls",PRODUCT,
          WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,
          x,y,fw,fh,0,0,g_hInst,0); }
    LX("CreateWindow hwnd",(DWORD)g_hMain);
    ShowWindow(g_hMain,SW_SHOW); UpdateWindow(g_hMain);
    L("ShowWindow done; entering loop\r\n");
    while(GetMessageW(&msg,0,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    ExitProcess(0);
}
