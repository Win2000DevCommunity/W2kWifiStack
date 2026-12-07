/* vwclean.exe - headless cleanup of duplicate vwifi devnodes on Windows 2000.
 * Enumerates present Net-class devices, finds those with hardware-id "vwifi",
 * and removes all but the first (DIF_REMOVE via the class installer = the
 * headless equivalent of Device Manager -> Uninstall). Leaves exactly one.
 * Logs to COM1. setupapi.dll is bound at runtime (no import lib needed).
 */
#include "../port/sdk/wlbase.h"

APIimp VOID WINAPI ExitProcess(UINT);

typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;
typedef struct _SP_DEVINFO_DATA {
    DWORD cbSize; GUID ClassGuid; DWORD DevInst; DWORD Reserved;
} SP_DEVINFO_DATA, *PSP_DEVINFO_DATA;

#define DIGCF_PRESENT      0x00000002
#define SPDRP_HARDWAREID   0x00000001
#define DIF_REMOVE         0x00000005
#define OPEN_EXISTING      3
#define GENERIC_WRITE      0x40000000

static const GUID GUID_DEVCLASS_NET =
  { 0x4d36e972, 0xe325, 0x11ce, { 0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18 } };

typedef PVOID (WINAPI *pSetupDiGetClassDevsW)(const GUID*, LPCWSTR, HWND, DWORD);
typedef BOOL  (WINAPI *pSetupDiEnumDeviceInfo)(PVOID, DWORD, PSP_DEVINFO_DATA);
typedef BOOL  (WINAPI *pSetupDiGetDeviceRegistryPropertyW)(PVOID, PSP_DEVINFO_DATA, DWORD, PDWORD, PBYTE, DWORD, PDWORD);
typedef BOOL  (WINAPI *pSetupDiGetDeviceInstanceIdW)(PVOID, PSP_DEVINFO_DATA, LPWSTR, DWORD, PDWORD);
typedef BOOL  (WINAPI *pSetupDiCallClassInstaller)(DWORD, PVOID, PSP_DEVINFO_DATA);
typedef BOOL  (WINAPI *pSetupDiDestroyDeviceInfoList)(PVOID);

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
static void ow(const WCHAR*w){char b[200];int i;for(i=0;i<199&&w[i];i++)b[i]=(char)w[i];b[i]=0;o(b);}

/* case-insensitive compare of a wide string to ascii literal */
static int weqi(const WCHAR*w, const char*a){
    int i=0;
    for(;;){
        WCHAR c=w[i]; char d=a[i];
        WCHAR cl=(c>='A'&&c<='Z')?c+32:c;
        char  dl=(d>='A'&&d<='Z')?d+32:d;
        if(cl!=(WCHAR)dl) return 0;
        if(!c) return 1;
        i++;
    }
}

void __stdcall start(void)
{
    HMODULE hSetup;
    pSetupDiGetClassDevsW              GetClassDevs;
    pSetupDiEnumDeviceInfo             EnumInfo;
    pSetupDiGetDeviceRegistryPropertyW GetProp;
    pSetupDiGetDeviceInstanceIdW       GetInstId;
    pSetupDiCallClassInstaller         CallCI;
    pSetupDiDestroyDeviceInfoList      DestroyList;
    PVOID hDevInfo;
    SP_DEVINFO_DATA did;
    SP_DEVINFO_DATA matches[8];
    int nmatch=0, i, removed=0;
    DWORD idx;

    g_com = CreateFileA("COM1", GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    o("\r\n===VWCLEAN===\r\n");

    hSetup = LoadLibraryA("setupapi.dll");
    if(!hSetup){ o("no setupapi\r\n"); ExitProcess(1); }
    GetClassDevs = (pSetupDiGetClassDevsW)GetProcAddress(hSetup,"SetupDiGetClassDevsW");
    EnumInfo     = (pSetupDiEnumDeviceInfo)GetProcAddress(hSetup,"SetupDiEnumDeviceInfo");
    GetProp      = (pSetupDiGetDeviceRegistryPropertyW)GetProcAddress(hSetup,"SetupDiGetDeviceRegistryPropertyW");
    GetInstId    = (pSetupDiGetDeviceInstanceIdW)GetProcAddress(hSetup,"SetupDiGetDeviceInstanceIdW");
    CallCI       = (pSetupDiCallClassInstaller)GetProcAddress(hSetup,"SetupDiCallClassInstaller");
    DestroyList  = (pSetupDiDestroyDeviceInfoList)GetProcAddress(hSetup,"SetupDiDestroyDeviceInfoList");
    if(!GetClassDevs||!EnumInfo||!GetProp||!CallCI){ o("GetProcAddress failed\r\n"); ExitProcess(2); }

    hDevInfo = GetClassDevs(&GUID_DEVCLASS_NET, NULL, NULL, DIGCF_PRESENT);
    o("GetClassDevs h="); ox((DWORD)hDevInfo); o("\r\n");
    if((DWORD)hDevInfo==0xFFFFFFFF){ o("list INVALID\r\n"); ExitProcess(3); }

    for(idx=0; ; idx++){
        BYTE buf[256]; DWORD rt=0, need=0; WCHAR iid[128]; DWORD il=0;
        for(i=0;i<(int)sizeof(did);i++) ((char*)&did)[i]=0;
        did.cbSize = sizeof(did);
        if(!EnumInfo(hDevInfo, idx, &did)) break;    /* no more devices */
        if(!GetProp(hDevInfo,&did,SPDRP_HARDWAREID,&rt,buf,sizeof(buf),&need)) continue;
        if(!weqi((const WCHAR*)buf, "vwifi")) continue;  /* first hwid string */
        iid[0]=0;
        if(GetInstId) GetInstId(hDevInfo,&did,iid,128,&il);
        o("  match #"); ox((DWORD)nmatch); o(" inst="); ow(iid); o("\r\n");
        if(nmatch<8){ int b; for(b=0;b<(int)sizeof(did);b++) ((char*)&matches[nmatch])[b]=((char*)&did)[b]; nmatch++; }
    }
    o("total vwifi devnodes="); ox((DWORD)nmatch); o("\r\n");

    /* keep matches[0]; remove the rest */
    for(i=1;i<nmatch;i++){
        BOOL ok = CallCI(DIF_REMOVE, hDevInfo, &matches[i]);
        o("  remove["); ox((DWORD)i); o("] ok="); ox(ok); o(" err="); ox(GetLastError()); o("\r\n");
        if(ok) removed++;
    }
    o("removed="); ox((DWORD)removed); o(" kept="); ox((DWORD)(nmatch?1:0)); o("\r\n");

    if(DestroyList) DestroyList(hDevInfo);
    o("===VWCLEAN_DONE===\r\n");
    ExitProcess(0);
}
