/* install_vwifi.exe - headless, IDEMPOTENT installer for the vwifi
 * root-enumerated NDIS miniport on Windows 2000.
 *   0) if a Net-class devnode with hardware-id "vwifi" already exists, SKIP
 *      creating another (this is what previously produced the duplicate #2).
 *   1) otherwise create a root devnode of class Net with hardware-id "vwifi"
 *      and register it (DIF_REGISTERDEVICE).
 *   2) UpdateDriverForPlugAndPlayDevices(hwid "vwifi", vwifi.inf) -> installs/
 *      updates + binds the driver, causing NDIS to (re)load vwifi.sys.
 * Logs every step to COM1. setupapi.dll / newdev.dll are bound at runtime.
 */
#include "../port/sdk/wlbase.h"
#include "../port/sdk/wxpath.h"

APIimp VOID  WINAPI ExitProcess(UINT);
APIimp DWORD WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);

typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;
typedef struct _SP_DEVINFO_DATA {
    DWORD cbSize; GUID ClassGuid; DWORD DevInst; DWORD Reserved;
} SP_DEVINFO_DATA, *PSP_DEVINFO_DATA;

#define DICD_GENERATE_ID   0x00000001
#define SPDRP_HARDWAREID   0x00000001
#define DIF_REGISTERDEVICE 0x00000019
#define INSTALLFLAG_FORCE  0x00000001
#define DIGCF_PRESENT      0x00000002
#define OPEN_EXISTING      3
#define GENERIC_WRITE      0x40000000

/* GUID_DEVCLASS_NET = {4D36E972-E325-11CE-BFC1-08002BE10318} */
static const GUID GUID_DEVCLASS_NET =
  { 0x4d36e972, 0xe325, 0x11ce, { 0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18 } };

typedef PVOID (WINAPI *pSetupDiCreateDeviceInfoList)(const GUID*, HWND);
typedef BOOL  (WINAPI *pSetupDiCreateDeviceInfoW)(PVOID, LPCWSTR, const GUID*, LPCWSTR, HWND, DWORD, PSP_DEVINFO_DATA);
typedef BOOL  (WINAPI *pSetupDiSetDeviceRegistryPropertyW)(PVOID, PSP_DEVINFO_DATA, DWORD, const BYTE*, DWORD);
typedef BOOL  (WINAPI *pSetupDiCallClassInstaller)(DWORD, PVOID, PSP_DEVINFO_DATA);
typedef BOOL  (WINAPI *pSetupDiDestroyDeviceInfoList)(PVOID);
typedef BOOL  (WINAPI *pUpdateDriverForPlugAndPlayDevicesW)(HWND, LPCWSTR, LPCWSTR, DWORD, BOOL*);
typedef PVOID (WINAPI *pSetupDiGetClassDevsW)(const GUID*, LPCWSTR, HWND, DWORD);
typedef BOOL  (WINAPI *pSetupDiEnumDeviceInfo)(PVOID, DWORD, PSP_DEVINFO_DATA);
typedef BOOL  (WINAPI *pSetupDiGetDeviceRegistryPropertyW)(PVOID, PSP_DEVINFO_DATA, DWORD, PDWORD, PBYTE, DWORD, PDWORD);

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

static int weqi(const WCHAR*w, const char*a){
    int i=0;
    for(;;){ WCHAR c=w[i]; char d=a[i];
        WCHAR cl=(c>='A'&&c<='Z')?c+32:c; char dl=(d>='A'&&d<='Z')?d+32:d;
        if(cl!=(WCHAR)dl) return 0; if(!c) return 1; i++; }
}

/* count present Net-class devnodes whose hardware-id is "vwifi" */
static int count_existing(PVOID hSetup,
    pSetupDiGetClassDevsW GetClassDevs, pSetupDiEnumDeviceInfo EnumInfo,
    pSetupDiGetDeviceRegistryPropertyW GetProp, pSetupDiDestroyDeviceInfoList DestroyList)
{
    PVOID h; SP_DEVINFO_DATA did; DWORD idx; int n=0, i;
    if(!GetClassDevs||!EnumInfo||!GetProp) return -1;
    h = GetClassDevs(&GUID_DEVCLASS_NET, NULL, NULL, DIGCF_PRESENT);
    if((DWORD)h==0xFFFFFFFF) return -1;
    for(idx=0; ; idx++){
        BYTE buf[256]; DWORD rt=0, need=0;
        for(i=0;i<(int)sizeof(did);i++) ((char*)&did)[i]=0;
        did.cbSize=sizeof(did);
        if(!EnumInfo(h, idx, &did)) break;
        if(!GetProp(h,&did,SPDRP_HARDWAREID,&rt,buf,sizeof(buf),&need)) continue;
        if(weqi((const WCHAR*)buf,"vwifi")) n++;
    }
    if(DestroyList) DestroyList(h);
    return n;
}

