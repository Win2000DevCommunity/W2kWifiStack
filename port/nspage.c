/* nspage.exe - raise the REAL XP "Wireless Networks" property page on Windows 2000.
 *
 * 1. get vwifi's INetConnection from the machine's registered ConnectionManager
 * 2. create XP netshell's CLanConnectionUi (CLSID_LanConnectionUi)
 * 3. INetConnectionConnectUi::SetConnection(vwifi)
 * 4. INetConnectionPropertyUi2::AddPages(...) -> collects the property-sheet
 *    pages, incl. CWZeroConfPage (the Wireless Networks tab) for a wireless intf
 * 5. PropertySheet() to display them - the genuine XP pages, no stubs.
 *
 * Logs each step to COM1.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
APIimp VOID WINAPI ExitProcess(UINT);
APIimp DWORD WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);


typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;
typedef GUID IID, CLSID;
typedef long HRESULT;
typedef long LPARAM;
typedef void* HPROPSHEETPAGE;

/* ---- COM interfaces (vtable structs) ---- */
typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
} IUnknownVtbl;
typedef struct { IUnknownVtbl* v; } Unk;
typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *CreateInstance)(void*, void*, const IID*, void**);
    HRESULT (WINAPI *LockServer)(void*, BOOL);
} IClassFactoryVtbl;
typedef struct { IClassFactoryVtbl* v; } IClassFactory;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *EnumConnections)(void*, DWORD, void**);
} INetConnectionManagerVtbl;
typedef struct { INetConnectionManagerVtbl* v; } INetConnectionManager;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *Next)(void*, ULONG, void**, ULONG*);
    HRESULT (WINAPI *Skip)(void*, ULONG);
    HRESULT (WINAPI *Reset)(void*);
    HRESULT (WINAPI *Clone)(void*, void**);
} IEnumNetConnectionVtbl;
typedef struct { IEnumNetConnectionVtbl* v; } IEnumNetConnection;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *Connect)(void*);
    HRESULT (WINAPI *Disconnect)(void*);
    HRESULT (WINAPI *Delete)(void*);
    HRESULT (WINAPI *Duplicate)(void*, LPCWSTR, void**);
    HRESULT (WINAPI *GetProperties)(void*, void**);
    HRESULT (WINAPI *GetUiObjectClassId)(void*, CLSID*);
    HRESULT (WINAPI *Rename)(void*, LPCWSTR);
} INetConnectionVtbl;
typedef struct { INetConnectionVtbl* v; } INetConnection;

typedef struct {
    GUID guidId; LPWSTR pszwName; LPWSTR pszwDeviceName;
    int Status; int MediaType; DWORD dwCharacter;
    CLSID clsidThisObject; CLSID clsidUiObject;
} NETCON_PROPERTIES;

/* INetConnectionConnectUi : IUnknown { SetConnection; Connect; Disconnect } */
typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *SetConnection)(void*, void* pConn);
    HRESULT (WINAPI *Connect)(void*, HWND, DWORD);
    HRESULT (WINAPI *Disconnect)(void*, HWND, DWORD);
} INetConnectionConnectUiVtbl;
typedef struct { INetConnectionConnectUiVtbl* v; } INetConnectionConnectUi;

/* INetConnectionPropertyUi2 : IUnknown { AddPages; GetIcon } */
typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *AddPages)(void*, HWND, void* pfn, LPARAM);
    HRESULT (WINAPI *GetIcon)(void*, DWORD, void* phIcon);
} INetConnectionPropertyUi2Vtbl;
typedef struct { INetConnectionPropertyUi2Vtbl* v; } INetConnectionPropertyUi2;

