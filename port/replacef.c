/* replacef.exe - schedule replacement of the (locked) system netshell.dll with
 * the ported XP netshell at the next reboot, via MoveFileEx pending-rename.
 * Resolves module dir and %SystemRoot%\system32 dynamically. Logs to COM1.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp BOOL   WINAPI CopyFileW(LPCWSTR,LPCWSTR,BOOL);
APIimp BOOL   WINAPI MoveFileExW(LPCWSTR,LPCWSTR,DWORD);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);

#define MOVEFILE_REPLACE_EXISTING   0x1
#define MOVEFILE_DELAY_UNTIL_REBOOT 0x4

static HANDLE g;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

static int file_exists_w(const WCHAR* p){
    HANDLE h = CreateFileW(p, 0, 3, 0, 3, 0, 0);
    if(h != (HANDLE)-1){ CloseHandle(h); return 1; }
    return 0;
}

void __stdcall start(void){
    BOOL r = 0;
    WCHAR modDir[MAX_PATH], sysDir[MAX_PATH], src[MAX_PATH+40], staged[MAX_PATH+40], dst[MAX_PATH+40];
    g=CreateFileA("COM1",0x40000000,0,NULL,3,0,NULL);
    o("\r\n===REPLACEF===\r\n");

    wf_get_module_dir(0, modDir, MAX_PATH);
    wf_get_system_dir(sysDir, MAX_PATH);
    wf_wcscpy(dst, MAX_PATH+40, sysDir);
    wf_wcscat(dst, MAX_PATH+40, L"\\netshell.dll");

    wf_wcscpy(staged, MAX_PATH+40, sysDir);
    wf_wcscat(staged, MAX_PATH+40, L"\\netshell_xp.new");

    if(modDir[0]){
        wf_wcscpy(src, MAX_PATH+40, modDir); wf_wcscat(src, MAX_PATH+40, L"\\netshell_w2k.dll");
        if(file_exists_w(src)) r = CopyFileW(src, staged, 0);
        if(!r){
            wf_wcscpy(src, MAX_PATH+40, modDir); wf_wcscat(src, MAX_PATH+40, L"\\netshell.dll");
            if(file_exists_w(src)) r = CopyFileW(src, staged, 0);
        }
    }
    o("stage netshell_xp.new r="); ox((DWORD)r); o(" err="); ox(GetLastError()); o("\r\n");

    if(r){
        r=MoveFileExW(staged, dst, MOVEFILE_REPLACE_EXISTING|MOVEFILE_DELAY_UNTIL_REBOOT);
        o("schedule netshell replace r="); ox((DWORD)r); o(" err="); ox(GetLastError()); o("\r\n");
    }
    o("===REPLACEF_DONE=== (reboot to apply XP netshell as system netshell)\r\n");
    ExitProcess(0);
}
