/* wzctest.exe - load the ported real XP wzcdlg.dll on Windows 2000 (via the
 * compat shims) and invoke one of its wireless dialogs. Logs to stdout (COM1)
 * so the headless harness can see the result even if the dialog is modal. */
#include "sdk/wlbase.h"
#define STD_OUTPUT_HANDLE ((DWORD)-11)
APIimp HANDLE WINAPI GetStdHandle(DWORD);
APIimp VOID   WINAPI ExitProcess(UINT);

static HANDLE g_out;
static int sl(const char*s){ int n=0; while(s[n])n++; return n; }
static void o(const char*s){ DWORD w; WriteFile(g_out,s,sl(s),&w,NULL); }
static void ohex(DWORD v){ char b[11]; int i; b[0]='0'; b[1]='x'; for(i=9;i>=2;i--){ b[i]="0123456789abcdef"[v&0xF]; v>>=4; } b[10]=0; o(b); }

void __stdcall start(void)
{
    HMODULE h; PVOID p;
    g_out=GetStdHandle(STD_OUTPUT_HANDLE);
    o("wzctest: loading ported XP wzcdlg.dll on Windows 2000\r\n");
    h=LoadLibraryW(L"wzcdlg.dll");
    if(!h){ o("LoadLibrary(wzcdlg.dll) FAILED err="); ohex(GetLastError()); o("\r\n"); ExitProcess(1); }
    o("wzcdlg.dll LOADED OK - real XP wireless binary running on W2K\r\n");
    p=GetProcAddress(h,"FlashConfigRunWizard");
    if(!p){ o("GetProcAddress(FlashConfigRunWizard) failed\r\n"); ExitProcess(2); }
    o("calling FlashConfigRunWizard (XP Wireless Network Setup Wizard)...\r\n");
    ((void(__stdcall*)(HANDLE,PVOID))p)(NULL,NULL);
    o("FlashConfigRunWizard returned\r\n");
    ExitProcess(0);
}