void __stdcall start(void)
{
    HMODULE hSetup, hNewdev;
    pSetupDiCreateDeviceInfoList           CreateList;
    pSetupDiCreateDeviceInfoW              CreateInfo;
    pSetupDiSetDeviceRegistryPropertyW     SetProp;
    pSetupDiCallClassInstaller             CallCI;
    pSetupDiDestroyDeviceInfoList          DestroyList;
    pUpdateDriverForPlugAndPlayDevicesW    UpdateDrv;
    pSetupDiGetClassDevsW                  GetClassDevs;
    pSetupDiEnumDeviceInfo                 EnumInfo;
    pSetupDiGetDeviceRegistryPropertyW     GetProp;
    PVOID hDevInfo;
    SP_DEVINFO_DATA did;
    BOOL ok, reboot = FALSE;
    int existing;
    static const WCHAR hwid[] = { 'v','w','i','f','i',0, 0 };
    WCHAR inf[MAX_PATH+40];
    static const WCHAR net[]  = { 'N','E','T', 0 };
    int i;
    wf_get_module_dir(0, inf, MAX_PATH);
    if(inf[0]){ wf_wcscat(inf, MAX_PATH+40, L"\\vwifi.inf"); }
    else { wf_wcscpy(inf, MAX_PATH+40, L"vwifi.inf"); }

    g_com = CreateFileA("COM1", GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    o("\r\n===VWIFI_INSTALL===\r\n");

    hSetup  = LoadLibraryA("setupapi.dll");
    hNewdev = LoadLibraryA("newdev.dll");
    o("setupapi="); ox((DWORD)hSetup); o(" newdev="); ox((DWORD)hNewdev); o("\r\n");
    if(!hSetup || !hNewdev){ o("LoadLibrary failed\r\n"); ExitProcess(1); }

    CreateList  = (pSetupDiCreateDeviceInfoList)GetProcAddress(hSetup,"SetupDiCreateDeviceInfoList");
    CreateInfo  = (pSetupDiCreateDeviceInfoW)GetProcAddress(hSetup,"SetupDiCreateDeviceInfoW");
    SetProp     = (pSetupDiSetDeviceRegistryPropertyW)GetProcAddress(hSetup,"SetupDiSetDeviceRegistryPropertyW");
    CallCI      = (pSetupDiCallClassInstaller)GetProcAddress(hSetup,"SetupDiCallClassInstaller");
    DestroyList = (pSetupDiDestroyDeviceInfoList)GetProcAddress(hSetup,"SetupDiDestroyDeviceInfoList");
    UpdateDrv   = (pUpdateDriverForPlugAndPlayDevicesW)GetProcAddress(hNewdev,"UpdateDriverForPlugAndPlayDevicesW");
    GetClassDevs= (pSetupDiGetClassDevsW)GetProcAddress(hSetup,"SetupDiGetClassDevsW");
    EnumInfo    = (pSetupDiEnumDeviceInfo)GetProcAddress(hSetup,"SetupDiEnumDeviceInfo");
    GetProp     = (pSetupDiGetDeviceRegistryPropertyW)GetProcAddress(hSetup,"SetupDiGetDeviceRegistryPropertyW");
    if(!CreateList||!CreateInfo||!SetProp||!CallCI||!UpdateDrv){ o("GetProcAddress failed\r\n"); ExitProcess(2); }

    /* idempotency: only create a devnode if none exists yet */
    existing = count_existing(hSetup, GetClassDevs, EnumInfo, GetProp, DestroyList);
    o("existing vwifi devnodes="); ox((DWORD)existing); o("\r\n");

    if(existing <= 0){
        hDevInfo = CreateList(&GUID_DEVCLASS_NET, NULL);
        o("CreateDeviceInfoList h="); ox((DWORD)hDevInfo); o("\r\n");
        if((DWORD)hDevInfo == 0xFFFFFFFF){ o("list INVALID\r\n"); ExitProcess(3); }
        for(i=0;i<(int)sizeof(did);i++) ((char*)&did)[i]=0;
        did.cbSize = sizeof(did);
        ok = CreateInfo(hDevInfo, net, &GUID_DEVCLASS_NET, NULL, NULL, DICD_GENERATE_ID, &did);
        o("CreateDeviceInfo ok="); ox(ok); o(" err="); ox(GetLastError()); o("\r\n");
        if(!ok){ ExitProcess(4); }
        ok = SetProp(hDevInfo, &did, SPDRP_HARDWAREID, (const BYTE*)hwid, sizeof(hwid));
        o("SetHardwareID ok="); ox(ok); o(" err="); ox(GetLastError()); o("\r\n");
        if(!ok){ ExitProcess(5); }
        ok = CallCI(DIF_REGISTERDEVICE, hDevInfo, &did);
        o("RegisterDevice ok="); ox(ok); o(" err="); ox(GetLastError()); o("\r\n");
        if(!ok){ ExitProcess(6); }
        if(DestroyList) DestroyList(hDevInfo);
    } else {
        o("devnode already present -> skipping create (idempotent), updating driver only\r\n");
    }

    /* install/update + bind the driver for hardware id "vwifi" from vwifi.inf */
    ok = UpdateDrv(NULL, hwid, inf, INSTALLFLAG_FORCE, &reboot);
    o("UpdateDriver ok="); ox(ok); o(" err="); ox(GetLastError());
    o(" reboot="); ox(reboot); o("\r\n");

    o(ok ? "===VWIFI_INSTALL_OK===\r\n" : "===VWIFI_INSTALL_FAIL===\r\n");
    ExitProcess(ok ? 0 : 7);
}
