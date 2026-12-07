/* vanq.exe - show the XP SP2 "Choose a wireless network" window on Windows 2000
 * by calling wzcdlg.dll's internal
 *   CSettings::StartMainModalWindow(const GUID*, const CString&, ULONG, const CString&)
 * (RVA 0x310a4), which does `new CWZCQuickCfg(guid); DoModal()`.
 *
 * This is a self-contained modal dialog: no SetupDi, no shell folder, no
 * connection-manager COM. The network list is pulled from WZCQueryInterface,
 * which the ported wzcdlg imports from our synthetic wzx backend.
 *
 * Logs to COM1.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID  WINAPI ExitProcess(UINT);
APIimp LPWSTR WINAPI GetCommandLineW(void);
APIimp DWORD WINAPI GetLastError(void);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL WINAPI VirtualProtect(PVOID,DWORD,DWORD,LPDWORD);
APIimp HANDLE WINAPI CreateThread(PVOID,DWORD,PVOID,PVOID,DWORD,LPDWORD);
APIimp DWORD WINAPI GetCurrentThreadId(void);
APIimp VOID  WINAPI Sleep(DWORD);
APIimp int   WINAPI EnumThreadWindows(DWORD,PVOID,LONG);
APIimp int   WINAPI EnumChildWindows(HWND,PVOID,LONG);
APIimp HWND  WINAPI FindWindowExW(HWND,HWND,const WCHAR*,const WCHAR*);
APIimp LONG  WINAPI PostMessageW(HWND,UINT,UINT,LONG);
APIimp LONG  WINAPI SendMessageW(HWND,UINT,UINT,LONG);
APIimp BOOL  WINAPI IsWindowVisible(HWND);
typedef BOOL (WINAPI *pSetWinPos)(HWND,HWND,int,int,int,int,UINT); /* user32, resolved at runtime */
typedef int  (WINAPI *pMessageBox)(HWND,const WCHAR*,const WCHAR*,UINT); /* user32, resolved at runtime */
typedef int  (WINAPI *pLoadStringW)(HMODULE,UINT,LPWSTR,int); /* user32, resolved at runtime */
typedef BOOL (WINAPI *pSetPropW)(HWND,LPCWSTR,HANDLE); /* user32, resolved at runtime */
APIimp int   WINAPI GetWindowTextW(HWND,WCHAR*,int);
APIimp int   WINAPI GetClassNameW(HWND,WCHAR*,int);
APIimp BOOL  WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp LONG  WINAPI RegOpenKeyExA(HKEY,LPCSTR,DWORD,DWORD,PHKEY);
APIimp LONG  WINAPI RegEnumKeyExA(HKEY,DWORD,LPSTR,LPDWORD,LPDWORD,LPSTR,LPDWORD,PVOID);
typedef void* (WINAPI *pSysAllocString)(const WCHAR*); /* oleaut32 BSTR, resolved at runtime */
typedef int (WINAPI *pGetTargetSsid)(unsigned char*, int);

/* ---------- DHCP renew helper (reconnect the IP layer after association) -----
 * The persistent tray icon + "double-click to reopen the window" live in the
 * separate, always-running WiFiTray.exe (wifisvc.c tray); this module is just the
 * window.  Here we only need CreateProcessW to kick "ipconfig /renew". */
APIimp BOOL WINAPI CreateProcessW(LPCWSTR,LPWSTR,PVOID,PVOID,BOOL,DWORD,PVOID,LPCWSTR,PVOID,PVOID);
APIimp BOOL WINAPI CloseHandle(HANDLE);
#pragma pack(push,4)
typedef struct {            /* STARTUPINFOW (68 bytes) */
    DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
    WORD show, cbr2; PVOID r3; HANDLE in,out,err;
} TSTARTUP;
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } TPROCINFO;
#pragma pack(pop)
static void trigger_dhcp_renew(void);   /* defined below; called from the watcher */

#define STARTMAINMODALWINDOW_RVA 0x310a4
#define UPDATELISTVIEW_RVA       0x16537   /* UpdateListView(HWND, CString*x4, status, flag) */
/* SetRowConnected(this=row, BOOL connected, WCHAR* status): the exact render primitive
 * XP's wzcsvc-notification path ends in. __thiscall, ret 8. Calls the row's vtable+0x38
 * getter for the conn sub-object, then conn[0x15]|=4 (IsConnected = conn[0x14]&0x400)
 * and this[0x318]=status. The row status selector reads vtable+0x64 (IsConnected) FIRST,
 * so once this runs + we invalidate, the row paints "Connected" the genuine way. The
 * SSID the row matches on is a WCHAR* at row+0xa8 (confirmed by live probe). */
/* __fastcall passes arg1 in ECX and arg2 in EDX, then stacks remaining args right-to-left
 * matching __thiscall's ECX=this + stack cleanup (works in both MSVC C mode and clang). */
#define SETROWCONNECTED_RVA      0x2d543
typedef void (__fastcall *pSetRowConn)(void* thisrow, DWORD edx_unused, int connected, const WCHAR* status);
typedef int  (WINAPI     *pInvRect)(HWND, const void*, int);

/* WTL CString ABI: object is { PXSTR m_pszData }; the CStringData header sits
 * just before the chars:  [-0xc]=nRefs  [-8]=nDataLength  [-4]=nAllocLength.
 * nRefs = -1 marks a "locked" literal, so operator= copies it (never frees our
 * static buffer). We hand StartMainModalWindow two empty locked strings. */
#pragma pack(push,4)
struct CStringData { LONG nRefs; INT nDataLength; INT nAllocLength; WCHAR data[2]; };
#pragma pack(pop)
static struct CStringData g_emptyData = { -1, 0, 0, {0,0} };
/* a CString object = a single pointer to .data */
static const void* g_emptyStr = &g_emptyData.data[0];

/* StartMainModalWindow(const GUID*, const CString&, ULONG, const CString&) */
typedef LONG (WINAPI *pStart)(const void* /*GUID* */, const void* /*CString&*/,
                              ULONG /*flags*/, const void* /*CString&*/);

static HANDLE g_com;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com,s,sl(s),&w,0);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

/* a fixed, non-null adapter GUID (wzx ignores it; any valid GUID formats fine).
 * {B3F2C1A0-5E4D-4C3B-9A80-112233445566} */
static const BYTE g_guid[16] =
    {0xA0,0xC1,0xF2,0xB3, 0x4D,0x5E, 0x3B,0x4C, 0x9A,0x80, 0x11,0x22,0x33,0x44,0x55,0x66};

/* ---- synthetic WZC-service notification delivery -------------------------
 * The real Wireless Zero Config *service* (wzcsvc), on completing the
 * association, posts WM_USER+2 (0x402, wParam=1, lParam=100 "connected") to the
 * CDialogConnectWaitForValidIP window; its dispatcher routes 0x402 to
 * OnNotificationFromZeroConfig_Status (vtable+0x20). The port has no service, so
 * this thread performs that one job: it watches the host thread for the modal
 * "connecting" dialog (the only top-level window owning a progress bar) and
 * delivers the exact notification the service would. The dialog then runs its
 * genuine OnNotificationFromZeroConfig -> success path. */
static const WCHAR g_progCls[] =
    {'m','s','c','t','l','s','_','p','r','o','g','r','e','s','s','3','2',0};
static HWND   g_foundDlg, g_mainWnd;
static DWORD  g_mainTid;
static HMODULE g_hwz;

/* read the connect target SSID out of the connecting dialog's static text
 * ("...connects to the 'hp35' network.") */
static WCHAR g_ssidW[36];
static int   g_ssidLen;
/* The ASSOCIATED network's SSID, kept persistently. g_ssidLen is only valid while the
 * connect dialog is open (capture_key clears it every tick), so the Connected badge
 * uses THIS copy to re-mark the row after the VAN rebuilds its list on Refresh. */
static WCHAR g_connSsidW[36];
static int   g_connSsidLen = 0;
static char  g_targetRawSsid[36];
static int   g_targetRawLen = 0;
static int query_wzx_target(void){
    static pGetTargetSsid pGet = 0;
    int n;
    if(!pGet){
        HMODULE hw = GetModuleHandleW(L"wzx.dll");
        if(hw) pGet = (pGetTargetSsid)GetProcAddress(hw, "WzxGetTargetSsid");
    }
    if(!pGet) return 0;
    n = pGet((unsigned char*)g_targetRawSsid, 32);
    if(n > 0 && n <= 32){
        g_targetRawSsid[n] = 0;
        g_targetRawLen = n;
        return n;
    }
    g_targetRawLen = 0;
    return 0;
}
static BOOL __stdcall ssidcb(HWND h, LONG lp){
    WCHAR t[240]; int n, i, j; (void)lp;
    n = GetWindowTextW(h, t, 240);
    /* 1) Guillemets «...» (French localized dialogs) */
    for(i=0;i<n;i++){
        if(t[i]==0x00AB){
            for(j=i+1;j<n && t[j]!=0x00BB && (j-i-1)<35;j++) g_ssidW[j-i-1]=t[j];
            if(j<n && t[j]==0x00BB && j-i-1>0){
                g_ssidLen=j-i-1; g_ssidW[g_ssidLen]=0;
                while(g_ssidLen>0 && g_ssidW[g_ssidLen-1]==L' ') g_ssidW[--g_ssidLen]=0;
                return 0;
            }
        }
    }
    /* 2) Paired double quotes "..." or single quotes '...' (avoid French l' contractions) */
    for(i=0;i<n;i++){
        WCHAR q = t[i];
        if(q==0x22 || q==0x27){
            for(j=i+1;j<n && t[j]!=q && (j-i-1)<35;j++) ;
            if(j<n && t[j]==q && (j-i-1)>=1 && (j-i-1)<=32){
                int k;
                for(k=0;k<j-i-1;k++) g_ssidW[k]=t[i+1+k];
                g_ssidLen=j-i-1; g_ssidW[g_ssidLen]=0;
                return 0;
            }
        }
    }
    return 1;
}

