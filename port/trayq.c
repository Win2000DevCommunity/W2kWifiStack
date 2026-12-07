/* trayq.exe - Windows XP wireless system-tray icon on Windows 2000.
 *
 * Shows the real XP "Wireless Network Connection" icon (a resource loaded from
 * the ported XP netshell.dll) in the W2K notification area, with the connection
 * status as the tooltip and a balloon notification on connect - the XP wireless
 * tray experience.  The icon is a plain RT_GROUP_ICON resource, loaded with
 * LoadImage (no COM), so it works even though netshell's HrGetIconFromMediaType
 * is gated behind the connection-manager COM singleton.
 *
 * Status here is driven by the synthetic WZC state; wiring it to live WZC (and
 * netshell's real HrGetNetConExtendedStatusFromGuid) is the next step once the
 * connection-manager COM is initialised via real adapter integration.
 *
 * Logs to COM1.  Push as C:\van\vanq.exe via fileport, run with 'G'.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp DWORD  WINAPI GetLastError(void);
APIimp HMODULE WINAPI LoadLibraryA(LPCSTR);
APIimp PVOID  WINAPI GetProcAddress(HMODULE,LPCSTR);
APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp HMODULE WINAPI GetModuleHandleW(LPCWSTR);
APIimp VOID   WINAPI Sleep(DWORD);

/* user32 */
APIimp WORD   WINAPI RegisterClassW(const void*);
APIimp HWND   WINAPI CreateWindowExW(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,PVOID,HMODULE,PVOID);
APIimp LONG   WINAPI DefWindowProcW(HWND,UINT,UINT,LONG);
APIimp int    WINAPI GetMessageW(PVOID,HWND,UINT,UINT);
APIimp BOOL   WINAPI TranslateMessage(const void*);
APIimp LONG   WINAPI DispatchMessageW(const void*);
APIimp HANDLE WINAPI LoadImageW(HMODULE,LPCWSTR,UINT,int,int,UINT);
APIimp UINT   WINAPI SetTimer(HWND,UINT,UINT,PVOID);
APIimp VOID   WINAPI PostQuitMessage(int);

/* shell32 */
APIimp BOOL   WINAPI Shell_NotifyIconW(DWORD,PVOID);

#define WM_TRAYCB   (0x8000+1)       /* our tray callback message */
#define IMAGE_ICON  1
#define LR_SHARED   0x8000

/* NOTIFYICONDATAW (v3, with balloon fields) */
#pragma pack(push,4)
typedef struct {
    DWORD cbSize;
    HWND  hWnd;
    UINT  uID;
    UINT  uFlags;
    UINT  uCallbackMessage;
    HICON hIcon;
    WCHAR szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    WCHAR szInfo[256];
    UINT  uTimeoutOrVersion;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
} NID;
typedef struct { DWORD style; PVOID lpfnWndProc; int cbCls,cbWnd; HMODULE hInst;
    HICON hIcon; HANDLE hCursor; HANDLE hbrBackground; LPCWSTR lpszMenuName, lpszClassName; } WNDCLASSW;
typedef struct { HWND hwnd; UINT message; UINT wParam; LONG lParam; DWORD time; LONG ptx,pty; } MSG;
#pragma pack(pop)

#define NIF_MESSAGE 1
#define NIF_ICON    2
#define NIF_TIP     4
#define NIF_INFO    0x10
#define NIM_ADD     0
#define NIM_MODIFY  1
#define NIM_DELETE  2
#define NIIF_INFO   1

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,0);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

static HWND  g_hwnd;
static HICON g_icon;
static NID   g_nid;

static void wset(WCHAR* d, const char* s, int cap){ int i; for(i=0;s[i]&&i<cap-1;i++) d[i]=(WCHAR)s[i]; d[i]=0; }

/* the XP netshell wireless icon resource id (iterated empirically) */
#ifndef WLAN_ICON_ID
#define WLAN_ICON_ID 2615   /* XP wireless signal icon, full strength (2610..2615 = bars) */
#endif

static HMODULE g_hNs;
static int     g_state;

/* the XP wireless signal-strength tray icons, strongest -> weakest, then
 * disconnected: resource ids 2615..2610 are the signal bars. */
static const struct { int id; const char* tip; const char* baltitle; const char* baltext; }
g_levels[] = {
    { 2615, "Wireless Network Connection (hp35) - Signal: Excellent", 0, 0 },
    { 2613, "Wireless Network Connection (hp35) - Signal: Good",      0, 0 },
    { 2611, "Wireless Network Connection (hp35) - Signal: Low",       0, 0 },
    { 2610, "Wireless Network Connection - Not connected",
            "Wireless Network Connection", "Disconnected from hp35" },
};

