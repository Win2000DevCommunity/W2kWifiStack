/* wifidbg.exe (installed as WiFiDebug.exe) - one-click diagnostic collector.
 *
 * Gathers into <Desktop>\WiFiDebug.txt (or %TEMP%\WiFiDebug.txt) and opens it in Notepad:
 *   1. the wlset kernel trace (read back from \\.\WLSET via IOCTL_WLSET_GETLOG)
 *   1b. mirrored kernel log (<DataDir>\wlset-live.log)
 *   2. UI + wzx.dll connect logs (<DataDir>\wzx.log, %TEMP%\WiFiWizard-ui.log)
 *   3. Windows crash log (Dr. Watson, resolved via registry & shell folders)
 *   4. WiFi tray / service diagnostics and logs
 *   5. ipconfig /all
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp HANDLE WINAPI CreateFileA(const char*,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI WriteFile(HANDLE,const void*,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI CloseHandle(HANDLE);
APIimp VOID   WINAPI ExitProcess(UINT);
APIimp BOOL   WINAPI CreateProcessW(LPCWSTR,LPWSTR,PVOID,PVOID,BOOL,DWORD,PVOID,LPCWSTR,PVOID,PVOID);
APIimp DWORD  WINAPI WaitForSingleObject(HANDLE,DWORD);
APIimp int    WINAPI MessageBoxW(HWND,LPCWSTR,LPCWSTR,UINT);
APIimp DWORD  WINAPI GetFileSize(HANDLE,PVOID);
APIimp DWORD  WINAPI SetFilePointer(HANDLE,LONG,PVOID,DWORD);
APIimp HWND   WINAPI FindWindowW(const WCHAR*, const WCHAR*);
APIimp DWORD  WINAPI GetFileAttributesW(LPCWSTR);

#define GENERIC_READ   0x80000000u
#define GENERIC_WRITE  0x40000000u
#define OPEN_EXISTING  3
#define CREATE_ALWAYS  2
#define IOCTL_WLSET_GETLOG 0x80102418u

typedef struct { DWORD nLength; PVOID lpSecurityDescriptor; BOOL bInheritHandle; } SEC_ATTR_m;
typedef struct { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                 WORD show, cbr2; PVOID r3; HANDLE in,out,err; } STARTUPW_m;   /* 68 bytes */
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } PROCINFO_m;

static HANDLE g_out;
static void zero(void* p,int n){ BYTE* b=(BYTE*)p; int i; for(i=0;i<n;i++) b[i]=0; }
static int  slen(const char* s){ int n=0; while(s[n]) n++; return n; }
static void wr(const char* s){ DWORD n=0; WriteFile(g_out, s, (DWORD)slen(s), &n, 0); }
static void wrn(const char* b, DWORD len){ DWORD n=0; WriteFile(g_out, b, len, &n, 0); }
static void wrw(const WCHAR* ws){ char b[600]; int n=wf_wide_to_utf8(ws, -1, b, sizeof(b)); if(n>0) wrn(b, (DWORD)n); }

/* copy a text file (or its last ~24KB) into the output; returns 1 if it existed */
static int dump_file_tail_w(const WCHAR* path, char* buf, int bufsz){
    HANDLE h = CreateFileW(path, GENERIC_READ, 1, 0, OPEN_EXISTING, 0, 0);
    DWORD sz, r;
    if(h == (HANDLE)-1) return 0;
    sz = GetFileSize(h, 0);
    if(sz != 0xFFFFFFFFu && sz > 24000u){
        SetFilePointer(h, (LONG)(sz - 24000u), 0, 0 /*FILE_BEGIN*/);
        wr("(...showing the last 24 KB - the most recent crash is at the end...)\r\n");
    }
    while(ReadFile(h, buf, (DWORD)bufsz, &r, 0) && r > 0) wrn(buf, r);
    CloseHandle(h);
    return 1;
}

static int try_drwatson_dir(const WCHAR* dirOrFile, char* buf, int bufsz){
    WCHAR path[MAX_PATH + 80];
    int n = wf_wcslen(dirOrFile);
    if(n <= 0) return 0;
    wf_wcscpy(path, MAX_PATH + 80, dirOrFile);
    wf_strip_trailing_slash(path);
    n = wf_wcslen(path);
    /* if registry gave a directory, append \drwtsn32.log; if it gave a .log path, test directly */
    if(n < 4 || !((path[n-4]=='.') && (path[n-3]=='l'||path[n-3]=='L') &&
                  (path[n-2]=='o'||path[n-2]=='O') && (path[n-1]=='g'||path[n-1]=='G'))){
        wf_wcscat(path, MAX_PATH + 80, L"\\drwtsn32.log");
    }
    return dump_file_tail_w(path, buf, bufsz);
}