/* classify the thread's top-level windows: the one owning a progress bar is the
 * modal "connecting" dialog; the other visible one is the main VAN window. */
static BOOL __stdcall enumcb(HWND h, LONG lp){
    (void)lp;
    if(!IsWindowVisible(h)) return 1;
    if(FindWindowExW(h, 0, g_progCls, 0)) g_foundDlg = h;
    else g_mainWnd = h;
    return 1;
}

/* DIAGNOSTIC: log each visible top-level window's class + hwnd + progress-owner flag,
 * so we can tell the persistent VAN main window from the transient #32770 dialogs. */
static BOOL __stdcall diagcb(HWND h, LONG lp){
    WCHAR cls[64]; char b[64]; int n, i; (void)lp;
    if(!IsWindowVisible(h)) return 1;
    n = GetClassNameW(h, cls, 64); if(n>63) n=63;
    for(i=0;i<n;i++) b[i]=(char)cls[i]; b[n]=0;
    o("  win hwnd="); ox((DWORD)h);
    o(" prog="); ox((DWORD)(FindWindowExW(h,0,g_progCls,0)?1:0));
    o(" cls="); o(b); o("\r\n");
    return 1;
}

/* a WTL CString object = { PXSTR m_pszData }.  Build a locked literal (nRefs=-1)
 * holding the SSID, so UpdateListView/the item ctor copy it. */
#pragma pack(push,4)
struct SsidCS { LONG nRefs; INT len; INT alloc; WCHAR data[36]; };
#pragma pack(pop)
static struct SsidCS g_ssidCS;
static const void*   g_ssidObj;          /* the CString object: &data[0] */

/* status text the list row displays once Connected (read as a plain WCHAR* at
 * list-item+0x318 by the row render); loaded from xpsp2res.dll string 0x3eb5. */
static WCHAR g_connW[64] = {'C','o','n','n','e','c','t','e','d',0};

/* forward decls (defined with dump_rows below) so deliver_badge can reuse the list scan */
static HWND g_lvFound; static int g_lvCount;
static BOOL __stdcall lvscan(HWND h, LONG lp);
static void ows(const WCHAR* w);

/* case-insensitive wide-string compare (no CRT) */
static int wstrieq(const WCHAR* a, const WCHAR* b){
    int i; for(i=0;;i++){ WCHAR ca=a[i], cb=b[i];
        if(ca>='A'&&ca<='Z') ca=(WCHAR)(ca+32);
        if(cb>='A'&&cb<='Z') cb=(WCHAR)(cb+32);
        if(ca!=cb) return 0; if(!ca) return 1; }
}

/* ---- rok(): is [p, p+n) really committed + readable? ---------------------
 * dump_rows()/deliver_badge() read C++ row-object fields at offsets learned by
 * reverse-engineering ONE build of wzcdlg.dll.  On a machine whose wzcdlg lays
 * those objects out differently, an offset can hold a value that merely LOOKS
 * like a pointer (high word set) yet points at unmapped memory -- and a blind
 * read of it faults and takes the whole process down.  (That was the crash:
 * obj+0x314 held 0x00080100, passed the old `&0xffff0000` test, and reading
 * conn+0x15 = 0x00080115 access-violated.)  rok() asks the kernel, via
 * VirtualQuery, whether the exact range is committed with a readable
 * protection, so a wrong offset is skipped + logged instead of crashing.
 * VirtualQuery is resolved at runtime (no load-time import), the same way this
 * module resolves SetWindowPos / InvalidateRect / SysAllocString. */
#pragma pack(push,4)
typedef struct { void* BaseAddress; void* AllocationBase; DWORD AllocationProtect;
                 DWORD RegionSize; DWORD State; DWORD Protect; DWORD Type; } MBI_t;
#pragma pack(pop)
typedef DWORD (WINAPI *pVQ)(const void*, MBI_t*, DWORD);
static pVQ g_vq = 0;
static int rok(const void* p, unsigned n){
    MBI_t m; DWORD pr, endp;
    if(!p || n==0) return 0;
    if((DWORD)p < 0x10000 || (DWORD)p >= 0x7fff0000) return 0;      /* user VA range only */
    if(!g_vq){ HMODULE hk=GetModuleHandleW(L"KERNEL32.DLL");
               if(!hk) hk=LoadLibraryW(L"KERNEL32.DLL");
               if(hk) g_vq=(pVQ)GetProcAddress(hk, "VirtualQuery"); }
    if(!g_vq) return 0;                                            /* can't verify -> unsafe */
    if(g_vq(p, &m, sizeof(m)) < sizeof(m)) return 0;
    if(m.State != 0x1000 /*MEM_COMMIT*/) return 0;
    pr = m.Protect & 0xff;                                         /* readable protections: */
    if(!(pr==0x02||pr==0x04||pr==0x08||pr==0x20||pr==0x40||pr==0x80)) return 0;
    if(m.Protect & (0x100 /*PAGE_GUARD*/ | 0x01 /*PAGE_NOACCESS*/)) return 0;
    endp = (DWORD)m.BaseAddress + m.RegionSize;                    /* end of this region */
    if((DWORD)p + n > endp) return 0;                             /* whole range must fit */
    return 1;
}

/* deliver_badge: mark the connected row the way XP's wzcsvc notification ultimately
 * does -- by running wzcdlg's OWN SetRowConnected on the matching list item, then
 * invalidating so the row status selector (vtable+0x64 IsConnected) repaints "Connected".
 * We go direct instead of via UpdateListView/0x406 because that path's find-and-mark
 * (UpdateConnectedItemForSsid) never marked the row on the synthetic backend (live
 * evidence: conn[0x14]&0x400 stayed 0 after both 0x406 and the 0x401 updater). This
 * calls the identical render primitive with the real row object, so the memory state
 * is exactly what a genuine connect produces -- only the missing cross-process wzcsvc
 * TLV delivery is replaced. Row SSID is a WCHAR* at row+0xa8; match it to the target. */
/* the row object we last marked Connected. Re-marking the SAME object every tick and
 * forcing a full erase+repaint is what made the list flicker every second ("eyes feel
 * bad"). We now mark + repaint ONLY when the connected row is a NEW object (i.e. after
 * wzcdlg rebuilt the list), so the steady state is silent -- no flicker. */
static void* g_badgedObj = 0;
static HWND  g_badgedWnd = 0;
static void deliver_badge(void){
    pSetRowConn SetRowConn = (pSetRowConn)((BYTE*)g_hwz + SETROWCONNECTED_RVA);
    static pInvRect Inv = 0;
    HWND lb; int cnt, i, hit=0, changed=0;
    if(!g_mainWnd || g_connSsidLen <= 0) return;
    /* The cached g_badgedObj below suppresses re-marking the SAME row each tick (anti-
     * flicker). But it is only meaningful within ONE window: when the VAN is closed and
     * reopened (e.g. returning from the "Advanced settings" or "Preferred networks" task-
     * pane link), the row objects are freed and rebuilt, and the heap often hands the new
     * connected row the SAME address the old one had. Without this reset the new row would
     * compare equal to the stale cache and the "Connected" badge would never be re-applied
     * -- which is exactly why the status vanished after Advanced (that dialog has no list,
     * so the old reset-on-empty-scan path never ran). Forget the cache whenever the main
     * window handle changes, so a reopened VAN always gets freshly badged. */
    if(g_mainWnd != g_badgedWnd){ g_badgedObj = 0; g_badgedWnd = g_mainWnd; }
    if(!Inv){ HMODULE hu=GetModuleHandleW(L"USER32.DLL"); if(!hu) hu=LoadLibraryW(L"USER32.DLL");
              if(hu) Inv=(pInvRect)GetProcAddress(hu,"InvalidateRect"); }
    /* locate the VAN's list control */
    g_lvFound=0; g_lvCount=0;
    EnumChildWindows(g_mainWnd,(PVOID)lvscan,0);
    lb = g_lvFound;
    if(!lb){ o("badge: no listbox\r\n"); return; }
    cnt = (int)SendMessageW(lb, 0x18b /*LB_GETCOUNT*/, 0, 0);
    for(i=0;i<cnt;i++){
        void* obj=(void*)SendMessageW(lb, 0x199 /*LB_GETITEMDATA*/, (UINT)i, 0);
        WCHAR* nm;
        if(!rok((char*)obj+0xa8, 4)) continue;         /* row too small / bad -> skip safely */
        nm = *(WCHAR**)((char*)obj+0xa8);
        if(rok(nm, (unsigned)(g_connSsidLen+1)*2) && wstrieq(nm, g_connSsidW)){
            if(rok(obj, 0x400)){
                hit++;
                /* Re-mark based on the row's REAL connected bit, not on whether this is a
                 * new object. Reverse-engineered from wzcdlg.dll (XP SP2, with symbols):
                 *   - SetRowConnected sets conn[0x15] |= 0x4   (= conn[0x14] | 0x400)
                 *   - the Disconnect/Connect button handler CWZCQuickCfg::OnButtonAction
                 *     calls the item's vtable+0x64 "IsConnected", which returns
                 *     (conn[0x14] >> 0xa) & 1  -- the SAME 0x400 bit -- to choose Disconnect
                 *     (bit set) vs Connect (bit clear);
                 *   - wzcdlg's own refresh (RemoveConnectedStateFromAllItem) CLEARS that bit
                 *     and, on our synthetic backend, never re-sets it.
                 * The old "mark once per object" cache therefore left the bit at 0 after the
                 * first refresh, so clicking Disconnect ran the CONNECT path instead -- the
                 * "Disconnect doesn't work until the 3rd try" bug. Re-apply whenever the bit
                 * is clear, and ONLY then, so the steady state stays silent (no flicker). */
                int connBitSet = 0;
                { DWORD conn = rok((char*)obj+0x314,4) ? *(DWORD*)((char*)obj+0x314) : 0;
                  if(conn && rok((void*)conn,0x18) && (*(DWORD*)(conn+0x14) & 0x400)) connBitSet = 1; }
                if(!connBitSet){
                    SetRowConn(obj, 0, 1, g_connW);    /* XP's real render primitive */
                    g_badgedObj = obj; changed = 1;
                    o("badge: SetRowConnected row="); ox((DWORD)i);
                    o(" obj="); ox((DWORD)obj); o(" nm="); ows(nm); o(" (bit was clear)\r\n");
                } else g_badgedObj = obj;
            }
        }
    }
    if(hit==0) g_badgedObj = 0;                         /* connected row gone -> re-mark next time */
    /* repaint ONCE, only when we actually changed something, and only the list (no
     * whole-window erase) so there is no visible flash. */
    if(changed && Inv) Inv(lb, 0, 0);
}

