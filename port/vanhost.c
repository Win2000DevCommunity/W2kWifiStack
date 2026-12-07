/* vanhost.exe - host the ported XP netshell.dll's "Choose a wireless network"
 * (View Available Networks) window on Windows 2000.
 *
 * netshell's VAN entry is the internal thread proc DisplayViewAvailableThread
 * (not exported), at netshell RVA 0x20872. It takes ONE arg: a PCWSTR device
 * instance id of a net-class adapter (it SetupDiOpenDeviceInfo's it, reads the
 * adapter's NetCfgInstanceId GUID, and raises the WZC "available networks" UI,
 * pulling the network list from wzcsapi -> our wzx shim).
 *
 * We: CoInitialize, enumerate the (only) present net adapter to get its instance
 * id, LoadLibrary the ported netshell, and call DisplayViewAvailableThread by
 * RVA. Logs to COM1. Keeps a message loop so the window stays up.
 */
#include "sdk/wlbase.h"

#define DISPLAY_VIEW_AVAILABLE_RVA 0x20872

APIimp VOID  WINAPI ExitProcess(UINT);
APIimp DWORD WINAPI GetLastError(void);

/* ole32 */
typedef HRESULT (WINAPI *pCoInitializeEx)(PVOID, DWORD);
/* setupapi */
typedef PVOID (WINAPI *pSetupDiGetClassDevsW)(const void*, const void*, HWND, DWORD);
typedef BOOL  (WINAPI *pSetupDiEnumDeviceInfo)(PVOID, DWORD, PVOID);
typedef BOOL  (WINAPI *pSetupDiGetDeviceInstanceIdW)(PVOID, PVOID, LPWSTR, DWORD, LPDWORD);
typedef BOOL  (WINAPI *pSetupDiGetDeviceRegistryPropertyW)(PVOID, PVOID, DWORD, LPDWORD, LPBYTE, DWORD, LPDWORD);
typedef BOOL  (WINAPI *pSetupDiDestroyDeviceInfoList)(PVOID);
#define SPDRP_HARDWAREID 0x00000001
/* user32 */
typedef int   (WINAPI *pGetMessageW)(PVOID, HWND, UINT, UINT);
typedef BOOL  (WINAPI *pTranslateMessage)(const void*);
typedef LONG  (WINAPI *pDispatchMessageW)(const void*);
typedef int   (WINAPI *pMessageBoxW)(HWND, LPCWSTR, LPCWSTR, UINT);

#define DIGCF_PRESENT        0x00000002
#define GUID_DEVCLASS_NET_D1 0x4d36e972

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
static void ow(LPCWSTR w){char b[256];int i=0;while(w[i]&&i<255){b[i]=(char)w[i];i++;}b[i]=0;o(b);}

/* GUID_DEVCLASS_NET = {4D36E972-E325-11CE-BFC1-08002BE10318} */
static const BYTE netclass[16] = {0x72,0xe9,0x36,0x4d,0x25,0xe3,0xce,0x11,0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18};