static void apply_level(int s){
    HICON ic = (HICON)LoadImageW(g_hNs, (LPCWSTR)(ULONG)g_levels[s].id, IMAGE_ICON, 16, 16, 0);
    g_nid.hIcon = ic;
    g_nid.uFlags = NIF_ICON|NIF_TIP;
    wset(g_nid.szTip, g_levels[s].tip, 128);
    if(g_levels[s].baltext){                 /* disconnect balloon */
        g_nid.uFlags |= NIF_INFO;
        wset(g_nid.szInfoTitle, g_levels[s].baltitle, 64);
        wset(g_nid.szInfo, g_levels[s].baltext, 256);
        g_nid.dwInfoFlags = NIIF_INFO; g_nid.uTimeoutOrVersion = 8000;
    }
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
    o("tray level "); ox((DWORD)s); o(" icon id="); ox((DWORD)g_levels[s].id); o(" hIcon="); ox((DWORD)ic); o("\r\n");
}

static LONG WINAPI wndproc(HWND h, UINT m, UINT w, LONG l){
    if(m==WM_TRAYCB){
        o("tray event lparam="); ox((DWORD)l); o("\r\n");
        return 0;
    }
    if(m==0x113){                             /* WM_TIMER: step the signal state */
        if(g_state < 3){ g_state++; apply_level(g_state); }
        return 0;
    }
    if(m==2){ PostQuitMessage(0); return 0; } /* WM_DESTROY */
    return DefWindowProcW(h,m,w,l);
}

void __stdcall start(void){
    WNDCLASSW wc; MSG msg; HMODULE hNs; WORD a; int i;
    static const WCHAR cls[] = {'X','P','T','r','a','y','W','n','d',0};

    g_com = CreateFileA("COM1", 0x40000000, 3, 0, 3, 0, 0);
    o("\r\n===TRAYQ===\r\n");

    /* load the XP netshell from module dir or %SystemRoot%\system32 */
    {
        WCHAR nsDir[MAX_PATH], nsPath[MAX_PATH+40];
        hNs = 0;
        wf_get_module_dir(0, nsDir, MAX_PATH);
        if(nsDir[0]){
            wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell_w2k.dll");
            hNs = LoadLibraryW(nsPath);
            if(!hNs){ wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell.dll"); hNs = LoadLibraryW(nsPath); }
        }
        if(!hNs){
            wf_get_system_dir(nsDir, MAX_PATH);
            wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell.dll");
            hNs = LoadLibraryW(nsPath);
        }
    }
    g_hNs = hNs;
    o("LoadLibrary(xp netshell)="); ox((DWORD)hNs); o("\r\n");

    /* register a message window */
    for(i=0;i<(int)sizeof(wc);i++) ((BYTE*)&wc)[i]=0;
    wc.lpfnWndProc = (PVOID)wndproc;
    wc.hInst = GetModuleHandleW(0);
    wc.lpszClassName = cls;
    a = RegisterClassW(&wc);
    o("RegisterClass="); ox((DWORD)a); o("\r\n");
    g_hwnd = CreateWindowExW(0, cls, cls, 0, 0,0,0,0, (HWND)0, 0, wc.hInst, 0);
    o("hwnd="); ox((DWORD)g_hwnd); o("\r\n");

    /* load the real XP wireless icon (resource load, no COM needed) */
    if(hNs) g_icon = (HICON)LoadImageW(hNs, (LPCWSTR)(ULONG)WLAN_ICON_ID, IMAGE_ICON, 16, 16, 0);
    o("wlan icon (id="); ox(WLAN_ICON_ID); o(")="); ox((DWORD)g_icon); o("\r\n");

    /* add the tray icon with a status tooltip */
    for(i=0;i<(int)sizeof(g_nid);i++) ((BYTE*)&g_nid)[i]=0;
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE|NIF_ICON|NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYCB;
    g_nid.hIcon = g_icon;
    wset(g_nid.szTip, "Wireless Network Connection (hp35)", 128);
    o("Shell_NotifyIcon(ADD)="); ox(Shell_NotifyIconW(NIM_ADD, &g_nid)); o("\r\n");

    /* after a moment, raise the XP "connected" balloon */
    Sleep(1500);
    g_nid.uFlags = NIF_INFO;
    wset(g_nid.szInfoTitle, "Wireless Network Connection", 64);
    wset(g_nid.szInfo, "Connected to hp35\r\nSignal strength: Excellent", 256);
    g_nid.dwInfoFlags = NIIF_INFO;
    g_nid.uTimeoutOrVersion = 10000;
    o("Shell_NotifyIcon(balloon)="); ox(Shell_NotifyIconW(NIM_MODIFY, &g_nid)); o("\r\n");

    /* step the signal strength (and finally disconnect) every 4s to show the
     * live tray behaviour: Excellent -> Good -> Low -> Disconnected */
    g_nid.uTimeoutOrVersion = 0;
    SetTimer(g_hwnd, 1, 4000, 0);

    o("entering message loop\r\n");
    while(GetMessageW(&msg, 0, 0, 0) > 0){ TranslateMessage(&msg); DispatchMessageW(&msg); }

    g_nid.uFlags = 0;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    o("===TRAYQ_DONE===\r\n");
    ExitProcess(0);
}