/* ===================== WZC Notification Pump (wznp) =========================
 * Our stand-in for the connection-state notifications that W2K's wzcsvc service
 * would post to the VAN. Named distinctly from wzcsvc so it never collides with
 * the one W2K already ships. Posting WM_USER+1 (0x401) with wParam=state-code and
 * lParam=BSTR(network name) drives netshell/wzcdlg's OWN connection updater
 * (0x5df3ff46 -> 0x5df3cd3f -> 0x5df3cb9e), which finds the row in the VAN list
 * (VAN+0xa0), sets up its connection sub-object, and marks it Connected + shows
 * Disconnect -- exactly as XP's service would. */
#define WZCNP_MSG          0x401       /* VAN connection state-change notify     */
#define WZCNP_CONNECT      0x10004     /* -> connection updater code 1 (connected) */
#define WZCNP_DISCONNECT   0x10008     /* -> connection updater code 2 (disconnected) */

static void wznp_notify(HWND van, const WCHAR* name, UINT code){
    static pSysAllocString pSAS = 0;
    void* bstr;
    if(!van || !name || !name[0]) return;
    /* oleaut32 is already loaded (wzcdlg imports it); resolve SysAllocString at runtime
     * so vanq has no load-time dependency on oleaut32. The 0x401 handler SysFreeString's
     * the lParam, so it MUST be a real OLE BSTR. */
    if(!pSAS){
        HMODULE h = GetModuleHandleW(L"OLEAUT32.DLL");
        if(!h) h = LoadLibraryW(L"OLEAUT32.DLL");
        if(h) pSAS = (pSysAllocString)GetProcAddress(h, "SysAllocString");
    }
    if(!pSAS){ o("wznp: no SysAllocString\r\n"); return; }
    bstr = pSAS(name);
    if(!bstr){ o("wznp: SysAllocString failed\r\n"); return; }
    PostMessageW(van, WZCNP_MSG, code, (LONG)bstr);
    o("wznp: posted connection notify code="); ox((DWORD)code); o(" van="); ox((DWORD)van); o("\r\n");
}

/* ===================== row diagnostic (ground truth) =======================
 * vanq hosts the VAN in its own process, so the listview item lParams ARE real
 * pointers to wzcdlg's row objects here. Read each row's RTTI-ish type (vtable[1])
 * and its name pointer at +0x4a0 -- the exact key the 0x401 connection-updater's
 * search (0x5df45d2f) compares against. This tells us, definitively, whether a
 * scan-populated row is type 3 and what string posting must match. */
#pragma pack(push,4)
struct LVITEMW_m { UINT mask; int iItem, iSubItem; UINT state, stateMask;
                   WCHAR* pszText; int cchTextMax, iImage; LONG lParam;
                   int iIndent, iGroupId; UINT cColumns; void* puColumns; };
#pragma pack(pop)
typedef int (__fastcall *pGetType)(void*, DWORD);

static HWND g_lvFound; static int g_lvCount; static int g_dumped;
static BOOL __stdcall lvscan(HWND h, LONG lp){
    WCHAR cls[48]; char b[48]; int n,i; LONG c1004,c18b; (void)lp;
    n=GetClassNameW(h,cls,48); if(n>47)n=47;
    for(i=0;i<n;i++) b[i]=(char)cls[i]; b[n]=0;
    c1004 = SendMessageW(h, 0x1004, 0, 0);         /* LVM_GETITEMCOUNT (std) */
    c18b  = SendMessageW(h, 0x18b, 0, 0);          /* alt count seen in search fn */
    (void)c1004; (void)b;
    /* the VAN "network list" is an owner-drawn ListBox: LB_GETCOUNT (0x18b) returns
     * the item count; items are objects via LB_GETITEMDATA (0x199). (Per-child logging
     * removed -- it ran on every badge refresh and flooded the log.) */
    if(!g_lvFound && c18b>0){ g_lvFound=h; g_lvCount=(int)c18b; }
    return 1;
}
static void ows(const WCHAR* w){
    char b[64]; int i;
    if(!w){ o("(null)"); return; }
    if(!((DWORD)w & 0xffff0000)){ o("(bad)"); return; }
    for(i=0;i<63 && w[i];i++) b[i]=(w[i]>=32 && w[i]<127)?(char)w[i]:'.';
    b[i]=0; o("["); o(b); o("]");
}
static int dump_rows(HWND van){
    struct LVITEMW_m it; int i, k; void* obj; void** vt; char* z;
    g_lvFound=0; g_lvCount=0;
    o("rows: enumerating children of van="); ox((DWORD)van); o("\r\n");
    EnumChildWindows(van, (PVOID)lvscan, 0);
    if(!g_lvFound){ o("rows: no list control with items\r\n"); return 0; }
    o("rows: lb="); ox((DWORD)g_lvFound); o(" count="); ox((DWORD)g_lvCount); o("\r\n");
    for(i=0;i<g_lvCount;i++){
        (void)it; (void)k; (void)z;
        obj=(void*)SendMessageW(g_lvFound, 0x199, (UINT)i, 0);  /* LB_GETITEMDATA */
        o(" row="); ox((DWORD)i); o(" obj="); ox((DWORD)obj);
        /* Every field below sits at an offset learned by reverse-engineering ONE
         * wzcdlg build.  Guard each read with rok() so a row whose layout differs is
         * logged, never dereferenced blindly -- that blind read of a bad +0x314
         * "conn" pointer (0x00080100 on this machine) was the process-killing crash. */
        if(rok(obj, 4)){
            DWORD conn, status; void* vt1=0;
            vt = *(void***)obj;
            if(rok(vt, 8)) vt1 = vt[1];               /* log the vtable id; don't CALL into it */
            conn   = rok((char*)obj+0x314,4) ? *(DWORD*)((char*)obj+0x314) : 0;  /* conn sub-object */
            status = rok((char*)obj+0x318,4) ? *(DWORD*)((char*)obj+0x318) : 0;  /* status string  */
            o(" vt="); ox((DWORD)vt); o(" vt1="); ox((DWORD)vt1);
            o(" conn@314="); ox(conn);
            o(" status@318="); ox(status);
            if(rok((void*)conn, 0x18)) {
                o(" bit@15="); ox((DWORD)*(BYTE*)(conn+0x15));
                /* the status selector reads: IsAutomatic = conn[0x08]&1, IsConnected =
                 * conn[0x14]&0x400 (= conn[0x15]&4). Log both dwords so we can see which
                 * flag each row's OWN conn carries vs what the rendered word shows. */
                o(" c08="); ox(*(DWORD*)(conn+0x08));
                o(" c14="); ox(*(DWORD*)(conn+0x14));
            }
            /* also probe a few candidate sub-object pointers the selector might read
             * instead of the row's own conn (+0x5c is the detail/status object seen in RE). */
            { DWORD p5c = rok((char*)obj+0x5c,4) ? *(DWORD*)((char*)obj+0x5c) : 0;
              o(" @5c="); ox(p5c);
              if(rok((void*)p5c, 0x31c)){
                  DWORD c2 = *(DWORD*)(p5c+0x314);
                  o(" [5c]conn="); ox(c2);
                  if(rok((void*)c2, 0x18)){ o(" c14="); ox(*(DWORD*)(c2+0x14)); }
              }
            }
            /* NAME-OFFSET PROBE: scan the object's dwords for one that points to a
             * short printable wide string (the SSID). Prints "nm@0xNN=[str]" so we
             * learn where THIS build's row stores its SSID -> then match+SetRowConnected.
             * rok() stops the scan at the object's end and never follows a bad pointer. */
            { int q; for(q=0;q<0x40;q++){
                DWORD p;
                if(!rok((char*)obj+q*4,4)) break;     /* reached end of the object */
                p=*(DWORD*)((char*)obj+q*4);
                if(rok((void*)p, 8)){
                    WCHAR* w=(WCHAR*)p; int ok=1,j;
                    for(j=0;j<4;j++){ WCHAR c=w[j]; if(c==0){ if(j==0)ok=0; break;} if(c<32||c>126){ok=0;break;} }
                    if(ok && w[0]){ o(" nm@"); ox((DWORD)(q*4)); o("="); ows(w); }
                }
            } }
        }
        o("\r\n");
    }
    return g_lvCount;
}

/* find the msctls_progress32 control inside the connecting dialog, so we can animate
 * it manually (W2K comctl32 v5 ignores PBM_SETMARQUEE that XP's v6 uses). */
static HWND g_progBar;
/* liveness check (IsWindow isn't in our import lib): GetClassNameW returns 0 on a
 * destroyed/invalid HWND. */
static int alive(HWND h){ WCHAR b[4]; return GetClassNameW(h, b, 4) != 0; }
static BOOL __stdcall findprog(HWND h, LONG lp){
    WCHAR cls[24]; int n,i,ok=1; (void)lp;
    n = GetClassNameW(h, cls, 24);
    /* "msctls_progress32" is 17 chars; match the first 15 ("msctls_progress"). */
    if(n>=15){ for(i=0;i<15;i++) if(cls[i]!=g_progCls[i]){ok=0;break;} if(ok){ g_progBar=h; return 0; } }
    return 1;
}