void __stdcall start(void)
{
    HMODULE hole, hsetup, huser, hnet;
    pCoInitializeEx CoInit;
    pSetupDiGetClassDevsW GetClassDevs;
    pSetupDiEnumDeviceInfo EnumDevInfo;
    pSetupDiGetDeviceInstanceIdW GetInstId;
    pSetupDiGetDeviceRegistryPropertyW GetDevProp;
    pSetupDiDestroyDeviceInfoList DestroyList;
    pGetMessageW GetMsg; pTranslateMessage TransMsg; pDispatchMessageW DispMsg;
    PVOID hdev; DWORD idx, need;
    static WCHAR instid[256];
    struct { DWORD cbSize; BYTE classguid[16]; DWORD devinst; DWORD reserved; } did;
    DWORD (WINAPI *DisplayViewAvailable)(PVOID);
    BYTE msg[64];

    g_com = CreateFileA("COM1", 0x40000000, 0, NULL, 3, 0, NULL);
    o("\r\n===VANHOST===\r\n");

    hole = LoadLibraryA("ole32.dll");
    hsetup = LoadLibraryA("setupapi.dll");
    huser = LoadLibraryA("user32.dll");
    CoInit = (pCoInitializeEx)GetProcAddress(hole,"CoInitializeEx");
    GetClassDevs = (pSetupDiGetClassDevsW)GetProcAddress(hsetup,"SetupDiGetClassDevsW");
    EnumDevInfo = (pSetupDiEnumDeviceInfo)GetProcAddress(hsetup,"SetupDiEnumDeviceInfo");
    GetInstId = (pSetupDiGetDeviceInstanceIdW)GetProcAddress(hsetup,"SetupDiGetDeviceInstanceIdW");
    GetDevProp = (pSetupDiGetDeviceRegistryPropertyW)GetProcAddress(hsetup,"SetupDiGetDeviceRegistryPropertyW");
    DestroyList = (pSetupDiDestroyDeviceInfoList)GetProcAddress(hsetup,"SetupDiDestroyDeviceInfoList");
    GetMsg = (pGetMessageW)GetProcAddress(huser,"GetMessageW");
    TransMsg = (pTranslateMessage)GetProcAddress(huser,"TranslateMessage");
    DispMsg = (pDispatchMessageW)GetProcAddress(huser,"DispatchMessageW");

    if(CoInit) CoInit(NULL, 2 /*COINIT_APARTMENTTHREADED*/);
    o("CoInitializeEx done\r\n");

    /* enumerate present net adapters -> instance id of the first one (vwifi) */
    hdev = GetClassDevs((const void*)netclass, NULL, NULL, DIGCF_PRESENT);
    o("SetupDiGetClassDevs h="); ox((DWORD)hdev); o("\r\n");
    if((DWORD)hdev == 0xFFFFFFFF){ o("no net class devs\r\n"); ExitProcess(1); }
    instid[0]=0;
    for(idx=0; ; idx++){
        static WCHAR hwid[256]; WCHAR cur[256]; int j, isv;
        did.cbSize = sizeof(did);
        if(!EnumDevInfo(hdev, idx, &did)) break;
        need=0; cur[0]=0;
        GetInstId(hdev, &did, cur, 256, &need);
        hwid[0]=0; need=0;
        if(GetDevProp) GetDevProp(hdev, &did, SPDRP_HARDWAREID, NULL, (LPBYTE)hwid, sizeof(hwid), &need);
        o("  net dev["); ox(idx); o("] id="); ow(cur); o(" hwid="); ow(hwid); o("\r\n");
        /* match hardware id "vwifi" (case-insensitive-ish) */
        isv=0;
        for(j=0; hwid[j]; j++){
            WCHAR a=hwid[j]|0x20;
            if(a=='v' && (hwid[j+1]|0x20)=='w' && (hwid[j+2]|0x20)=='i' && (hwid[j+3]|0x20)=='f' && (hwid[j+4]|0x20)=='i'){ isv=1; break; }
        }
        if(isv){ for(j=0; cur[j]; j++) instid[j]=cur[j]; instid[j]=0; o("  -> selected vwifi\r\n"); break; }
    }
    if(DestroyList) DestroyList(hdev);
    if(!instid[0]){ o("no instance id\r\n"); ExitProcess(2); }

    /* load ported netshell + call DisplayViewAvailableThread by RVA */
    hnet = LoadLibraryA("netshell.dll");
    o("LoadLibrary(netshell) h="); ox((DWORD)hnet); o("\r\n");
    if(!hnet){ o("netshell load FAILED err="); ox(GetLastError()); o("\r\n"); ExitProcess(3); }
    /* register the ported netshell's COM objects so the VAN's CoCreateInstance
     * (CLSID_... 46C166AA, netshell-internal) resolves to this DLL */
    {
        HRESULT (WINAPI *RegSvr)(void) = (HRESULT (WINAPI*)(void))GetProcAddress(hnet,"DllRegisterServer");
        if(RegSvr){ HRESULT hr = RegSvr(); o("DllRegisterServer hr="); ox((DWORD)hr); o("\r\n"); }
        else o("no DllRegisterServer export\r\n");
    }
    DisplayViewAvailable = (DWORD (WINAPI*)(PVOID))((BYTE*)hnet + DISPLAY_VIEW_AVAILABLE_RVA);
    o("calling DisplayViewAvailableThread(instid)...\r\n");
    DisplayViewAvailable((PVOID)instid);
    o("DisplayViewAvailableThread returned\r\n");

    /* pump messages so the window (if any) stays up */
    while(GetMsg((PVOID)msg, NULL, 0, 0) > 0){ TransMsg(msg); DispMsg(msg); }
    o("message loop ended\r\n");
    ExitProcess(0);
}
