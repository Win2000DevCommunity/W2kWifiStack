/* nsenum.exe - drive the REAL XP netshell connection-manager COM on Windows 2000.
 *
 * Loads the ported XP netshell.dll (private copy, so we get XP's objects, not
 * W2K's), instantiates CLSID_ConnectionManager via its own DllGetClassObject,
 * and enumerates connections through INetConnectionManager::EnumConnections.
 * For each INetConnection it calls GetProperties and logs name/media/character.
 *
 * This is the COM gate the Wireless Networks property page needs: if the real
 * vwifi adapter shows up here, netshell's connection-manager context is live
 * with no stubbed COM. Logs to COM1.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
APIimp VOID WINAPI ExitProcess(UINT);
APIimp DWORD WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);

typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;
typedef GUID IID, CLSID;
typedef long HRESULT;

typedef struct INetConnectionManager INetConnectionManager;
typedef struct IEnumNetConnection   IEnumNetConnection;
typedef struct INetConnection       INetConnection;
typedef struct IClassFactory        IClassFactory;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG   (WINAPI *AddRef)(void*);
    ULONG   (WINAPI *Release)(void*);
    HRESULT (WINAPI *CreateInstance)(void*, void*, const IID*, void**);
    HRESULT (WINAPI *LockServer)(void*, BOOL);
} IClassFactoryVtbl;
struct IClassFactory { IClassFactoryVtbl* v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG   (WINAPI *AddRef)(void*);
    ULONG   (WINAPI *Release)(void*);
    HRESULT (WINAPI *EnumConnections)(void*, DWORD, IEnumNetConnection**);
} INetConnectionManagerVtbl;
struct INetConnectionManager { INetConnectionManagerVtbl* v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG   (WINAPI *AddRef)(void*);
    ULONG   (WINAPI *Release)(void*);
    HRESULT (WINAPI *Next)(void*, ULONG, INetConnection**, ULONG*);
    HRESULT (WINAPI *Skip)(void*, ULONG);
    HRESULT (WINAPI *Reset)(void*);
    HRESULT (WINAPI *Clone)(void*, IEnumNetConnection**);
} IEnumNetConnectionVtbl;
struct IEnumNetConnection { IEnumNetConnectionVtbl* v; };

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG   (WINAPI *AddRef)(void*);
    ULONG   (WINAPI *Release)(void*);
    HRESULT (WINAPI *Connect)(void*);
    HRESULT (WINAPI *Disconnect)(void*);
    HRESULT (WINAPI *Delete)(void*);
    HRESULT (WINAPI *Duplicate)(void*, LPCWSTR, INetConnection**);
    HRESULT (WINAPI *GetProperties)(void*, void**);
    HRESULT (WINAPI *GetUiObjectClassId)(void*, CLSID*);
    HRESULT (WINAPI *Rename)(void*, LPCWSTR);
} INetConnectionVtbl;
struct INetConnection { INetConnectionVtbl* v; };

typedef struct {
    GUID   guidId;
    LPWSTR pszwName;
    LPWSTR pszwDeviceName;
    int    Status;        /* NETCON_STATUS */
    int    MediaType;     /* NETCON_MEDIATYPE: 3 = NCM_LAN */
    DWORD  dwCharacter;   /* NCCF_* */
    CLSID  clsidThisObject;
    CLSID  clsidUiObject;
} NETCON_PROPERTIES;