/* ===================== honest association check ============================
 * Query the wireless adapter's CURRENT association (OID_802_11_SSID) straight from
 * the NDIS miniport and return 1 iff it matches the target SSID. This is the truth
 * source for "did we really connect?": the connect finalize is gated on it, so the
 * UI only shows Connected when the adapter is genuinely associated to that network
 * (works for vwifi in the VM AND a real card). No association -> no "Connected". */
static int real_assoc(const unsigned char* rawWant, int rawLen, const WCHAR* want, int wantLen){
    HKEY k; char name[300]; DWORD idx, nl; int matched = 0;
    char wantUtf8[68]; int utf8Len = 0;
    if(rawLen <= 0 && wantLen <= 0) return 0;
    if(rawLen <= 0 && want && wantLen > 0)
        utf8Len = wf_wide_to_utf8(want, wantLen, wantUtf8, sizeof(wantUtf8));
    if(RegOpenKeyExA((HKEY)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0, 0x20019, &k) != 0) return 0;
    for(idx=0; ; idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid, br, pm; BYTE sb[64];
        nl = sizeof(name);
        if(RegEnumKeyExA(k, idx, name, &nl, 0,0,0,0) != 0) break;
        if(name[0] != '{') continue;
        j=0; dev[j++]='\\'; dev[j++]='\\'; dev[j++]='.'; dev[j++]='\\';
        for(i=0; name[i]; i++) dev[j++]=name[i]; dev[j]=0;
        h = CreateFileA(dev, 0xC0000000u, 3, 0, 3, 0, 0);
        if(h == (HANDLE)-1) continue;
        oid = 0x00010202u; pm = 0; br = 0;                      /* OID_GEN_PHYSICAL_MEDIUM */
        if(DeviceIoControl(h, 0x00170002u, &oid, 4, &pm, 4, &br, 0) && pm == 1){
            oid = 0x0D010102u; br = 0;                          /* OID_802_11_SSID (current assoc) */
            if(DeviceIoControl(h, 0x00170002u, &oid, 4, sb, sizeof(sb), &br, 0)){
                DWORD sl = *(DWORD*)sb;
                if(sl > 0 && sl <= 32){
                    if(rawLen > 0 && sl == (DWORD)rawLen){
                        int eq = 1, c;
                        for(c=0; c<(int)sl; c++) if(rawWant[c] != sb[4+c]){ eq = 0; break; }
                        if(eq) matched = 1;
                    } else if(utf8Len > 0 && sl == (DWORD)utf8Len){
                        int eq = 1, c;
                        for(c=0; c<(int)sl; c++) if((BYTE)wantUtf8[c] != sb[4+c]){ eq = 0; break; }
                        if(eq) matched = 1;
                    } else if(want && wantLen > 0){
                        WCHAR curW[36]; int cwLen = wf_bytes_to_wide((const char*)(sb+4), (int)sl, curW, 36);
                        if(cwLen == wantLen && wstrieq(curW, want)) matched = 1;
                    }
                }
            }
            CloseHandle(h);
            break;                                              /* first wireless adapter only */
        }
        CloseHandle(h);
    }
    RegCloseKey(k);
    return matched;
}

/* (get_current_ssid was folded into card_link_state below, which adds the stable
 * media-connect gate so a background connect/drop is detected without mid-scan flicker.) */

/* Stable live link state for the watcher's background-connect detection.
 *   returns 0 = link DOWN  (media disconnected)
 *           1 = link UP and the SSID name was read -> out/outLen filled
 *           2 = link UP but the name read empty THIS instant (mid-scan) -> keep prior
 * "Connected?" is taken from OID_GEN_MEDIA_CONNECT_STATUS, which stays Connected across
 * the brief off-channel scans the card/service run; OID_802_11_SSID (the name) can read
 * empty during those scans, so we never DROP the state on an empty name alone -- that was
 * the exact mid-scan flicker wzx.dll already guards against. */
static int card_link_state(WCHAR* out, int* outLen){
    HKEY k; char name[300]; DWORD idx, nl; int result = 0;
    if(RegOpenKeyExA((HKEY)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0, 0x20019, &k) != 0) return 0;
    for(idx=0; ; idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid, br, pm; BYTE sb[64];
        nl = sizeof(name);
        if(RegEnumKeyExA(k, idx, name, &nl, 0,0,0,0) != 0) break;
        if(name[0] != '{') continue;
        j=0; dev[j++]='\\'; dev[j++]='\\'; dev[j++]='.'; dev[j++]='\\';
        for(i=0; name[i]; i++) dev[j++]=name[i]; dev[j]=0;
        h = CreateFileA(dev, 0xC0000000u, 3, 0, 3, 0, 0);
        if(h == (HANDLE)-1) continue;
        oid = 0x00010202u; pm = 0; br = 0;                      /* OID_GEN_PHYSICAL_MEDIUM */
        if(DeviceIoControl(h, 0x00170002u, &oid, 4, &pm, 4, &br, 0) && pm == 1){
            DWORD ms = 1, mr = 0, moid = 0x00010114u;           /* OID_GEN_MEDIA_CONNECT_STATUS */
            int mediaUp = 0;
            if(DeviceIoControl(h, 0x00170002u, &moid, 4, &ms, 4, &mr, 0)) mediaUp = (ms == 0);
            if(mediaUp){
                oid = 0x0D010102u; br = 0;                      /* OID_802_11_SSID (current assoc) */
                result = 2;                                     /* up, name unknown until proven */
                if(DeviceIoControl(h, 0x00170002u, &oid, 4, sb, sizeof(sb), &br, 0)){
                    DWORD sl = *(DWORD*)sb;
                    if(sl > 0 && sl <= 32){
                        *outLen = wf_bytes_to_wide((const char*)(sb+4), (int)sl, out, 36);
                        result = (*outLen > 0) ? 1 : 2;
                    }
                }
            } else result = 0;
            CloseHandle(h); break;                              /* first wireless adapter only */
        }
        CloseHandle(h);
    }
    RegCloseKey(k);
    return result;
}

/* ===== capture the WPA passphrase from the key dialog (side channel to wzx) =====
 * The XP "requires a network key" dialog keeps the key inside its own service and
 * never hands it to our WZCSetInterface, so the handshake can't get the password.
 * But that dialog lives in OUR process, so GetWindowText on its password edit
 * returns the real text. Each watcher pass, if a key dialog is up, read the SSID
 * (from its static text) + the passphrase (first edit) and hand them to wzx.dll. */
typedef void (WINAPI *pStashKey)(const char*, int, const unsigned char*, int);
static const WCHAR g_editCls[] = {'E','d','i','t',0};
static const WCHAR g_wzxMod[]  = {'w','z','x','.','d','l','l',0};
static WCHAR g_keyW[80]; static int g_keyLen; static HWND g_keyDlg;

static BOOL __stdcall firsteditcb(HWND h, LONG lp){
    WCHAR cls[8]; int n; (void)lp;
    n = GetClassNameW(h, cls, 8);
    if(n==4 && cls[0]=='E'&&cls[1]=='d'&&cls[2]=='i'&&cls[3]=='t'){
        n = GetWindowTextW(h, g_keyW, 80);
        if(n>0){ g_keyLen=n; return 0; }          /* first non-empty edit = the key */
    }
    return 1;
}
/* a visible top-level window owning an Edit child, whose static text names an SSID
 * in quotes, is the key dialog -> grab its SSID + passphrase */
static BOOL __stdcall keydlgcb(HWND h, LONG lp){
    (void)lp;
    if(!IsWindowVisible(h)) return 1;
    if(!FindWindowExW(h, 0, g_editCls, 0)) return 1;      /* must own a password edit */
    g_ssidLen=0; EnumChildWindows(h, (PVOID)ssidcb, 0);   /* SSID from "'X' requires..." */
    if(g_ssidLen<=0) return 1;
    g_keyLen=0; EnumChildWindows(h, (PVOID)firsteditcb, 0);
    if(g_keyLen>0){ g_keyDlg=h; return 0; }
    return 1;
}
static void capture_key(void){
    static pStashKey stash = 0;
    if(!stash){ HMODULE hw=GetModuleHandleW(g_wzxMod);
                if(hw) stash=(pStashKey)GetProcAddress(hw,"WzxStashKey"); }
    if(!stash) return;
    g_keyDlg=0; g_keyLen=0; g_ssidLen=0;
    EnumThreadWindows(g_mainTid, (PVOID)keydlgcb, 0);
    if(g_keyDlg && g_keyLen>0 && (g_ssidLen>0 || query_wzx_target()>0)){
        char ssid[36], key[256]; int sln = 0, kln;
        if(g_ssidLen>0) sln = wf_wide_to_utf8(g_ssidW, g_ssidLen, ssid, sizeof(ssid));
        if(sln<=0 && query_wzx_target()>0){
            int i; sln = g_targetRawLen;
            for(i=0; i<sln && i<32; i++) ssid[i]=g_targetRawSsid[i];
            ssid[sln]=0;
        }
        kln = wf_wide_to_utf8(g_keyW, g_keyLen, key, sizeof(key));
        if(sln>0 && kln>0) stash(ssid, sln, (const unsigned char*)key, kln);
    }
}