static const CLSID CLSID_ConnectionManager    = {0xBA126AD1,0x2166,0x11D1,{0xB1,0xD0,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const CLSID CLSID_LanConnectionUi       = {0x7007ACC5,0x3202,0x11D1,{0xAA,0xD2,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_IUnknown                = {0x00000000,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_IClassFactory           = {0x00000001,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_INetConnectionManager   = {0xC08956A2,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_INetConnectionConnectUi = {0xC08956B4,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_INetConnectionPropUi2   = {0xC08956B5,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_INetLanConnUiInfo        = {0xC08956B6,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_IShellExtInit            = {0x000214E8,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_IShellPropSheetExt       = {0x000214E9,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const CLSID CLSID_ConnectionsFolder      = {0x7007ACC7,0x3202,0x11D1,{0xAA,0xD2,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID   IID_IShellFolder             = {0x000214E6,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_IPersistFolder           = {0x000214EA,0x0000,0x0000,{0xC0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const IID   IID_INetConnectionUiInfo     = {0xC08956B6,0x1CD3,0x11D1,{0xB1,0xC5,0x00,0x80,0x5F,0xC1,0x27,0x0E}};

typedef HRESULT (WINAPI *pDllGetClassObject)(const CLSID*, const IID*, void**);
typedef HRESULT (WINAPI *pCoInitialize)(void*);
typedef HRESULT (WINAPI *pCoCreateInstance)(const CLSID*, void*, DWORD, const IID*, void**);
typedef void    (WINAPI *pInitCommonControls)(void);
typedef int     (WINAPI *pPropertySheetW)(void*);

/* PROPSHEETHEADERW v1 */
typedef struct {
    DWORD dwSize; DWORD dwFlags; HWND hwndParent; HINSTANCE hInstance;
    HICON hIcon; LPCWSTR pszCaption; UINT nPages; UINT nStartPage;
    HPROPSHEETPAGE* phpage; void* pfnCallback;
} PROPSHEETHEADERW;

static HANDLE g;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}
static void oguid(const CLSID* gpt){ char b[40]; const unsigned char* p=(const unsigned char*)gpt; int i,j=0;
    const char* hx="0123456789ABCDEF";
    unsigned d1=gpt->Data1; unsigned d2=gpt->Data2; unsigned d3=gpt->Data3;
    b[j++]='{';
    for(i=28;i>=0;i-=4) b[j++]=hx[(d1>>i)&0xF]; b[j++]='-';
    for(i=12;i>=0;i-=4) b[j++]=hx[(d2>>i)&0xF]; b[j++]='-';
    for(i=12;i>=0;i-=4) b[j++]=hx[(d3>>i)&0xF]; b[j++]='-';
    for(i=0;i<2;i++){ b[j++]=hx[p[8+i]>>4]; b[j++]=hx[p[8+i]&0xF]; } b[j++]='-';
    for(i=2;i<8;i++){ b[j++]=hx[p[8+i]>>4]; b[j++]=hx[p[8+i]&0xF]; }
    b[j++]='}'; b[j]=0; o(b);
}

static HPROPSHEETPAGE g_pages[24];
static int g_npages=0;
static BOOL __stdcall addpage_cb(HPROPSHEETPAGE hpage, LPARAM lp){
    (void)lp; if(g_npages<24) g_pages[g_npages++]=hpage; return 1;
}

void __stdcall start(void){
    HMODULE hOle, hCc, hNs;
    pCoInitialize CoInit; pCoCreateInstance CoCreate;
    pDllGetClassObject DllGetCO; pInitCommonControls InitCC; pPropertySheetW PropSheet;
    INetConnectionManager* pMgr=0; IEnumNetConnection* pEnum=0;
    void* pConn=0; IClassFactory* pCF=0; Unk* pUnk=0;
    INetConnectionConnectUi* pCUi=0; INetConnectionPropertyUi2* pPUi=0;
    HRESULT hr; ULONG fetched; HWND hwnd;
    CLSID uiclsid; int have_ui=0;
    static const WCHAR cap[] = {'W','i','r','e','l','e','s','s',' ','(','v','w','i','f','i',')',0};

    g = CreateFileA("COM1", 0x40000000, 0, NULL, 3, 0, NULL);
    o("\r\n===NSPAGE===\r\n");

    hOle = LoadLibraryA("ole32.dll");
    CoInit   = (pCoInitialize)GetProcAddress(hOle, "CoInitialize");
    CoCreate = (pCoCreateInstance)GetProcAddress(hOle, "CoCreateInstance");
    CoInit(0);
    hCc = LoadLibraryA("comctl32.dll");
    InitCC    = (pInitCommonControls)GetProcAddress(hCc, "InitCommonControls");
    PropSheet = (pPropertySheetW)GetProcAddress(hCc, "PropertySheetW");
    if(InitCC) InitCC();

    /* 1. vwifi INetConnection from the machine's registered ConnectionManager */
    hr = CoCreate(&CLSID_ConnectionManager, 0, 0x5, &IID_INetConnectionManager, (void**)&pMgr);
    o("ConnectionManager hr="); ox((DWORD)hr); o("\r\n"); if(hr||!pMgr) ExitProcess(1);
    hr = pMgr->v->EnumConnections(pMgr, 1, (void**)&pEnum);
    if(hr||!pEnum){ o("EnumConnections failed\r\n"); ExitProcess(2); }
    fetched=0; hr = pEnum->v->Next(pEnum, 1, &pConn, &fetched);
    o("Next hr="); ox((DWORD)hr); o(" fetched="); ox(fetched); o(" pConn="); ox((DWORD)pConn); o("\r\n");
    if(!pConn){ o("no connection\r\n"); ExitProcess(3); }

    /* read the connection's OWN ui-object CLSID (authoritative, no guessing) */
    { NETCON_PROPERTIES* np=0; INetConnection* nc=(INetConnection*)pConn;
      hr = nc->v->GetProperties(nc, (void**)&np);
      o("GetProperties hr="); ox((DWORD)hr);
      if(!hr && np){ o(" thisObj="); oguid(&np->clsidThisObject);
                     o(" uiObj="); oguid(&np->clsidUiObject);
                     uiclsid = np->clsidUiObject; have_ui=1; }
      o("\r\n");
    }

    /* 2. XP netshell's connection-UI coclass (from module dir or %SystemRoot%\system32) */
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
    DllGetCO = (pDllGetClassObject)GetProcAddress(hNs, "DllGetClassObject");
    hr = DllGetCO(have_ui ? &uiclsid : &CLSID_LanConnectionUi, &IID_IClassFactory, (void**)&pCF);
    o("LanConnectionUi factory hr="); ox((DWORD)hr); o("\r\n"); if(hr||!pCF) ExitProcess(4);
    hr = pCF->v->CreateInstance(pCF, 0, &IID_IUnknown, (void**)&pUnk);
    o("CreateInstance(IUnknown) hr="); ox((DWORD)hr); o(" pUnk="); ox((DWORD)pUnk); o("\r\n");
    if(hr||!pUnk) ExitProcess(5);

    /* 3. PROBE: which interfaces does CLanConnectionUi expose? (discovers how
     * the connection is handed to it) */
    { void* p=0;
      hr=pUnk->v->QueryInterface(pUnk,&IID_INetConnectionConnectUi,&p); o("QI ConnectUi      hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
      p=0; hr=pUnk->v->QueryInterface(pUnk,&IID_INetConnectionPropUi2,&p); o("QI PropertyUi2    hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
      pPUi=(INetConnectionPropertyUi2*)p;
      p=0; hr=pUnk->v->QueryInterface(pUnk,&IID_INetLanConnUiInfo,&p); o("QI LanConnUiInfo   hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
      p=0; hr=pUnk->v->QueryInterface(pUnk,&IID_IShellExtInit,&p); o("QI IShellExtInit   hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
      p=0; hr=pUnk->v->QueryInterface(pUnk,&IID_IShellPropSheetExt,&p); o("QI IShellPropSheet hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
    }
    /* PROBE: XP netshell's ConnectionsFolder {7007ACC7} is the real entry point
     * that creates connection UI objects WITH context + classifies wired/wireless */
    { IClassFactory* fcf=0; void* fobj=0; void* p=0;
      hr=DllGetCO(&CLSID_ConnectionsFolder,&IID_IClassFactory,(void**)&fcf);
      o("ConnectionsFolder factory hr="); ox((DWORD)hr); o(" fcf="); ox((DWORD)fcf); o("\r\n");
      if(!hr && fcf){
        hr=fcf->v->CreateInstance(fcf,0,&IID_IUnknown,&fobj);
        o("  CreateInstance(folder) hr="); ox((DWORD)hr); o(" obj="); ox((DWORD)fobj); o("\r\n");
        if(!hr && fobj){ Unk* fu=(Unk*)fobj;
          p=0; hr=fu->v->QueryInterface(fu,&IID_IShellFolder,&p); o("  QI IShellFolder   hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
          p=0; hr=fu->v->QueryInterface(fu,&IID_IPersistFolder,&p); o("  QI IPersistFolder hr="); ox((DWORD)hr); o(" p="); ox((DWORD)p); o("\r\n");
        }
      }
    }
    if(!pPUi){ o("(no PropertyUi2 on the LAN UI class - needs folder context)\r\n"); ExitProcess(0); }
    hwnd = 0;
    hr = pPUi->v->AddPages(pPUi, hwnd, (void*)addpage_cb, 0);
    o("AddPages hr="); ox((DWORD)hr); o(" pages="); ox((DWORD)g_npages); o("\r\n");

    /* 5. display the real property sheet */
    if(g_npages>0 && PropSheet){
        PROPSHEETHEADERW psh; int i;
        for(i=0;i<(int)sizeof(psh);i++) ((char*)&psh)[i]=0;
        psh.dwSize = 40; psh.dwFlags = 0; psh.hwndParent = 0; psh.hInstance = 0;
        psh.pszCaption = cap; psh.nPages = g_npages; psh.nStartPage = 0;
        psh.phpage = g_pages; psh.pfnCallback = 0;
        o("PropertySheet: showing "); ox((DWORD)g_npages); o(" pages\r\n");
        PropSheet(&psh);
        o("PropertySheet returned\r\n");
    }
    o("===NSPAGE_DONE===\r\n");
    ExitProcess(0);
}