static const CLSID CLSID_ConnectionManager   = {0xBA126AD1,0x2166,0x11D1,{0xB1,0xD0,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const CLSID CLSID_LanConnectionUi      = {0x7007ACC5,0x3202,0x11D1,{0xAA,0xD2,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_IClassFactory          = {0x00000001,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_INetConnectionManager  = {0xC08956A2,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};

typedef HRESULT (WINAPI *pDllGetClassObject)(const CLSID*, const IID*, void**);
typedef HRESULT (WINAPI *pCoInitialize)(void*);
typedef HRESULT (WINAPI *pCoCreateInstance)(const CLSID*, void*, DWORD, const IID*, void**);

static HANDLE g;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
static void ow(const WCHAR* w){ char b[160]; int i; if(!w){o("(null)");return;} for(i=0;i<159&&w[i];i++) b[i]=(char)w[i]; b[i]=0; o(b); }

void __stdcall start(void){
    HMODULE hOle, hNs;
    pCoInitialize CoInit;
    pCoCreateInstance CoCreate;
    pDllGetClassObject DllGetCO;
    IClassFactory* pCF = 0;
    INetConnectionManager* pMgr = 0;
    IEnumNetConnection* pEnum = 0;
    INetConnection* pConn = 0;
    HRESULT hr; ULONG fetched; int n=0;

    g = CreateFileA("COM1", 0x40000000, 0, NULL, 3, 0, NULL);
    o("\r\n===NSENUM===\r\n");

    hOle = LoadLibraryA("ole32.dll");
    CoInit   = (pCoInitialize)GetProcAddress(hOle, "CoInitialize");
    CoCreate = (pCoCreateInstance)GetProcAddress(hOle, "CoCreateInstance");
    if(CoInit){ hr=CoInit(0); o("CoInitialize hr="); ox((DWORD)hr); o("\r\n"); }

    /* TEST A: the registered (W2K) ConnectionManager enumerates real connections */
    hr = CoCreate(&CLSID_ConnectionManager, 0, 0x5 /*INPROC|LOCAL*/, &IID_INetConnectionManager, (void**)&pMgr);
    o("CoCreateInstance(ConnectionManager) hr="); ox((DWORD)hr); o(" pMgr="); ox((DWORD)pMgr); o("\r\n");
    if(hr || !pMgr){ o("(registered ConnectionManager unavailable)\r\n"); ExitProcess(4); }

    hr = pMgr->v->EnumConnections(pMgr, 1 /*NCME_DEFAULT*/, &pEnum);
    o("EnumConnections hr="); ox((DWORD)hr); o(" pEnum="); ox((DWORD)pEnum); o("\r\n");
    if(hr || !pEnum){ ExitProcess(5); }

    o("--- connections ---\r\n");
    while(1){
        NETCON_PROPERTIES* props = 0;
        fetched = 0;
        hr = pEnum->v->Next(pEnum, 1, &pConn, &fetched);
        if(hr || fetched==0 || !pConn) break;
        hr = pConn->v->GetProperties(pConn, (void**)&props);
        o("  conn: GetProperties hr="); ox((DWORD)hr);
        if(!hr && props){
            o(" name='"); ow(props->pszwName); o("'");
            o(" dev='"); ow(props->pszwDeviceName); o("'");
            o(" media="); ox((DWORD)props->MediaType);
            o(" char="); ox(props->dwCharacter);
        }
        o("\r\n");
        pConn->v->Release(pConn); pConn = 0;
        if(++n > 20) break;
    }
    o("total connections="); ox((DWORD)n); o("\r\n");

    /* TEST B: XP netshell's LanConnectionUi (the wireless property-page UI) */
    {
        WCHAR nsDir[MAX_PATH], nsPath[MAX_PATH+40];
        hNs = 0;
        wf_get_module_dir(0, nsDir, MAX_PATH);
        if(nsDir[0]){
            wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell_w2k.dll");
            hNs = LoadLibraryW(nsPath);
            if(!hNs){ wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell.dll"); hNs = LoadLibraryW(nsPath); }
        }
        if(!hNs){
            wf_get_system_dir(nsDir, MAX_PATH);
            wf_wcscpy(nsPath, MAX_PATH+40, nsDir); wf_wcscat(nsPath, MAX_PATH+40, L"\\netshell.dll");
            hNs = LoadLibraryW(nsPath);
        }
    }
    o("LoadLibrary(xp netshell)="); ox((DWORD)hNs); o(" err="); ox(GetLastError()); o("\r\n");
    if(hNs){
        DllGetCO = (pDllGetClassObject)GetProcAddress(hNs, "DllGetClassObject");
        hr = DllGetCO(&CLSID_LanConnectionUi, &IID_IClassFactory, (void**)&pCF);
        o("XP DllGetClassObject(LanConnectionUi) hr="); ox((DWORD)hr); o(" pCF="); ox((DWORD)pCF); o("\r\n");
    }
    o("===NSENUM_DONE===\r\n");
    ExitProcess(0);
}