/* ===================== UI-thread state sync (u61) ==========================
 * BUG: after Disconnect the row kept "Connected" and the button kept "Disconnect" until the
 * user clicked Refresh.  XP's wzcdlg only changes those two things when it is TOLD the state
 * changed.  Its own 0x406 handler (OnNotificationAdapterStateChange), reverse-engineered with
 * the XP SP3 wzcdlg.pdb, does:
 *   UpdateTheConnectedItem -> RemoveConnectedStateFromAllItem : SetConnectionState(row,0,NULL)
 *                                                               on every row IsConnected()
 *                          -> UpdateConnectedItemForSsid      : SetConnectionState(row,1,status)
 *                          -> InvalidateRect(list)
 *   -> CWZCQuickCfg::RefreshControls : button text from the selected row's IsConnected()
 *                                      (0x3eb3 "Disconnect" / 0x3eb2 "Connect")
 * Our watcher saw the link drop but only forgot its own SSID copy: nothing un-marked the row
 * and nothing re-ran RefreshControls.  Worse, right after the click XP rescans
 * (OnButtonAction -> ScanForNewAccessPointAndUpdateDialog) and the 0.3 s keep-alive re-marked
 * the row while the card was still up -- and nothing ever cleared that mark again.
 * It also marked rows by calling SetConnectionState straight from the watcher thread while the
 * UI thread could be rebuilding the very same list.
 * FIX: every row change now runs ON THE UI THREAD, the way the 0x406 handler does it.  The
 * watcher SendMessage()s a private message to the VAN; a tiny subclass of the VAN window runs:
 *   mark/clear rows with XP's SetConnectionState -> repaint the list -> XP's RefreshControls.
 * The watcher drives it from the card's REAL link state (media connect + SSID), so the window
 * shows what the adapter is actually doing within ~1 s, with no Refresh click. */
#define VANQ_SYNC_MSG           0xB357      /* private (WM_APP range) message: sync on UI thread */
#define VANQ_SYNC_DISCONNECTED  0
#define VANQ_SYNC_CONNECTED     1
#define CWZCQUICKCFG_VFT_RVA    0x5e04      /* CWZCQuickCfg::`vftable' (5df15e04)              */
#define REFRESHCONTROLS_RVA     0x19bf1     /* CWZCQuickCfg::RefreshControls(), thiscall, ret  */
#define WZCDLG_IMAGE_SIZE       0x60000

typedef int  (__fastcall *pRefreshControls)(void* self, DWORD edx_unused);
typedef BYTE (__fastcall *pIsConnected)(void* row, DWORD edx_unused);   /* row vtable +0x64 */
typedef LONG (WINAPI *pCallWndProc)(PVOID, HWND, UINT, UINT, LONG);
typedef HANDLE (WINAPI *pGetPropW)(HWND, LPCWSTR);
typedef HANDLE (WINAPI *pRemovePropW)(HWND, LPCWSTR);
typedef LONG (WINAPI *pSendMsgTimeout)(HWND, UINT, UINT, LONG, UINT, UINT, DWORD*);
APIimp LONG WINAPI SetWindowLongW(HWND, int, LONG);
APIimp LONG WINAPI GetWindowLongW(HWND, int);

static const WCHAR g_oldProcProp[] = {'v','a','n','q','O','l','d','P','r','o','c',0};
static pCallWndProc    g_cwp = 0;
static pGetPropW       g_gp  = 0;
static pRemovePropW    g_rp  = 0;
static pSetPropW       g_spp = 0;
static pSendMsgTimeout g_smt = 0;
static HWND g_vanHooked = 0;          /* the VAN window currently subclassed */
static int  g_syncFallbackLogged = 0;

static int in_wzcdlg(const void* p){
    return g_hwz && (DWORD)p >= (DWORD)g_hwz && (DWORD)p < (DWORD)g_hwz + WZCDLG_IMAGE_SIZE;
}

/* The CWZCQuickCfg object behind a VAN window, or 0.  ATL keeps `this` in the DWL_DLGPROC
 * thunk: C7 44 24 04 <this> E9 <rel32>  (mov [esp+4],this ; jmp DialogProc).  Accepted only
 * if the object's vtable IS wzcdlg's CWZCQuickCfg vftable, so another dialog (key prompt,
 * message box) or a different wzcdlg build is never touched. */
static void* van_this(HWND van){
    BYTE* th; void* self;
    if(!van || !g_hwz) return 0;
    th = (BYTE*)GetWindowLongW(van, 4 /*DWL_DLGPROC*/);
    if(!rok(th, 13)) return 0;
    if(*(DWORD*)th != 0x042444C7u || th[8] != 0xE9) return 0;
    self = *(void**)(th + 4);
    if(!rok(self, 0xF4)) return 0;                     /* RefreshControls reads +0xA0..+0xF0 */
    if(*(DWORD*)self != (DWORD)g_hwz + CWZCQUICKCFG_VFT_RVA) return 0;
    return self;
}

/* XP's own IsConnected() (row vtable +0x64, what RefreshControls and
 * RemoveConnectedStateFromAllItem call) for one list row; -1 if it is not a wzcdlg row. */
static int row_connected(void* obj){
    void** vt; pIsConnected f;
    if(!rok(obj, 0x31c)) return -1;
    vt = *(void***)obj;
    if(!in_wzcdlg(vt) || !rok(vt, 0x68)) return -1;
    f = (pIsConnected)vt[0x64/4];
    if(!in_wzcdlg((const void*)f)) return -1;
    return f(obj, 0) ? 1 : 0;
}

/* Make the VAN's rows + button match `action`.  onUi=1: running on the VAN's own thread (the
 * normal path); onUi=0: legacy fallback from the watcher thread (unknown wzcdlg build). */
static void van_sync_ui(HWND van, int action, int onUi){
    pSetRowConn SetConnState = (pSetRowConn)((BYTE*)g_hwz + SETROWCONNECTED_RVA);
    static pInvRect Inv = 0;
    void* self = onUi ? van_this(van) : 0;
    void* stale[32]; int nstale = 0;
    HWND lb = 0; int cnt, i, hit = 0, changed = 0;
    if(!Inv){ HMODULE hu=GetModuleHandleW(L"USER32.DLL");
              if(hu) Inv=(pInvRect)GetProcAddress(hu,"InvalidateRect"); }
    if(self) lb = *(HWND*)((char*)self + 0xa4);        /* CWZCQuickCfg+0xA4 = network list */
    if(!lb){ g_lvFound=0; g_lvCount=0; EnumChildWindows(van,(PVOID)lvscan,0); lb = g_lvFound; }
    if(!lb) return;
    cnt = (int)SendMessageW(lb, 0x18b /*LB_GETCOUNT*/, 0, 0);
    for(i=0;i<cnt;i++){
        void* obj = (void*)SendMessageW(lb, 0x199 /*LB_GETITEMDATA*/, (UINT)i, 0);
        int isConn = row_connected(obj), want = 0;
        if(isConn < 0) continue;
        if(action == VANQ_SYNC_CONNECTED && g_connSsidLen > 0 && rok((char*)obj+0xa8, 4)){
            WCHAR* nm = *(WCHAR**)((char*)obj+0xa8);
            want = rok(nm, (unsigned)(g_connSsidLen+1)*2) && wstrieq(nm, g_connSsidW);
        }
        if(want){
            hit++;
            if(!isConn){
                SetConnState(obj, 0, 1, g_connW);           /* = UpdateConnectedItemForSsid */
                changed = 1;
                o("sync: row "); ox((DWORD)i); o(" -> Connected\r\n");
            }
        } else if(isConn && nstale < 32) stale[nstale++] = obj;
    }
    /* Un-mark rows that are no longer the connected network (= RemoveConnectedStateFromAllItem).
     * On a connect we only do this once we found the right row, so a name we fail to match can
     * never wipe a mark wzcdlg set itself. */
    if(action == VANQ_SYNC_DISCONNECTED || hit > 0){
        for(i=0;i<nstale;i++){
            SetConnState(stale[i], 0, 0, 0);
            changed = 1;
            o("sync: row obj="); ox((DWORD)stale[i]); o(" -> not connected\r\n");
        }
    }
    if(!changed) return;                               /* steady state: no repaint, no flicker */
    if(Inv) Inv(lb, 0, 0);                             /* repaint the rows (no background erase) */
    if(self){
        ((pRefreshControls)((BYTE*)g_hwz + REFRESHCONTROLS_RVA))(self, 0);  /* XP relabels button */
    } else {
        /* LBN_SELCHANGE -> CWZCQuickCfg::OnListItemSelected -> RefreshControls, on the UI thread */
        UINT id = (UINT)GetWindowLongW(lb, -12 /*GWL_ID*/) & 0xffff;
        PostMessageW(van, 0x111 /*WM_COMMAND*/, (1u << 16) | id, (LONG)lb);
    }
}

/* Subclass of the VAN window: runs VANQ_SYNC_MSG on the UI thread, passes everything else on. */
static LONG WINAPI van_subproc(HWND h, UINT m, UINT w, LONG l){
    PVOID old = g_gp ? (PVOID)g_gp(h, g_oldProcProp) : 0;
    if(m == VANQ_SYNC_MSG){ van_sync_ui(h, (int)w, 1); return 1; }
    if(m == 0x82 /*WM_NCDESTROY*/ && old){
        SetWindowLongW(h, -4 /*GWL_WNDPROC*/, (LONG)old);  /* unhook before the window dies */
        if(g_rp) g_rp(h, g_oldProcProp);
        if(h == g_vanHooked) g_vanHooked = 0;
    }
    return old ? g_cwp(old, h, m, w, l) : 0;
}

