/* nsfolder.exe - raise the real XP connection property sheet (incl. the Wireless
 * Networks page) on Windows 2000, by driving XP netshell's own ConnectionsFolder.
 *
 * The connection UI object only exposes its property interfaces once the FOLDER
 * creates it with context (and the folder is where wired/wireless classification
 * happens). So: create XP netshell's ConnectionsFolder -> enumerate -> take the
 * (single) vwifi connection pidl -> GetUIObjectOf(IShellPropSheetExt) -> AddPages
 * -> PropertySheet. Logs each step to COM1.
 */
#include "sdk/wlbase.h"
APIimp VOID WINAPI ExitProcess(UINT);
APIimp BOOL WINAPI CopyFileA(LPCSTR,LPCSTR,BOOL);

typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;
typedef GUID IID, CLSID;
typedef long HRESULT; typedef long LPARAM;
typedef void* HPROPSHEETPAGE; typedef void* LPITEMIDLIST;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
} IUnknownVtbl; typedef struct { IUnknownVtbl* v; } Unk;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *CreateInstance)(void*, void*, const IID*, void**);
    HRESULT (WINAPI *LockServer)(void*, BOOL);
} IClassFactoryVtbl; typedef struct { IClassFactoryVtbl* v; } IClassFactory;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *ParseDisplayName)(void*, HWND, void*, LPWSTR, ULONG*, void**, ULONG*);
    HRESULT (WINAPI *EnumObjects)(void*, HWND, DWORD, void**);
    HRESULT (WINAPI *BindToObject)(void*, void*, void*, const IID*, void**);
    HRESULT (WINAPI *BindToStorage)(void*, void*, void*, const IID*, void**);
    HRESULT (WINAPI *CompareIDs)(void*, LPARAM, void*, void*);
    HRESULT (WINAPI *CreateViewObject)(void*, HWND, const IID*, void**);
    HRESULT (WINAPI *GetAttributesOf)(void*, UINT, void**, ULONG*);
    HRESULT (WINAPI *GetUIObjectOf)(void*, HWND, UINT, void**, const IID*, UINT*, void**);
    HRESULT (WINAPI *GetDisplayNameOf)(void*, void*, DWORD, void*);
    HRESULT (WINAPI *SetNameOf)(void*, HWND, void*, LPCWSTR, DWORD, void**);
} IShellFolderVtbl; typedef struct { IShellFolderVtbl* v; } IShellFolder;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *GetClassID)(void*, CLSID*);
    HRESULT (WINAPI *Initialize)(void*, void*);
} IPersistFolderVtbl; typedef struct { IPersistFolderVtbl* v; } IPersistFolder;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *Next)(void*, ULONG, void**, ULONG*);
    HRESULT (WINAPI *Skip)(void*, ULONG);
    HRESULT (WINAPI *Reset)(void*);
    HRESULT (WINAPI *Clone)(void*, void**);
} IEnumIDListVtbl; typedef struct { IEnumIDListVtbl* v; } IEnumIDList;

typedef struct {
    HRESULT (WINAPI *QueryInterface)(void*, const IID*, void**);
    ULONG (WINAPI *AddRef)(void*); ULONG (WINAPI *Release)(void*);
    HRESULT (WINAPI *AddPages)(void*, void*, LPARAM);
    HRESULT (WINAPI *ReplacePage)(void*, UINT, void*, LPARAM);
} IShellPropSheetExtVtbl; typedef struct { IShellPropSheetExtVtbl* v; } IShellPropSheetExt;

