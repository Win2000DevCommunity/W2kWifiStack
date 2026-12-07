#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp BOOL   WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);

static HANDLE com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(com,s,sl(s),&w,0);}

static HANDLE open_drwatson_dir(const WCHAR* dirOrFile){
    WCHAR path[MAX_PATH+80]; int n;
    if(!dirOrFile || !dirOrFile[0]) return (HANDLE)-1;
    wf_wcscpy(path, MAX_PATH+80, dirOrFile);
    wf_strip_trailing_slash(path);
    n = wf_wcslen(path);
    if(n < 4 || !((path[n-4]=='.') && (path[n-3]=='l'||path[n-3]=='L') &&
                  (path[n-2]=='o'||path[n-2]=='O') && (path[n-1]=='g'||path[n-1]=='G'))){
        wf_wcscat(path, MAX_PATH+80, L"\\drwtsn32.log");
    }
    return CreateFileW(path, 0x80000000u, 1, 0, 3, 0, 0);
}

void __stdcall start(void){
    HANDLE h = (HANDLE)-1; static BYTE buf[8192]; DWORD r,w;
    WCHAR base[MAX_PATH];
    com=CreateFileA("COM1",0x40000000,0,0,3,0,0);
    o("\r\n===DRWATSON BEGIN===\r\n");
    if(wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\DrWatson", L"LogFilePath", base, MAX_PATH))
        h = open_drwatson_dir(base);
    if(h==(HANDLE)-1 && wf_shell_folder_w(CSIDL_COMMON_DOCUMENTS, base, MAX_PATH, 1)){
        wf_wcscat(base, MAX_PATH, L"\\DrWatson");
        h = open_drwatson_dir(base);
    }
    if(h==(HANDLE)-1 && wf_shell_folder_w(CSIDL_COMMON_APPDATA, base, MAX_PATH, 1)){
        wf_wcscat(base, MAX_PATH, L"\\Microsoft\\Dr Watson");
        h = open_drwatson_dir(base);
    }
    if(h==(HANDLE)-1){
        wf_get_windows_dir(base, MAX_PATH);
        h = open_drwatson_dir(base);
    }
    if(h==(HANDLE)-1){ o("no drwatson log found\r\n"); ExitProcess(1); }
    while(ReadFile(h,buf,sizeof(buf),&r,0) && r){ WriteFile(com,buf,r,&w,0); }
    CloseHandle(h);
    o("\r\n===DRWATSON END===\r\n");
    ExitProcess(0);
}