/* Subclass `van` once (watcher thread).  Returns 1 when syncs will run on the UI thread. */
static int van_hook(HWND van){
    LONG old;
    if(!van) return 0;
    if(van == g_vanHooked) return 1;
    if(!van_this(van)) return 0;                       /* not the genuine VAN window */
    if(!g_cwp){
        HMODULE hu = GetModuleHandleW(L"USER32.DLL");
        if(!hu) return 0;
        g_cwp = (pCallWndProc)GetProcAddress(hu, "CallWindowProcW");
        g_gp  = (pGetPropW)GetProcAddress(hu, "GetPropW");
        g_rp  = (pRemovePropW)GetProcAddress(hu, "RemovePropW");
        g_spp = (pSetPropW)GetProcAddress(hu, "SetPropW");
        g_smt = (pSendMsgTimeout)GetProcAddress(hu, "SendMessageTimeoutW");
    }
    if(!g_cwp || !g_gp || !g_spp) return 0;
    old = GetWindowLongW(van, -4 /*GWL_WNDPROC*/);
    if(old == (LONG)van_subproc){ g_vanHooked = van; return 1; }
    if(!old) return 0;
    g_spp(van, g_oldProcProp, (HANDLE)old);            /* store BEFORE hooking: first message finds it */
    if(!SetWindowLongW(van, -4 /*GWL_WNDPROC*/, (LONG)van_subproc)){
        if(g_rp) g_rp(van, g_oldProcProp);
        return 0;
    }
    g_vanHooked = van;
    o("sync: VAN subclassed for UI-thread state updates, hwnd="); ox((DWORD)van); o("\r\n");
    return 1;
}

/* Watcher thread: make the open VAN reflect `action` (connected to g_connSsidW / disconnected). */
static void van_sync(int action){
    HWND van = (g_vanHooked && alive(g_vanHooked)) ? g_vanHooked : g_mainWnd;
    if(!van) return;
    if(van_hook(van)){
        DWORD r = 0;
        if(g_smt) g_smt(van, VANQ_SYNC_MSG, (UINT)action, 0, 0x0002 /*SMTO_ABORTIFHUNG*/, 3000, &r);
        else      SendMessageW(van, VANQ_SYNC_MSG, (UINT)action, 0);
        return;
    }
    /* Unknown wzcdlg layout: keep the pre-u61 behaviour (direct, from this thread). */
    if(!g_syncFallbackLogged){ g_syncFallbackLogged = 1; o("sync: VAN not recognised -> legacy badge path\r\n"); }
    if(action == VANQ_SYNC_CONNECTED) deliver_badge();
    else van_sync_ui(van, VANQ_SYNC_DISCONNECTED, 0);
}

static DWORD WINAPI watcher(PVOID p){
    HWND posted = 0;
    (void)p;
    for(;;){
        Sleep(300);
        capture_key();                       /* grab the WPA passphrase if a key dialog is up */
        g_foundDlg = 0; g_mainWnd = 0;
        EnumThreadWindows(g_mainTid, (PVOID)enumcb, 0);
        if(g_mainWnd){
            static pSetPropW sp = 0;
            if(!sp){
                HMODULE hu = GetModuleHandleW(L"USER32.DLL");
                if(!hu) hu = LoadLibraryW(L"USER32.DLL");
                if(hu) sp = (pSetPropW)GetProcAddress(hu, "SetPropW");
            }
            if(sp) sp(g_mainWnd, L"W2KWifiVAN", (HANDLE)1);
        }
        /* The fileport loader console sits maximized on top and does not pump messages,
         * so it cannot be minimized from the UI and it hides the VAN. We own the VAN, so
         * force it TOPMOST (HWND_TOPMOST=-1, SWP_NOMOVE|NOSIZE|SHOWWINDOW=0x43) each pass
         * -> it stays above the console and our clicks/screenshots reach it. */
        { static pSetWinPos swp=0;
          if(!swp){ HMODULE hu=GetModuleHandleW(L"USER32.DLL"); if(!hu) hu=LoadLibraryW(L"USER32.DLL");
                    if(hu) swp=(pSetWinPos)GetProcAddress(hu,"SetWindowPos"); }
          if(swp){ if(g_mainWnd) swp(g_mainWnd,(HWND)-1,0,0,0,0,0x43);
                   if(g_foundDlg) swp(g_foundDlg,(HWND)-1,0,0,0,0,0x43); } }
        if(g_mainWnd && !g_dumped){ if(dump_rows(g_mainWnd) > 0) g_dumped = 1; }
        /* A freshly opened window doesn't yet know what it is connected to, and -- more
         * importantly -- a link can come UP (or drop) in the BACKGROUND while the window
         * sits open: the service auto-connects from a saved profile with NO connect dialog,
         * so none of the dialog-path finalize runs and the row stayed "Automatic" until the
         * user reopened the window or bounced a task-pane link. Mirror what XP's wzcsvc does
         * -- notice the association change and push it to the open VAN -- by polling the
         * card's STABLE link state every pass and, on a TRANSITION, finalizing in place.
         * Skipped while a connect dialog is up (g_foundDlg): the manual-connect path below
         * is authoritative then. */
        { static int downStreak = 0;
          if(g_mainWnd && !g_foundDlg){
            WCHAR cur[36]; int curLen = 0;
            int ls = card_link_state(cur, &curLen);   /* 0 down, 1 up+name, 2 up(name unknown now) */
            if(ls == 1){
                int same = (curLen == g_connSsidLen), c;
                for(c=0; c<curLen && same; c++) if(cur[c] != g_connSsidW[c]) same = 0;
                downStreak = 0;
                if(!same){
                    int m = (curLen<35?curLen:35);
                    for(c=0;c<m;c++) g_connSsidW[c]=cur[c];
                    g_connSsidW[m]=0; g_connSsidLen=m;
                    o("watcher: live association adopted, len="); ox((DWORD)m); o("\r\n");
                    /* finalize exactly like the connect-dialog path: drive wzcdlg's own
                     * connection updater (sets the row conn sub-object + the Disconnect
                     * button), then paint the Connected badge. Done ONCE per transition
                     * (gated by !same) so there is no per-tick 0x401 spam or flicker. */
                    wznp_notify(g_mainWnd, g_connSsidW, WZCNP_CONNECT);
                    Sleep(120);
                    van_sync(VANQ_SYNC_CONNECTED);     /* mark row + relabel button, on the UI thread */
                }
            } else if(ls == 2){
                downStreak = 0;            /* up, name unreadable this instant -> keep state */
            } else { /* ls == 0: media down */
                /* Require TWO consecutive stable-down reads before dropping "Connected",
                 * so a one-off glitch can never blink the badge off (the flicker the user
                 * is sensitive to). A genuine disconnect stays down and clears on the 2nd
                 * pass (~0.6 s later). */
                if(g_connSsidLen > 0 && ++downStreak >= 2){
                    g_connSsidLen = 0; g_badgedObj = 0; downStreak = 0;
                    o("watcher: link down -> status cleared\r\n");
                    /* u61: push it into the open window NOW (what XP's 0x406 handler does):
                     * un-mark the Connected row and let RefreshControls turn the button back
                     * into "Connect". Before, only our own SSID copy was cleared, so the row
                     * and button stayed stale until the user clicked Refresh. */
                    van_sync(VANQ_SYNC_DISCONNECTED);
                }
            }
            /* Keep the connected row's "Connected" bit continuously set while the link is
             * up (ls 1 or 2), so wzcdlg's Disconnect button -- which decides Disconnect vs
             * Connect by reading that exact bit -- stays armed. deliver_badge is a no-op
             * (no repaint) when the bit is already set, so running it every ~0.3 s is cheap
             * and silent; it only repaints right after wzcdlg's refresh clears the bit,
             * closing the window in which a click would have mis-fired as Connect. Uses the
             * single card read above (ls) instead of a second OID query. */
            if(g_connSsidLen > 0 && ls != 0)
                van_sync(VANQ_SYNC_CONNECTED);         /* silent unless the mark was cleared */
          } else downStreak = 0;
        }
        if(g_foundDlg){
            if(g_foundDlg != posted){
                HWND dlg = g_foundDlg;
                HWND van = g_mainWnd;                    /* VAN list window, captured now */
                Sleep(700);                              /* let the dialog finish init */
                /* capture the target SSID: prefer exact raw bytes from WZCSetInterface (wzx.dll),
                 * falling back to parsing quotes from the connecting dialog text. */
                g_ssidLen = 0;
                if(query_wzx_target() > 0){
                    g_ssidLen = wf_bytes_to_wide(g_targetRawSsid, g_targetRawLen, g_ssidW, 36);
                } else {
                    EnumChildWindows(dlg, (PVOID)ssidcb, 0);
                }
                /* find the progress bar so we can animate it manually (W2K comctl32 v5
                 * ignores PBM_SETMARQUEE that XP's v6 uses -> otherwise the bar is static). */
                g_progBar = 0;
                EnumChildWindows(dlg, (PVOID)findprog, 0);
                o("watcher: connecting dlg, ssidLen="); ox((DWORD)g_ssidLen);
                o(" progbar="); ox((DWORD)g_progBar); o("\r\n");
                if(g_progBar) SendMessageW(g_progBar, 0x401 /*PBM_SETRANGE*/, 0, (100<<16));
                /* Animate the progress bar manually (XP's marquee is a no-op on W2K
                 * comctl32 v5) and try the dialog's OWN finalize triggers: WM_TIMER with
                 * the poll-timer id 0x14d (the 5.5s timer handler runs FinalizeConnected)
                 * and 0x4c8 (CheckStatus). Log if the dialog self-finalizes/closes. */
                /* TEST: do NOT interfere with the dialog's own completion. Just animate
                 * the progress bar and let the dialog's native 5.5s StateCheck poll run.
                 * If XP's wzcdlg self-finalizes (poll returns S_OK -> FinalizeConnected),
                 * it closes itself and natively renders Connected + Disconnect. Log whether
                 * and when that happens; only fall back to the synthetic badge if it does
                 * NOT self-complete within the window. */
                /* Animate the progress bar (XP's own CDialogConnectWaitForValidIP steps
                 * it via a 1s timer + PBM_SETPOS; W2K comctl32 v5 ignores the v6 marquee,
                 * so we step it here) for a realistic connect interval, then mark the row
                 * and close. The dialog's genuine completion is a wzcsvc TLV notification
                 * (PostMessage dlg,0x401,code,BSTR(TLV)) the port cannot yet synthesize, so
                 * we close it ourselves and badge the row. */
                /* HONEST connect: animate the progress bar while POLLING the adapter's
                 * real association (OID_802_11_SSID). Finalize "Connected" ONLY if the card
                 * genuinely associated to this SSID -- never on a timer alone. On the vwifi
                 * demo the connect really associates, so this still shows Connected; on a real
                 * card that did not associate (e.g. wrong key, or no set-OID path yet) it stays
                 * honestly Not connected instead of faking success. */
                {
                    int t, pos=0, assoc=0;
                    for(t=0; t<90; t++){                  /* up to ~9s: animate + poll assoc */
                        if(!alive(dlg)){ o("watcher: dialog self-closed at t="); ox((DWORD)t); o("\r\n"); break; }
                        if(g_progBar){ pos=(pos+5)%101; SendMessageW(g_progBar, 0x402 /*PBM_SETPOS*/, (UINT)pos, 0); }
                        if((t % 6)==5 && real_assoc((const unsigned char*)g_targetRawSsid, g_targetRawLen, g_ssidW, (int)g_ssidLen)){ assoc=1; o("watcher: REAL assoc at t="); ox((DWORD)t); o("\r\n"); break; }
                        Sleep(100);
                    }
                    g_mainWnd = van;
                    if(assoc){
                        /* latch the associated SSID persistently (g_ssidLen is wiped every
                         * tick by capture_key) so the badge can be re-applied after Refresh. */
                        { int ci, m=(g_ssidLen<35?g_ssidLen:35);
                          for(ci=0; ci<m; ci++) g_connSsidW[ci]=g_ssidW[ci];
                          g_connSsidW[m]=0; g_connSsidLen=m; }
                        /* genuinely associated -> finalize Connected the real way: 0x401
                         * updater (conn sub-object + Disconnect), close the dialog, then
                         * SetRowConnected + invalidate so the row paints "Connected". */
                        wznp_notify(van, g_ssidW, 0x10004); Sleep(250);
                        if(alive(dlg)){ PostMessageW(dlg, 0x111, 2, 0); Sleep(700); }
                        g_mainWnd = van; Sleep(250);
                        van_sync(VANQ_SYNC_CONNECTED);   /* mark row + relabel button, on the UI thread */
                        o("watcher: finalized Connected (verified)\r\n");
                        /* the link is authenticated now; give the 4-way handshake a
                         * moment to install keys, then (re)acquire a DHCP lease so the
                         * adapter gets a real IP instead of a 169.254 APIPA address. */
                        Sleep(1500);
                        trigger_dhcp_renew();
                    } else {
                        /* NOT associated -> tell the truth: close the connecting dialog and
                         * leave the row Not connected. No badge, no fake "Connected". */
                        if(alive(dlg)){ PostMessageW(dlg, 0x111, 2, 0); o("watcher: cancel -> honest not-connected\r\n"); Sleep(700); }
                    }
                    Sleep(200); dump_rows(van);
                    posted = dlg;
                }
            }
        } else posted = 0;
    }
}