static const CLSID CLSID_ConnectionsFolder = {0x7007ACC7,0x3202,0x11D1,{0xAA,0xD2,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const CLSID CLSID_ConnectionManager = {0xBA126AD1,0x2166,0x11D1,{0xB1,0xD0,0x00,0x80,0x5F,0xC1,0x27,0x0E}};
static const IID IID_IUnknown            = {0,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const IID IID_IClassFactory       = {1,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const IID IID_IShellFolder        = {0x000214E6,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const IID IID_IPersistFolder      = {0x000214EA,0,0,{0xC0,0,0,0,0,0,0,0x46}};
static const IID IID_IShellPropSheetExt  = {0x000214E9,0,0,{0xC0,0,0,0,0,0,0,0x46}};

typedef HRESULT (WINAPI *pDllGetClassObject)(const CLSID*, const IID*, void**);
typedef HRESULT (WINAPI *pCoInitialize)(void*);
typedef HRESULT (WINAPI *pCoCreateInstance)(const CLSID*, void*, DWORD, const IID*, void**);
typedef void    (WINAPI *pInitCommonControls)(void);
typedef int     (WINAPI *pPropertySheetW)(void*);
typedef HRESULT (WINAPI *pSHGetSpecialFolderLocation)(HWND, int, LPITEMIDLIST*);
typedef HRESULT (WINAPI *pSHGetDesktopFolder)(IShellFolder**);

typedef struct {
    DWORD dwSize; DWORD dwFlags; HWND hwndParent; HINSTANCE hInstance;
    HICON hIcon; LPCWSTR pszCaption; UINT nPages; UINT nStartPage;
    HPROPSHEETPAGE* phpage; void* pfnCallback;
} PROPSHEETHEADERW;

static HANDLE g;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULL);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

static HPROPSHEETPAGE g_pages[24]; static int g_npages=0;
static BOOL __stdcall addpage_cb(HPROPSHEETPAGE h, LPARAM lp){ (void)lp; if(g_npages<24) g_pages[g_npages++]=h; return 1; }

void __stdcall start(void){
    HMODULE hOle,hCc,hSh;
    pCoInitialize CoInit; pCoCreateInstance CoCreate; pInitCommonControls InitCC; pPropertySheetW PropSheet;
    pSHGetSpecialFolderLocation SHGetSFL; pSHGetDesktopFolder SHGetDesk;
    IShellFolder* pF=0; IPersistFolder* pPF=0;
    IEnumIDList* pEnum=0; IShellPropSheetExt* pExt=0;
    void* childPidl=0; LPITEMIDLIST pidlConn=0;
    HRESULT hr; ULONG fetched; int i;

    g=CreateFileA("COM1",0x40000000,0,NULL,3,0,NULL);
    o("\r\n===NSFOLDER===\r\n");

    hOle=LoadLibraryA("ole32.dll");  CoInit=(pCoInitialize)GetProcAddress(hOle,"CoInitialize");
    CoCreate=(pCoCreateInstance)GetProcAddress(hOle,"CoCreateInstance"); CoInit(0);
    hCc=LoadLibraryA("comctl32.dll"); InitCC=(pInitCommonControls)GetProcAddress(hCc,"InitCommonControls");
    PropSheet=(pPropertySheetW)GetProcAddress(hCc,"PropertySheetW"); if(InitCC) InitCC();
    hSh=LoadLibraryA("shell32.dll");
    SHGetSFL=(pSHGetSpecialFolderLocation)GetProcAddress(hSh,"SHGetSpecialFolderLocation");
    SHGetDesk=(pSHGetDesktopFolder)GetProcAddress(hSh,"SHGetDesktopFolder");

    /* prime the connection subsystem: create the ConnectionManager so its
     * singleton is initialised before the folder enumerates (and keep the ref) */
    { void* pm=0; hr=CoCreate(&CLSID_ConnectionManager,0,0x5,&IID_IUnknown,&pm);
      o("prime ConnectionManager hr="); ox((DWORD)hr); o(" pm="); ox((DWORD)pm); o("\r\n"); }

    /* 1. bind to the connections folder the way the shell does: desktop folder
     * -> BindToObject(connections pidl). XP netshell (system netshell) supplies
     * the folder, bound with full shell context so EnumObjects populates. */
    { IShellFolder* pDesk=0;
      hr=SHGetDesk(&pDesk); o("SHGetDesktopFolder hr="); ox((DWORD)hr); o(" pDesk="); ox((DWORD)pDesk); o("\r\n");
      if(SHGetSFL){ hr=SHGetSFL(0,0x31,&pidlConn); o("SHGetSpecialFolderLocation(CONNECTIONS) hr="); ox((DWORD)hr); o(" pidl="); ox((DWORD)pidlConn); o("\r\n"); }
      if(pDesk && pidlConn){ hr=pDesk->v->BindToObject(pDesk,pidlConn,0,&IID_IShellFolder,(void**)&pF);
        o("BindToObject(connections) hr="); ox((DWORD)hr); o(" pF="); ox((DWORD)pF); o("\r\n"); }
    }
    if(!pF){ o("no folder\r\n"); ExitProcess(2); }

    /* 3a. try enumerating */
    hr=pF->v->EnumObjects(pF,0,0x60,(void**)&pEnum);
    o("EnumObjects hr="); ox((DWORD)hr); o(" pEnum="); ox((DWORD)pEnum); o("\r\n");
    if(!hr && pEnum){ fetched=0; pEnum->v->Next(pEnum,1,&childPidl,&fetched);
        o("  Next fetched="); ox(fetched); o(" pidl="); ox((DWORD)childPidl); o("\r\n"); }
    /* 3b. fallback: parse the connection by display name -> pidl (different path) */
    if(!childPidl){
        ULONG eaten=0,attrs=0;
        static WCHAR nm[]={'L','o','c','a','l',' ','A','r','e','a',' ','C','o','n','n','e','c','t','i','o','n',0};
        hr=pF->v->ParseDisplayName(pF,0,0,nm,&eaten,&childPidl,&attrs);
        o("ParseDisplayName hr="); ox((DWORD)hr); o(" pidl="); ox((DWORD)childPidl); o("\r\n");
    }
    if(!childPidl){ o("no connection pidl\r\n"); ExitProcess(4); }

    /* 4. GetUIObjectOf -> IShellPropSheetExt (carries the connection context) */
    hr=pF->v->GetUIObjectOf(pF,0,1,&childPidl,&IID_IShellPropSheetExt,0,(void**)&pExt);
    o("GetUIObjectOf(PropSheetExt) hr="); ox((DWORD)hr); o(" pExt="); ox((DWORD)pExt); o("\r\n"); if(hr||!pExt) ExitProcess(5);

    /* 5. AddPages */
    hr=pExt->v->AddPages(pExt,(void*)addpage_cb,0);
    o("AddPages hr="); ox((DWORD)hr); o(" pages="); ox((DWORD)g_npages); o("\r\n");

    /* 6. display */
    if(g_npages>0 && PropSheet){
        PROPSHEETHEADERW psh; static const WCHAR cap[]={'v','w','i','f','i',0};
        for(i=0;i<(int)sizeof(psh);i++) ((char*)&psh)[i]=0;
        psh.dwSize=40; psh.pszCaption=cap; psh.nPages=g_npages; psh.phpage=g_pages;
        o("PropertySheet: "); ox((DWORD)g_npages); o(" pages\r\n");
        PropSheet(&psh);
        o("PropertySheet returned\r\n");
    }
    o("===NSFOLDER_DONE===\r\n");
    ExitProcess(0);
}
