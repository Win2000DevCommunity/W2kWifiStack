/* vwdiag.exe - diagnose the vwifi adapter install on W2K.
 * Reports: the vwifi service state, and every Net-class adapter's DriverDesc +
 * NetCfgInstanceId (GUID) from the registry, so we can see whether vwifi
 * registered as a network adapter and whether its driver started.
 * Logs to COM1.  Push as C:\van\vanq.exe via fileport, run with 'G'. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp DWORD  WINAPI GetLastError(void);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
/* OpenSCManagerW/OpenServiceW/QueryServiceStatus/CloseServiceHandle and the
 * Reg* functions + SERVICE_STATUS are declared in wlbase.h */

#define HKLM     ((HKEY)0x80000002)
#define KEY_READ 0x20019

typedef SERVICE_STATUS SS;

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,0);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
/* print a wide reg string as ascii */
static void ow(const WCHAR* w){ char b[160]; int i; for(i=0;i<159&&w[i];i++) b[i]=(char)w[i]; b[i]=0; o(b); }

static void dumpval(HKEY k, const WCHAR* name){
    BYTE buf[320]; DWORD t=0, cb=sizeof(buf)-2;
    if(RegQueryValueExW(k, name, 0, &t, buf, &cb)==0){ buf[cb]=0; buf[cb+1]=0; ow((WCHAR*)buf); }
    else o("(none)");
}

void __stdcall start(void){
    HANDLE scm, svc; SS ss; HKEY hClass, hSub; int i;
    static const WCHAR svcName[] = {'v','w','i','f','i',0};
    static const WCHAR classPath[] = {'S','Y','S','T','E','M','\\','C','u','r','r','e','n','t','C','o','n','t','r','o','l','S','e','t','\\','C','o','n','t','r','o','l','\\','C','l','a','s','s','\\','{','4','D','3','6','E','9','7','2','-','E','3','2','5','-','1','1','C','E','-','B','F','C','1','-','0','8','0','0','2','B','E','1','0','3','1','8','}',0};
    static const WCHAR vDriverDesc[] = {'D','r','i','v','e','r','D','e','s','c',0};
    static const WCHAR vInstId[]     = {'N','e','t','C','f','g','I','n','s','t','a','n','c','e','I','d',0};
    static const WCHAR vChar[]       = {'C','h','a','r','a','c','t','e','r','i','s','t','i','c','s',0};

    /* write to the wzx.log file (dumped over COM2 by fileport 'D'); COM1 is held
     * by the fileport listener after reboot so its writes are lost */
    { WCHAR lp[MAX_PATH+40]; wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
      g_com = CreateFileW(lp, 0x40000000, 3, 0, 2 /*CREATE_ALWAYS*/, 0, 0); }
    o("\r\n===VWDIAG===\r\n");

    /* 1. vwifi service state */
    scm = OpenSCManagerW(0,0,1);
    o("OpenSCManager="); ox((DWORD)scm); o("\r\n");
    svc = OpenServiceW(scm, svcName, 0x4 /*SERVICE_QUERY_STATUS*/);
    o("OpenService(vwifi)="); ox((DWORD)svc); o(" err="); ox(GetLastError()); o("\r\n");
    if(svc && svc!=(HANDLE)-1){
        for(i=0;i<(int)sizeof(ss);i++)((BYTE*)&ss)[i]=0;
        if(QueryServiceStatus(svc,&ss)){
            o("  svc state="); ox(ss.dwCurrentState);
            o(" (1=STOPPED 2=START_PEND 4=RUNNING) win32exit="); ox(ss.dwWin32ExitCode);
            o(" specexit="); ox(ss.dwServiceSpecificExitCode); o("\r\n");
        } else { o("  QueryServiceStatus failed err="); ox(GetLastError()); o("\r\n"); }
    }

    /* 2. Net class adapters */
    o("--- Net-class adapters ---\r\n");
    if(RegOpenKeyExW(HKLM, classPath, 0, KEY_READ, &hClass)==0){
        WCHAR sub[64]; DWORD idx=0, cch;
        for(idx=0;idx<64;idx++){
            cch=64;
            if(RegEnumKeyExW(hClass, idx, sub, &cch, 0,0,0,0)!=0) break;
            if(sub[0]<'0'||sub[0]>'9') continue;      /* only the 0000.. devnodes */
            if(RegOpenKeyExW(hClass, sub, 0, KEY_READ, &hSub)==0){
                o("  ["); ow(sub); o("] DriverDesc='"); dumpval(hSub, vDriverDesc);
                o("' NetCfgId='"); dumpval(hSub, vInstId);
                o("' Char="); dumpval(hSub, vChar); o("\r\n");
                RegCloseKey(hSub);
            }
        }
        RegCloseKey(hClass);
    } else o("  (cannot open Net class key)\r\n");

    o("===VWDIAG_DONE===\r\n");
    ExitProcess(0);
}