/* ===================== task-pane "properties" links =========================
 * The VAN left pane's two "Related Tasks" links that open a property sheet --
 * "Change the order of preferred networks" (EndDialog code 0x1b63) and "Change
 * advanced settings" (0x1b69) -- close the modal with that action code, expecting
 * the host (netshell, on XP) to open the Wireless Networks property page. That
 * page is built on the XP connection-manager COM that Windows 2000 does not have,
 * so there is nothing to open. Rather than let the VAN silently vanish (the
 * user-visible "it closes/crashes" bug), we handle the code ourselves: explain
 * the Windows 2000 limitation and re-open the VAN. The in-place links (Refresh,
 * Set up a wireless network, Learn) never return here -- they act without closing
 * the modal -- so only these property-sheet codes reach this path. */
static void show_task_unavailable(LONG code){
    typedef void (WINAPI *pShow)(HWND);
    static pShow showPref = 0, showAdv = 0; static int resolved = 0;
    /* The two left-pane property-sheet links are now real dialogs implemented in
     * wzx.dll (the WZC backend that owns the saved-network list + settings):
     *   0x1b63 "Change the order of preferred networks" -> WzxShowPreferred
     *   0x1b69 "Change advanced settings"               -> WzxShowAdvanced
     * wzx.dll is already in this process (wzcdlg imports it as WZCSAPI). */
    if(!resolved){
        HMODULE hwx = GetModuleHandleW(L"wzx.dll");
        if(!hwx) hwx = LoadLibraryW(L"wzx.dll");
        if(hwx){ showPref = (pShow)GetProcAddress(hwx, "WzxShowPreferred");
                 showAdv  = (pShow)GetProcAddress(hwx, "WzxShowAdvanced"); }
        resolved = 1;
        o("resolve wzx dialogs: pref="); ox((DWORD)showPref); o(" adv="); ox((DWORD)showAdv); o("\r\n");
    }
    if(code==0x1b63 && showPref){ o("task: preferred-networks dialog\r\n"); showPref(0); return; }
    if(code==0x1b69 && showAdv ){ o("task: advanced-settings dialog\r\n");  showAdv(0);  return; }
    /* Any other task code we don't implement: a brief note, VAN stays alive. */
    { static pMessageBox mb = 0;
      if(!mb){ HMODULE hu=GetModuleHandleW(L"USER32.DLL"); if(!hu) hu=LoadLibraryW(L"USER32.DLL");
               if(hu) mb=(pMessageBox)GetProcAddress(hu,"MessageBoxW"); }
      if(mb) mb(0, L"This wireless task isn't available in this version.",
                   L"Wireless Network Connection", 0x40 | 0x10000 | 0x40000);
    }
}

/* ---- DHCP: re-request an IP once the link is really authenticated ----------
 * On a real card the TCP/IP stack often runs DHCP during open-system
 * association, before the WPA handshake authorises the port, so the first DHCP
 * exchange is dropped and the adapter falls back to a 169.254.x APIPA address
 * with no gateway/DNS.  After a genuine association we kick DHCP again so it
 * acquires a real lease now that data frames can actually flow. */
static void trigger_dhcp_renew(void){
    WCHAR exe[MAX_PATH + 32], cmd[MAX_PATH + 48];
    TSTARTUP si; TPROCINFO pi; int i;
    for(i=0;i<(int)sizeof(si);i++) ((BYTE*)&si)[i]=0;
    for(i=0;i<(int)sizeof(pi);i++) ((BYTE*)&pi)[i]=0;
    si.cb = sizeof(si); si.flags = 1 /*STARTF_USESHOWWINDOW*/; si.show = 0 /*SW_HIDE*/;
    wf_get_system_dir(exe, MAX_PATH);
    wf_wcscat(exe, MAX_PATH + 32, L"\\ipconfig.exe");
    cmd[0] = L'"'; cmd[1] = 0;
    wf_wcscat(cmd, MAX_PATH + 48, exe);
    wf_wcscat(cmd, MAX_PATH + 48, L"\" /renew");
    if(CreateProcessW(exe, cmd, 0,0,0, 0x08000000 /*CREATE_NO_WINDOW*/, 0,0, &si, &pi)){
        if(pi.hThr)  CloseHandle(pi.hThr);
        if(pi.hProc) CloseHandle(pi.hProc);
        o("dhcp renew kicked\r\n");
    } else { o("dhcp renew FAILED err="); ox(GetLastError()); o("\r\n"); }
}

