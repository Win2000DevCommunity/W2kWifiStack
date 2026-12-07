/* uninst.exe - WiFi Wizard uninstaller.
 * Removes the installed files, the tray autostart entry and the Add/Remove
 * Programs registration. Launched from Add/Remove Programs (via its stored
 * UninstallString) or run directly. Finds its own install directory from its
 * module path, so it needs no arguments. Files still locked at removal time are
 * scheduled for deletion on the next restart; the uninstaller stub and the
 * (now empty) program folder likewise self-delete on reboot.
 * Built freestanding (no CRT) with clang/lld-link. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp BOOL   WINAPI DeleteFileW(LPCWSTR);
APIimp BOOL   WINAPI RemoveDirectoryW(LPCWSTR);
APIimp BOOL   WINAPI MoveFileExW(LPCWSTR,LPCWSTR,DWORD);
APIimp LPWSTR WINAPI lstrcpyW(LPWSTR,LPCWSTR);
APIimp int    WINAPI MessageBoxW(HWND,LPCWSTR,LPCWSTR,UINT);
APIimp HWND   WINAPI FindWindowW(LPCWSTR,LPCWSTR);
APIimp BOOL   WINAPI PostMessageW(HWND,UINT,UINT,LONG);
APIimp LONG   WINAPI RegDeleteKeyW(HKEY,LPCWSTR);
/* service control (stop + remove the WiFiWizard service; the rest come from wlbase.h) */
APIimp BOOL   WINAPI ControlService(HANDLE,DWORD,LPSERVICE_STATUS);
APIimp BOOL   WINAPI DeleteService(HANDLE);

#define SC_MANAGER_ALL_ACCESS 0xF003F
#define SERVICE_ALL_ACCESS    0xF01FF
#define SERVICE_CONTROL_STOP_ 1
#define WM_CLOSE              0x10
#define MB_OK                 0x0
#define MB_YESNO              0x4
#define MB_ICONQUESTION       0x20
#define MB_ICONINFORMATION    0x40
#define IDYES                 6
#define MOVEFILE_DELAY_UNTIL_REBOOT 0x4
#define HKLM ((HKEY)0x80000002)

/* installed payload file names (destination names from the installer manifest) */
static const WCHAR* const FILES[] = {
    L"wzcdlg.dll", L"netshell.dll", L"xpsp2res.dll",
    L"k32x.dll", L"uxx.dll", L"nsx.dll", L"wzx.dll",
    L"shc.dll", L"crx.dll", L"d3x.dll", L"d3dx.dll", L"iphx.dll",
    L"ChooseWirelessNetwork.exe", L"WiFiTray.exe", L"wifisvc.exe",
    L"WiFiDebug.exe", L"wizcpl.cpl", L"wlset.sys"
};
#define NFILES ((int)(sizeof(FILES)/sizeof(FILES[0])))

static const WCHAR* const DATA_FILES[] = {
    L"profiles.dat", L"noauto.dat", L"advanced.dat",
    L"wzx.log", L"wifisvc.log", L"wlset-live.log", L"tray.log"
};
#define NDATAFILES ((int)(sizeof(DATA_FILES)/sizeof(DATA_FILES[0])))

