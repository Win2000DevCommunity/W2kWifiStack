/* wizcpl.cpl - Control Panel applet for WiFi Wizard. Dropped in %SystemRoot%\system32
 * by the installer; Control Panel then shows a "Wireless Network Setup Wizard" icon
 * (the GENUINE XP wireless-adapter icon, linked in as resource #1 from xpsp2res.dll's
 * RT_ICON #297/298/299) that launches the wireless setup wizard.
 * Freestanding, clang/lld-link + wifi.res. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp BOOL   WINAPI CreateProcessW(LPCWSTR,LPWSTR,PVOID,PVOID,BOOL,DWORD,PVOID,LPCWSTR,PVOID,PVOID);
APIimp HANDLE WINAPI LoadIconW(HANDLE,LPCWSTR);
typedef struct { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                 WORD show, cbr2; PVOID r3; HANDLE in,out,err; } CPL_STARTUPW;
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } CPL_PROCINFO;

#define CPL_INIT       1
#define CPL_GETCOUNT   2
#define CPL_INQUIRE    3
#define CPL_DBLCLK     5
#define CPL_STOP       6
#define CPL_EXIT       7
#define CPL_NEWINQUIRE 8
#define IDI_WIFI       1       /* RT_GROUP_ICON in wifi.res linked into this CPL */

typedef struct { int   idIcon, idName, idInfo; LONG lData; } CPLINFO;
typedef struct { DWORD dwSize, dwFlags, dwHelpContext; LONG lData; HANDLE hIcon;
                 WCHAR szName[32], szInfo[64], szHelpFile[128]; } NEWCPLINFOW;

static HINSTANCE g_hinst;   /* this .cpl's module handle, captured in DllMain */

static int wlen(const WCHAR* s){ int n=0; while(s[n]) n++; return n; }
static void wcat(WCHAR* d, const WCHAR* s){ int n=wlen(d),i=0; while(s[i]){ d[n+i]=s[i]; i++; } d[n+i]=0; }

/* The genuine XP wireless icon, loaded from this module's own resources (the
 * standard, reliable Control Panel icon path -- no CreateIconFromResourceEx). */
static HANDLE wiz_icon(void){
    HANDLE h = LoadIconW(g_hinst, (LPCWSTR)IDI_WIFI);
    if(h) return h;
    return LoadIconW(0,(LPCWSTR)32512);   /* fallback: IDI_APPLICATION */
}

LONG WINAPI CPlApplet(HANDLE hwnd, UINT msg, LONG l1, LONG l2){
    (void)hwnd; (void)l1;
    switch(msg){
      case CPL_INIT:     return 1;              /* init ok */
      case CPL_GETCOUNT: return 1;              /* one applet */
      case CPL_INQUIRE: {                        /* old-style path: icon from resource #1 */
        CPLINFO* ci=(CPLINFO*)l2;
        if(ci){ ci->idIcon=IDI_WIFI; ci->idName=0; ci->idInfo=0; ci->lData=0; }
        return 0; }
      case CPL_NEWINQUIRE: {
        NEWCPLINFOW* n=(NEWCPLINFOW*)l2; int i;
        static const WCHAR NM[]  = L"Wireless Network Setup Wizard";
        static const WCHAR INF[] = L"Set up a wireless network for a home or small office";
        if(!n) return 1;
        { BYTE* p=(BYTE*)n; for(i=0;i<(int)sizeof(*n);i++) p[i]=0; }
        n->dwSize = sizeof(NEWCPLINFOW);
        n->hIcon  = wiz_icon();                   /* genuine XP wireless icon */
        for(i=0;i<31 && NM[i];i++)  n->szName[i]=NM[i];  n->szName[i]=0;
        for(i=0;i<63 && INF[i];i++) n->szInfo[i]=INF[i]; n->szInfo[i]=0;
        return 0; }
      case CPL_DBLCLK: {
        WCHAR exe[MAX_PATH + 80], cmd[MAX_PATH + 96], dir[MAX_PATH];
        CPL_STARTUPW si; CPL_PROCINFO pi; int i;
        for(i=0; i<(int)sizeof(si); i++) ((BYTE*)&si)[i]=0;
        for(i=0; i<(int)sizeof(pi); i++) ((BYTE*)&pi)[i]=0;
        si.cb = sizeof(si);
        dir[0] = 0;
        wf_get_module_dir(g_hinst, dir, MAX_PATH);
        exe[0] = 0;
        if(dir[0]){
            wf_wcscpy(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), dir);
            wf_wcscat(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), L"\\ChooseWirelessNetwork.exe");
        }
        /* try sibling binary in same directory first; fall back to %ProgramFiles%\WiFi Wizard */
        if(!exe[0]){
            if(!wf_get_program_files(dir, MAX_PATH)) wf_get_system_drive(dir, MAX_PATH);
            wf_wcscpy(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), dir);
            wf_wcscat(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), L"\\WiFi Wizard\\ChooseWirelessNetwork.exe");
        }
        cmd[0] = L'"'; cmd[1] = 0;
        wf_wcscat(cmd, (DWORD)(sizeof(cmd)/sizeof(cmd[0])), exe);
        wf_wcscat(cmd, (DWORD)(sizeof(cmd)/sizeof(cmd[0])), L"\" /setup");
        if(!CreateProcessW(exe, cmd, 0, 0, 0, 0, 0, 0, &si, &pi)){
            /* if CPL lived elsewhere (e.g. system32) retry under %ProgramFiles%\WiFi Wizard */
            if(wf_get_program_files(dir, MAX_PATH) || wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WiFiWizard", L"InstallLocation", dir, MAX_PATH)){
                wf_wcscpy(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), dir);
                /* InstallLocation already includes \WiFi Wizard; ProgramFiles needs suffix */
                if(!wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WiFiWizard", L"InstallLocation", exe, (DWORD)(sizeof(exe)/sizeof(exe[0])))){
                    wf_wcscat(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), L"\\WiFi Wizard");
                }
                wf_wcscat(exe, (DWORD)(sizeof(exe)/sizeof(exe[0])), L"\\ChooseWirelessNetwork.exe");
                cmd[0] = L'"'; cmd[1] = 0;
                wf_wcscat(cmd, (DWORD)(sizeof(cmd)/sizeof(cmd[0])), exe);
                wf_wcscat(cmd, (DWORD)(sizeof(cmd)/sizeof(cmd[0])), L"\" /setup");
                if(CreateProcessW(exe, cmd, 0, 0, 0, 0, 0, 0, &si, &pi)){
                    if(pi.hThr) CloseHandle(pi.hThr);
                    if(pi.hProc) CloseHandle(pi.hProc);
                }
            }
        } else {
            if(pi.hThr) CloseHandle(pi.hThr);
            if(pi.hProc) CloseHandle(pi.hProc);
        }
        return 0; }
      case CPL_STOP: case CPL_EXIT: return 0;
    }
    return 0;
}

BOOL WINAPI DllMain(HANDLE h, DWORD r, PVOID x){ (void)r;(void)x; if(!g_hinst) g_hinst=(HINSTANCE)h; return TRUE; }