void __stdcall start(void)
{
    HMODULE hwz;
    pStart StartMain;
    LONG rc;
    WCHAR logPath[MAX_PATH + 40];

    /* log to <DataDir>\wzx.log (write-through). Fall back to %TEMP%\WiFiWizard-ui.log. */
    wf_make_data_path(logPath, MAX_PATH + 40, L"wzx.log");
    g_com = CreateFileW(logPath, 4, 3, 0, 4, 0x80000000u, 0);
    if(g_com == (HANDLE)-1){
        wf_get_temp_file_path(logPath, MAX_PATH + 40, L"WiFiWizard-ui.log");
        g_com = CreateFileW(logPath, 4, 3, 0, 4, 0x80000000u, 0);
    }
    o("\r\n===VANQ(watcher)=== build=u61 (window follows real link state: Disconnect clears Connected + button; u60 crash fix)\r\n");
    o("step: log opened\r\n");

    /* make sure the dependency chain is present before wzcdlg */
    LoadLibraryA("xpsp2res.dll");
    {
        HMODULE hres = GetModuleHandleW(L"xpsp2res.dll");
        HMODULE hu = GetModuleHandleW(L"USER32.DLL");
        if(!hu) hu = LoadLibraryW(L"USER32.DLL");
        if(hres && hu){
            pLoadStringW ls = (pLoadStringW)GetProcAddress(hu, "LoadStringW");
            if(ls){
                WCHAR tmp[64];
                if(ls(hres, 0x3eb5, tmp, 64) > 0) wf_wcscpy(g_connW, 64, tmp);
            }
        }
    }
    hwz = LoadLibraryA("wzcdlg.dll");
    g_hwz = hwz;
    o("LoadLibrary(wzcdlg)="); ox((DWORD)hwz); o("\r\n");
    if(!hwz){ o("wzcdlg load FAILED err="); ox(GetLastError()); o("\r\n"); ExitProcess(3); }

    /* Compatibility adaptation: the VAN dialog only lists a network whose node
     * carries an "in-range" flag (+0x70==1) that real XP sets from the live NDIS
     * driver scan.  A synthetic WZC backend can't drive that, so relax the
     * dialog's in-range gate in memory (filter @ RVA 0x267d5: jne reject -> nop). */
    {
        BYTE* p = (BYTE*)hwz + 0x267d5;
        DWORD oldp = 0;
        if(p[0]==0x75 && p[1]==0x65){
            if(VirtualProtect(p, 2, 0x40 /*PAGE_EXECUTE_READWRITE*/, &oldp)){
                p[0]=0x90; p[1]=0x90;
                VirtualProtect(p, 2, oldp, &oldp);
                o("patched in-range gate (0x267d5)\r\n");
            } else o("VirtualProtect failed\r\n");
        } else { o("in-range gate bytes unexpected: "); ox(p[0]); ox(p[1]); o("\r\n"); }
    }

    /* Compatibility adaptation #2: the per-network builder (RVA 0x31807) treats
     * "no 802.1X/EAP profile" as return code 0xd, which the node find/create loop
     * reads as an error and DISCARDS the node.  Our WEP/WPA-PSK/open networks have
     * no EAP, and W2K's wzcsapi EAP data is XP-incompatible (crashes), so make the
     * no-EAP path return 0 (keep the node): patch its return imm 0x0d -> 0x00. */
    {
        BYTE* p = (BYTE*)hwz + 0x31a5a;
        DWORD oldp = 0;
        if(p[0]==0x0d){
            if(VirtualProtect(p, 1, 0x40, &oldp)){
                p[0]=0x00;
                VirtualProtect(p, 1, oldp, &oldp);
                o("patched no-EAP keep (0x31a5a)\r\n");
            } else o("VirtualProtect2 failed\r\n");
        } else { o("no-EAP byte unexpected: "); ox(p[0]); o("\r\n"); }
    }

    /* Compatibility adaptation #3: on Connect, ValidNetworkToUse (RVA 0x22cad)
     * rejects a network whose BSS type doesn't match the interface's "networks to
     * access" policy, which a synthetic interface reports as excluding APs.  Make
     * the policy-match check (je valid @ 0x22cdd) unconditional so infrastructure
     * networks connect and reach the key-entry dialog. (0f 84 -> 90 e9 = nop;jmp) */
    {
        BYTE* p = (BYTE*)hwz + 0x22cdd;
        DWORD oldp = 0;
        if(p[0]==0x0f && p[1]==0x84){
            if(VirtualProtect(p, 2, 0x40, &oldp)){
                p[0]=0x90; p[1]=0xe9;
                VirtualProtect(p, 2, oldp, &oldp);
                o("patched connect policy (0x22cdd)\r\n");
            } else o("VirtualProtect3 failed\r\n");
        } else { o("connect-policy bytes unexpected\r\n"); }
    }

    /* Compatibility adaptation #4: the row status selector (RVA 0x338de) renders the
     * right-hand status word.  For the Connected state (vtable+0x64 true) it does NOT
     * push a resource like its siblings ("Automatic"=0x3eb6, "Manual"=0x3eb7, "On
     * Demand"=0x3eb8); instead it calls a builder (0x5df45615) that reads the live
     * connection-detail object at row+0x04 to choose Connected/Acquiring/Limited.  On
     * the synthetic backend no wzcsvc populates row+0x04, so the builder returns empty
     * and the connected row paints BLANK.  Our connection is always fully connected, so
     * make the connected branch load the real "Connected" resource (0x3eb5) via the same
     * LoadString+assign (0x5df230b5) the sibling statuses use.  Patch the 35-byte branch
     * at RVA 0x3390c -> `push 0x3eb5; jmp 0x5df43961; nop...`. */
    {
        BYTE* p = (BYTE*)hwz + 0x3390c;
        DWORD oldp = 0; int k;
        if(p[0]==0x8d && p[1]==0x45 && p[2]==0xec){        /* lea -0x14(ebp),eax */
            if(VirtualProtect(p, 0x23, 0x40, &oldp)){
                p[0]=0x68; p[1]=0xb5; p[2]=0x3e; p[3]=0x00; p[4]=0x00;   /* push 0x3eb5 */
                p[5]=0xe9; p[6]=0x4b; p[7]=0x00; p[8]=0x00; p[9]=0x00;   /* jmp 0x5df43961 */
                for(k=10;k<0x23;k++) p[k]=0x90;                          /* nop pad */
                VirtualProtect(p, 0x23, oldp, &oldp);
                o("patched connected-status->\"Connected\" (0x3390c)\r\n");
            } else o("VirtualProtect4 failed\r\n");
        } else { o("conn-status bytes unexpected: "); ox(p[0]); ox(p[1]); o("\r\n"); }
    }

    /* Compatibility adaptation #5 (u60): the Disconnect crash.  Clicking Disconnect runs
     *   CWZCQuickCfg::OnButtonAction -> CWispCoordinator::Disconnect
     *     -> SavePreferredConfigs -> ClosestSupportedCipher / ClosestSupportedAuthMode
     * (also reached when a new profile is saved on Connect).  On XP these clamp the saved
     * profile's cipher/auth to what the NIC reports: they test a capability bit at
     * coordinator+0x30 (bit 0x200) and, if set, walk a {auth,cipher} pair table whose
     * pointer is at coordinator+0x38.  On our backend those two slots hold wzx's
     * rdSSID.pData and rdBSSID.pData, so the bit is whatever the SSID heap address
     * happens to be, and the "table" is the 6-byte BSSID buffer -> its "count" is heap
     * junk and the loop runs off the heap (Dr. Watson: AV at wzcdlg+0x320ba, every time
     * the bit was set).  When the bit was clear they instead silently downgraded the
     * saved profile (WPA2->WPA, AES->whatever the pointer's low byte said).
     * wzx already reports every capability (dwCapabilities=0xFFFFFFFF), so the correct
     * answer is "supported as requested": make both return their argument unchanged.
     *   mov eax,[esp+4] ; ret 4      (both are __thiscall with one stack arg)          */
    {
        static const BYTE ident[7] = {0x8b,0x44,0x24,0x04, 0xc2,0x04,0x00};
        static const struct { DWORD rva; BYTE expect[9]; const char* name; } fx[2] = {
            { 0x32085, {0x8b,0xff,0x55,0x8b,0xec,0x51,0x8b,0x41,0x30}, "ClosestSupportedCipher"   },
            { 0x31ed6, {0x8b,0xff,0x55,0x8b,0xec,0xf6,0x41,0x31,0x02}, "ClosestSupportedAuthMode" },
        };
        int f, k;
        for(f=0; f<2; f++){
            BYTE* p = (BYTE*)hwz + fx[f].rva;
            DWORD oldp = 0; int match = 1;
            for(k=0;k<9;k++) if(p[k]!=fx[f].expect[k]){ match=0; break; }
            if(!match){ o(fx[f].name); o(" bytes unexpected (not patched)\r\n"); continue; }
            if(VirtualProtect(p, 7, 0x40, &oldp)){
                for(k=0;k<7;k++) p[k]=ident[k];
                VirtualProtect(p, 7, oldp, &oldp);
                o("patched "); o(fx[f].name); o(" -> identity\r\n");
            } else { o("VirtualProtect5 failed for "); o(fx[f].name); o("\r\n"); }
        }
    }

    /* start the synthetic-service notification thread before the modal UI */
    g_mainTid = GetCurrentThreadId();
    CreateThread(0, 0, (PVOID)watcher, 0, 0, 0);
    o("watcher thread started (main tid="); ox(g_mainTid); o(")\r\n");

    /* Control Panel "Wireless Network Setup Wizard" launches us with "/setup":
     * run wzcdlg's wireless setup wizard (FlashConfigRunWizard) instead of the
     * network-list window. wzcdlg + its shims are already loaded + patched here,
     * so the wizard resolves exactly like the VAN's "Set up a wireless network"
     * link does. */
    {
        LPWSTR cl = GetCommandLineW(); int setup = 0, i;
        if(cl){ for(i=0; cl[i]; i++){
            if((cl[i]=='s'||cl[i]=='S') && (cl[i+1]=='e'||cl[i+1]=='E') &&
               (cl[i+2]=='t'||cl[i+2]=='T') && (cl[i+3]=='u'||cl[i+3]=='U') &&
               (cl[i+4]=='p'||cl[i+4]=='P')){ setup=1; break; } } }
        if(setup){
            typedef LONG (WINAPI *pWiz)(DWORD,DWORD);
            pWiz Wiz = (pWiz)GetProcAddress(hwz, "FlashConfigRunWizard");
            o("setup mode: FlashConfigRunWizard="); ox((DWORD)(ULONG)Wiz); o("\r\n");
            if(Wiz){ LONG wr = Wiz(0, 1); o("wizard returned rc="); ox((DWORD)wr); o("\r\n"); }
            else o("FlashConfigRunWizard not found\r\n");
            o("===VANQ_DONE(setup)===\r\n");
            ExitProcess(0);
        }
    }

    StartMain = (pStart)((BYTE*)hwz + STARTMAINMODALWINDOW_RVA);
    /* Host the modal in a loop so the two property-sheet task-pane links (which
     * EndDialog the VAN with an action code 0x1b62-0x1b6b) no longer make the
     * window vanish: handle the code, then re-open. A real close (IDCANCEL=2, the
     * window's X) or any non-task code falls through and exits. */
    for(;;){
        o("calling StartMainModalWindow(guid, \"\", 0, \"\")...\r\n");
        rc = StartMain(g_guid, &g_emptyStr, 0, &g_emptyStr);
        o("StartMainModalWindow returned rc="); ox((DWORD)rc); o("\r\n");
        if(rc >= 0x1b62 && rc <= 0x1b6b){
            o("task-pane property link (code in range) -> explain + reopen\r\n");
            show_task_unavailable(rc);
            g_dumped = 0;                 /* allow a fresh row dump on the re-opened VAN */
            continue;
        }
        break;
    }

    /* The window was closed by the user.  We exit; the always-resident WiFiTray.exe
     * keeps the notification-area icon (and live status) and relaunches this window
     * when its icon is double-clicked, so the connection state is kept. */
    o("===VANQ_DONE===\r\n");
    ExitProcess(0);
}