static const WCHAR RUNKEY[]    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR UNINSTKEY[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WiFiWizard";
static const WCHAR CPLSKEY[]   = L"Software\\Microsoft\\Windows\\CurrentVersion\\Control Panel\\Cpls";
static const WCHAR CFGKEY[]    = L"Software\\WiFiWizard";

typedef BOOL   (WINAPI *pEnumWin)(PVOID, LONG);
typedef HANDLE (WINAPI *pGetPropW)(HWND, LPCWSTR);
static BOOL __stdcall close_van_cb(HWND hwnd, LONG lp){
    pGetPropW gp = (pGetPropW)(PVOID)lp;
    if(gp && gp(hwnd, L"W2KWifiVAN")){
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
    return 1;
}

static int  wlen(const WCHAR* s){ int n=0; while(s[n]) n++; return n; }
static void wcat(WCHAR* d, const WCHAR* s){ int n=wlen(d),i=0; while(s[i]){ d[n+i]=s[i]; i++; } d[n+i]=0; }

void __stdcall start(void){
    WCHAR self[400], dir[400], dataDir[400], winDir[MAX_PATH], sysDrv[400], path[500];
    int i, pending=0;
    HKEY k; HWND h;

    /* capture shared DataDir BEFORE deleting registry keys */
    dataDir[0] = 0;
    wf_get_data_dir(dataDir, 400);

    /* derive the install directory from our own path (strip "\uninst.exe") */
    GetModuleFileNameW(0, self, 400);
    lstrcpyW(dir, self);
    { int n=wlen(dir); while(n>0 && dir[n-1]!='\\') n--; if(n>0) dir[n-1]=0; else dir[0]=0; }

    if(MessageBoxW(0, L"Are you sure you want to remove WiFi Wizard and all of its components?",
                   L"WiFi Wizard", MB_YESNO|MB_ICONQUESTION) != IDYES)
        ExitProcess(0);

    /* stop + delete the WiFiWizard service so wifisvc.exe unlocks and the service entry
     * disappears (it is NOT "wzcsvc", so W2K's own service is untouched) */
    { HANDLE scm, svc; SERVICE_STATUS ss; int t;
      scm=OpenSCManagerW(0,0,SC_MANAGER_ALL_ACCESS);
      if(scm){
          svc=OpenServiceW(scm, L"WiFiWizardSvc", SERVICE_ALL_ACCESS);
          if(svc){
              ControlService(svc, SERVICE_CONTROL_STOP_, &ss);
              for(t=0;t<20;t++){ if(QueryServiceStatus(svc,&ss) && ss.dwCurrentState==1) break; Sleep(150); }
              DeleteService(svc);
              CloseServiceHandle(svc);
          }
          svc=OpenServiceW(scm, L"wlset", SERVICE_ALL_ACCESS);
          if(svc){
              ControlService(svc, SERVICE_CONTROL_STOP_, &ss);
              for(t=0;t<10;t++){ if(QueryServiceStatus(svc,&ss) && ss.dwCurrentState==1) break; Sleep(100); }
              DeleteService(svc);
              CloseServiceHandle(svc);
          }
          CloseServiceHandle(scm);
      }
      Sleep(300);
    }
    /* stop the logon tray instance (class W2KWifiSvc) and any old standalone tray so the
     * exes unlock */
    h = FindWindowW(L"W2KWifiSvc", 0);
    if(h){ PostMessageW(h, WM_CLOSE, 0, 0); Sleep(600); }
    h = FindWindowW(L"W2KWifiTray", 0);
    if(h){ PostMessageW(h, WM_CLOSE, 0, 0); Sleep(800); }
    /* best-effort: close an open "Choose a wireless network" window (title or language-neutral tag) */
    h = FindWindowW(0, L"Wireless Network Connection");
    if(h){ PostMessageW(h, WM_CLOSE, 0, 0); Sleep(300); }
    { HMODULE hu = GetModuleHandleW(L"USER32.DLL");
      if(hu){
          pEnumWin ew = (pEnumWin)GetProcAddress(hu, "EnumWindows");
          pGetPropW gp = (pGetPropW)GetProcAddress(hu, "GetPropW");
          if(ew && gp) ew((PVOID)close_van_cb, (LONG)(PVOID)gp);
      }
    }

    /* clear the registry first so the Add/Remove Programs entry disappears at once */
    if(RegOpenKeyExW(HKLM, RUNKEY, 0, KEY_WRITE, &k)==0){
        RegDeleteValueW(k, L"WiFiTray"); RegDeleteValueW(k, L"WiFiWizardTray"); RegCloseKey(k);
    }
    if(RegOpenKeyExW(HKLM, CPLSKEY, 0, KEY_WRITE, &k)==0){
        RegDeleteValueW(k, L"WiFiWizard"); RegCloseKey(k);
    }
    RegDeleteKeyW(HKLM, UNINSTKEY);
    RegDeleteKeyW(HKLM, CFGKEY);

    /* remove kernel helper driver copy under %SystemRoot%\system32\drivers\wlset.sys */
    if(wf_get_windows_dir(winDir, MAX_PATH)){
        wf_wcscpy(sysDrv, 400, winDir);
        wf_wcscat(sysDrv, 400, L"\\system32\\drivers\\wlset.sys");
        if(!DeleteFileW(sysDrv)){
            /* only mark pending if file exists and deletion was blocked */
            HANDLE hf = CreateFileW(sysDrv, 0, 3, 0, 3, 0, 0);
            if(hf != (HANDLE)-1){
                CloseHandle(hf);
                if(MoveFileExW(sysDrv, 0, MOVEFILE_DELAY_UNTIL_REBOOT)) pending=1;
            }
        }
    }

    /* delete runtime data/log files in DataDir */
    if(dataDir[0]){
        for(i=0; i<NDATAFILES; i++){
            wf_wcscpy(path, 500, dataDir); wf_wcscat(path, 500, L"\\"); wf_wcscat(path, 500, DATA_FILES[i]);
            if(!DeleteFileW(path)){
                HANDLE hf = CreateFileW(path, 0, 3, 0, 3, 0, 0);
                if(hf != (HANDLE)-1){ CloseHandle(hf); MoveFileExW(path, 0, MOVEFILE_DELAY_UNTIL_REBOOT); }
            }
        }
        if(!RemoveDirectoryW(dataDir)) MoveFileExW(dataDir, 0, MOVEFILE_DELAY_UNTIL_REBOOT);
    }

    /* delete the installed files; if one is still locked, schedule it for reboot */
    for(i=0;i<NFILES;i++){
        lstrcpyW(path, dir); wcat(path, L"\\"); wcat(path, FILES[i]);
        if(!DeleteFileW(path)){
            if(MoveFileExW(path, 0, MOVEFILE_DELAY_UNTIL_REBOOT)) pending=1;
        }
    }

    /* we are still running from uninst.exe, so remove it and the (now empty)
     * folder on the next restart */
    MoveFileExW(self, 0, MOVEFILE_DELAY_UNTIL_REBOOT);
    if(!RemoveDirectoryW(dir)) MoveFileExW(dir, 0, MOVEFILE_DELAY_UNTIL_REBOOT);

    if(pending)
        MessageBoxW(0, L"WiFi Wizard has been removed.\n\nSome files were in use and will be "
                       L"deleted the next time you restart Windows.",
                    L"WiFi Wizard", MB_OK|MB_ICONINFORMATION);
    else
        MessageBoxW(0, L"WiFi Wizard has been removed from your computer.",
                    L"WiFi Wizard", MB_OK|MB_ICONINFORMATION);
    ExitProcess(0);
}
