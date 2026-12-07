/* nstest.exe - load the ported real XP netshell.dll (the SP2 wireless UI binary)
 * on Windows 2000 via the compat shims; report load result + a known export. */
#include "sdk/wlbase.h"
#define STD_OUTPUT_HANDLE ((DWORD)-11)
APIimp HANDLE WINAPI GetStdHandle(DWORD);
APIimp VOID   WINAPI ExitProcess(UINT);
static HANDLE g; static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULL);}
static void ohex(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
void __stdcall start(void){
    HMODULE h; PVOID p;
    g=GetStdHandle(STD_OUTPUT_HANDLE);
    o("nstest: loading ported XP netshell.dll on Windows 2000\r\n");
    h=LoadLibraryW(L"netshell.dll");
    if(!h){ o("LoadLibrary(netshell.dll) FAILED err="); ohex(GetLastError()); o("\r\n"); ExitProcess(1); }
    o("netshell.dll LOADED OK - real XP network-shell binary running on W2K\r\n");
    p=GetProcAddress(h,"NcFreeNetconProperties");
    o(p?"  export NcFreeNetconProperties resolved\r\n":"  (export probe: not found)\r\n");
    ExitProcess(0);
}
