#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
APIimp VOID   WINAPI ExitProcess(UINT);
APIimp BOOL   WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
static HANDLE com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(com,s,sl(s),&w,0);}
void __stdcall start(void){
  HANDLE h; static BYTE b[8192]; DWORD r,w;
  WCHAR lp[MAX_PATH+40];
  com=CreateFileA("COM1",0x40000000,3,0,3,0,0);
  o("\r\n==WZXLOG==\r\n");
  wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
  h=CreateFileW(lp,0x80000000,3,0,3,0,0);
  if(h==(HANDLE)-1){o("no wzx.log\r\n");ExitProcess(1);}
  while(ReadFile(h,b,sizeof(b),&r,0)&&r){WriteFile(com,b,r,&w,0);}
  CloseHandle(h);
  o("\r\n==END==\r\n");ExitProcess(0);
}