void __stdcall start(void){
    static char kbuf[16384];
    static char fbuf[8192];
    WCHAR outPath[MAX_PATH + 60], dataDir[MAX_PATH + 40], pbuf[MAX_PATH + 80], base[MAX_PATH];
    SEC_ATTR_m sa;
    HANDLE h; DWORD r;

    wf_get_writable_log_dir(base, MAX_PATH, 1);
    wf_wcscpy(outPath, MAX_PATH + 60, base);
    wf_wcscat(outPath, MAX_PATH + 60, L"\\WiFiDebug.txt");

    sa.nLength = sizeof(sa); sa.lpSecurityDescriptor = 0; sa.bInheritHandle = 1;
    g_out = CreateFileW(outPath, GENERIC_WRITE, 1 /*FILE_SHARE_READ*/, &sa, CREATE_ALWAYS, 0, 0);
    if(g_out == (HANDLE)-1){
        /* emergency fallback to TEMP if Desktop wasn't writable */
        wf_get_temp_file_path(outPath, MAX_PATH + 60, L"WiFiDebug.txt");
        g_out = CreateFileW(outPath, GENERIC_WRITE, 1, &sa, CREATE_ALWAYS, 0, 0);
    }
    if(g_out == (HANDLE)-1){
        MessageBoxW(0, L"Could not create WiFiDebug.txt", L"WiFi Debug", 0x10);
        ExitProcess(1);
    }

    wf_get_data_dir(dataDir, MAX_PATH + 40);

    wr("===== WiFi Wizard debug log =====\r\n");
    wr("(collected by WiFiDebug.exe - send this whole file)\r\n");
    wr("Output path: "); wrw(outPath); wr("\r\n");
    wr("DataDir: "); wrw(dataDir); wr("\r\n\r\n");

    /* 1) wlset kernel trace */
    wr("----- [1] wlset kernel trace (bind / OIDs / association / EAPOL / handshake) -----\r\n");
    h = CreateFileA("\\\\.\\WLSET", GENERIC_READ|GENERIC_WRITE, 3, 0, OPEN_EXISTING, 0, 0);
    if(h != (HANDLE)-1){
        r = 0;
        if(DeviceIoControl(h, IOCTL_WLSET_GETLOG, 0, 0, kbuf, sizeof(kbuf), &r, 0) && r > 0)
            wrn(kbuf, r);
        else
            wr("(the helper returned no trace)\r\n");
        CloseHandle(h);
    } else {
        wr("(could NOT open \\\\.\\WLSET - the wlset helper is not loaded. Restart after\r\n");
        wr(" installing, or it never started - that alone would stop any connection.)\r\n");
    }
    wr("\r\n");

    /* 1b) the crash-surviving mirror of the kernel trace */
    wr("----- [1b] last kernel trace mirrored to disk (survives a BSOD) -----\r\n");
    wf_make_data_path(pbuf, MAX_PATH + 80, L"wlset-live.log");
    if(!dump_file_tail_w(pbuf, fbuf, sizeof(fbuf)))
        wr("(no wlset-live.log yet - the tray mirrors the trace here while connecting.)\r\n");
    wr("\r\n");

    /* 2) wzx/UI connect log */
    wr("----- [2] UI + wzx.dll connect log (startup steps / classification / connect) -----\r\n");
    {
        int a, b;
        wf_make_data_path(pbuf, MAX_PATH + 80, L"wzx.log");
        a = dump_file_tail_w(pbuf, fbuf, sizeof(fbuf));
        wf_get_temp_file_path(pbuf, MAX_PATH + 80, L"WiFiWizard-ui.log");
        b = dump_file_tail_w(pbuf, fbuf, sizeof(fbuf));
        if(!a && !b){
            wr("(no UI log yet - open 'Choose a wireless network' once, then run this again.)\r\n");
        }
    }
    wr("\r\n");

    /* 3) Windows crash log (Dr. Watson) - resolved cleanly for any locale/drive */
    wr("----- [3] Windows crash log (Dr. Watson) -----\r\n");
    {
        int found = 0;
        if(wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\DrWatson", L"LogFilePath", base, MAX_PATH))
            found = try_drwatson_dir(base, fbuf, sizeof(fbuf));
        if(!found && wf_shell_folder_w(CSIDL_COMMON_DOCUMENTS, base, MAX_PATH, 1)){
            wf_wcscat(base, MAX_PATH, L"\\DrWatson");
            found = try_drwatson_dir(base, fbuf, sizeof(fbuf));
        }
        if(!found && wf_shell_folder_w(CSIDL_COMMON_APPDATA, base, MAX_PATH, 1)){
            wf_wcscat(base, MAX_PATH, L"\\Microsoft\\Dr Watson");
            found = try_drwatson_dir(base, fbuf, sizeof(fbuf));
        }
        if(!found){
            wf_get_windows_dir(base, MAX_PATH);
            found = try_drwatson_dir(base, fbuf, sizeof(fbuf));
        }
        if(!found) wr("(no drwtsn32.log found - no app crash has been recorded on this machine.)\r\n");
    }
    wr("\r\n");

    /* 4) WiFi tray & service diagnostics */
    wr("----- [4] WiFi tray icon & service (wifitray.exe / wifisvc.exe) -----\r\n");
    {
        static const WCHAR trayCls[] = L"W2KWifiSvc";
        static const WCHAR oldTrayCls[] = L"W2KWifiTray";
        HWND tw = FindWindowW(trayCls, 0);
        if(!tw) tw = FindWindowW(oldTrayCls, 0);
        if(tw) wr("tray process: RUNNING right now\r\n");
        else   wr("tray process: NOT running right now\r\n");

        {
            HKEY k; WCHAR val[400]; DWORD vt=0, vl=sizeof(val);
            static const WCHAR runkey[]  = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
            if(RegOpenKeyExW(HKEY_LOCAL_MACHINE, runkey, 0, 0x20019u /*KEY_READ*/, &k)==0){
                if(RegQueryValueExW(k, L"WiFiWizardTray", 0, &vt, (PBYTE)val, &vl)==0){
                    val[vl/2 < 399 ? vl/2 : 399] = 0;
                    wr("autostart: REGISTERED (HKLM\\...\\Run\\WiFiWizardTray = "); wrw(val); wr(")\r\n");
                } else {
                    vl = sizeof(val);
                    if(RegQueryValueExW(k, L"WiFiTray", 0, &vt, (PBYTE)val, &vl)==0){
                        val[vl/2 < 399 ? vl/2 : 399] = 0;
                        wr("autostart: REGISTERED (legacy WiFiTray = "); wrw(val); wr(")\r\n");
                    } else {
                        wr("autostart: NOT registered under HKLM...\\Run\r\n");
                    }
                }
                RegCloseKey(k);
            } else {
                wr("autostart: could not open HKLM...\\Run to check\r\n");
            }
        }

        wr("-- wifisvc.log --\r\n");
        wf_make_data_path(pbuf, MAX_PATH + 80, L"wifisvc.log");
        if(!dump_file_tail_w(pbuf, fbuf, sizeof(fbuf)))
            wr("(no wifisvc.log yet)\r\n");

        wr("-- tray.log --\r\n");
        wf_make_data_path(pbuf, MAX_PATH + 80, L"tray.log");
        if(!dump_file_tail_w(pbuf, fbuf, sizeof(fbuf)))
            wr("(no tray.log - using wifitray.exe / wifisvc.log)\r\n");
    }
    wr("\r\n");

    /* 5) ipconfig /all (redirect stdout directly into g_out via CreateProcessW) */
    wr("----- [5] ipconfig /all -----\r\n");
    {
        WCHAR exe[MAX_PATH + 32], cmd[MAX_PATH + 48];
        STARTUPW_m si; PROCINFO_m pi;
        zero(&si, sizeof si); zero(&pi, sizeof pi);
        si.cb = sizeof si;
        si.flags = 1 /*STARTF_USESHOWWINDOW*/ | 0x100 /*STARTF_USESTDHANDLES*/;
        si.show = 0 /*SW_HIDE*/;
        si.out = g_out; si.err = g_out; si.in = 0;
        wf_get_system_dir(exe, MAX_PATH);
        wf_wcscat(exe, MAX_PATH + 32, L"\\ipconfig.exe");
        cmd[0] = L'"'; cmd[1] = 0;
        wf_wcscat(cmd, MAX_PATH + 48, exe);
        wf_wcscat(cmd, MAX_PATH + 48, L"\" /all");
        if(CreateProcessW(exe, cmd, 0,0,1 /*bInheritHandles*/, 0x08000000 /*CREATE_NO_WINDOW*/, 0,0, &si, &pi)){
            WaitForSingleObject(pi.hProc, 10000);
            CloseHandle(pi.hThr); CloseHandle(pi.hProc);
        }
    }
    CloseHandle(g_out);

    /* open it in Notepad using CreateProcessW (supports Unicode paths cleanly) */
    {
        WCHAR npExe[MAX_PATH + 32], npCmd[MAX_PATH + 120];
        STARTUPW_m si; PROCINFO_m pi;
        zero(&si, sizeof si); zero(&pi, sizeof pi);
        si.cb = sizeof si; si.flags = 1; si.show = 1;
        wf_get_windows_dir(npExe, MAX_PATH);
        wf_wcscat(npExe, MAX_PATH + 32, L"\\notepad.exe");
        npCmd[0] = L'"'; npCmd[1] = 0;
        wf_wcscat(npCmd, MAX_PATH + 120, npExe);
        wf_wcscat(npCmd, MAX_PATH + 120, L"\" \"");
        wf_wcscat(npCmd, MAX_PATH + 120, outPath);
        wf_wcscat(npCmd, MAX_PATH + 120, L"\"");
        if(CreateProcessW(npExe, npCmd, 0,0,0, 0, 0,0, &si, &pi)){
            if(pi.hThr) CloseHandle(pi.hThr);
            if(pi.hProc) CloseHandle(pi.hProc);
        }
    }
    ExitProcess(0);
}
