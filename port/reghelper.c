/* reghelper.exe - TEST-ONLY tool: register sibling wifisvc.exe as the real
 * WiFiWizardSvc service (auto-start, interactive, LocalSystem) and start it.
 * Writes <DataDir>\reghelper.log. Not shipped. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp VOID   WINAPI Sleep(DWORD);
APIimp DWORD  WINAPI GetLastError(void);
APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp HANDLE WINAPI OpenSCManagerW(LPCWSTR,LPCWSTR,DWORD);
APIimp HANDLE WINAPI OpenServiceW(HANDLE,LPCWSTR,DWORD);
APIimp HANDLE WINAPI CreateServiceW(HANDLE,LPCWSTR,LPCWSTR,DWORD,DWORD,DWORD,DWORD,LPCWSTR,LPCWSTR,PVOID,LPCWSTR,LPCWSTR,LPCWSTR);
APIimp BOOL   WINAPI StartServiceW(HANDLE,DWORD,PVOID);
APIimp BOOL   WINAPI ControlService(HANDLE,DWORD,LPSERVICE_STATUS);
APIimp BOOL   WINAPI DeleteService(HANDLE);
APIimp BOOL   WINAPI CloseServiceHandle(HANDLE);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI WriteFile(HANDLE,const void*,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI CloseHandle(HANDLE);

static HANDLE g_log;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void L(const char*s){DWORD w; if(g_log&&g_log!=(HANDLE)-1) WriteFile(g_log,s,sl(s),&w,0);}
static void LX(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;L(b);}

void __stdcall start(void){
    HANDLE scm, svc;
    WCHAR lp[MAX_PATH+40], modDir[MAX_PATH], svcBin[MAX_PATH+40];
    wf_make_data_path(lp, MAX_PATH+40, L"reghelper.log");
    g_log=CreateFileW(lp,0x40000000u,3,0,2,0,0);
    L("reghelper: begin\r\n");
    wf_get_module_dir(0, modDir, MAX_PATH);
    if(!modDir[0]) wf_get_data_dir(modDir, MAX_PATH);
    wf_wcscpy(svcBin, MAX_PATH+40, L"\"");
    wf_wcscat(svcBin, MAX_PATH+40, modDir);
    wf_wcscat(svcBin, MAX_PATH+40, L"\\wifisvc.exe\"");

    scm=OpenSCManagerW(0,0,0xF003F);
    if(!scm){ L("OpenSCManager FAIL "); LX(GetLastError()); L("\r\n"); ExitProcess(1); }
    /* clean any previous registration so this is repeatable */
    svc=OpenServiceW(scm, L"WiFiWizardSvc", 0xF01FF);
    if(svc){ SERVICE_STATUS ss; L("existing svc -> stop+delete\r\n");
             ControlService(svc,1,&ss); Sleep(800); DeleteService(svc); CloseServiceHandle(svc); Sleep(500); }
    svc=CreateServiceW(scm, L"WiFiWizardSvc", L"WiFi Wizard Wireless Service",
        0xF01FF, 0x10|0x100 /*WIN32_OWN|INTERACTIVE*/, 2 /*AUTO_START*/, 1 /*ERROR_NORMAL*/,
        svcBin, 0,0,0,0,0);
    if(!svc){ L("CreateService FAIL "); LX(GetLastError()); L("\r\n"); CloseServiceHandle(scm); ExitProcess(2); }
    L("CreateService OK -> StartService\r\n");
    if(StartServiceW(svc,0,0)) L("StartService OK (SCM is launching wifisvc.exe)\r\n");
    else { L("StartService FAIL "); LX(GetLastError()); L("\r\n"); }
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    L("reghelper: done\r\n");
    if(g_log&&g_log!=(HANDLE)-1) CloseHandle(g_log);
    ExitProcess(0);
}
