/* traywifi.exe - Windows 2000-style wireless connection tray icon, DYNAMIC.
 * Shows the classic two-overlapping-monitors network icon in the notification
 * area and animates it (screens flash cyan on "activity"), exactly like the real
 * W2K Local Area Connection tray icon. Icon artwork is the genuine W2K netshell.dll
 * frames (idle=126, activity=125/135), embedded as DIBs and built at runtime with
 * CreateIconFromResourceEx scaled to 16x16. Self-contained; no netshell dependency.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
#include "icons_data.h"
#include "../driver/vwioctl.h"   /* \\.\VWIFI state ABI (shared with wzx) */

typedef UINT WPARAM; typedef LONG LPARAM; typedef LONG LRESULT;
typedef LRESULT (WINAPI *WNDPROC)(HWND,UINT,WPARAM,LPARAM);

APIimp VOID    WINAPI ExitProcess(UINT);
APIimp HMODULE WINAPI GetModuleHandleW(LPCWSTR);
APIimp HMODULE WINAPI LoadLibraryW(LPCWSTR);
APIimp PVOID   WINAPI GetProcAddress(HMODULE,LPCSTR);
APIimp BOOL    WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp LONG    WINAPI RegOpenKeyExA(HKEY,LPCSTR,DWORD,DWORD,HKEY*);
APIimp LONG    WINAPI RegEnumKeyExA(HKEY,DWORD,char*,LPDWORD,LPDWORD,char*,LPDWORD,PVOID);

typedef struct { UINT style; WNDPROC lpfnWndProc; int cbClsExtra; int cbWndExtra;
                 HINSTANCE hInstance; HICON hIcon; PVOID hCursor; PVOID hbrBackground;
                 LPCWSTR lpszMenuName; LPCWSTR lpszClassName; } WNDCLASSW;
typedef struct { LONG x,y; } POINTm;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINTm pt; } MSGm;

APIimp WORD    WINAPI RegisterClassW(const WNDCLASSW*);
APIimp HWND    WINAPI CreateWindowExW(DWORD,LPCWSTR,LPCWSTR,DWORD,int,int,int,int,HWND,PVOID,HINSTANCE,PVOID);
APIimp LRESULT WINAPI DefWindowProcW(HWND,UINT,WPARAM,LPARAM);
APIimp BOOL    WINAPI GetMessageW(MSGm*,HWND,UINT,UINT);
APIimp BOOL    WINAPI TranslateMessage(const MSGm*);
APIimp LRESULT WINAPI DispatchMessageW(const MSGm*);
APIimp UINT    WINAPI SetTimer(HWND,UINT,UINT,PVOID);
APIimp VOID    WINAPI PostQuitMessage(int);

/* Shell v5 (Windows 2000) NOTIFYICONDATAW: the V2 layout with balloon fields
 * (szInfo/szInfoTitle/dwInfoFlags) so the tray can pop an XP-style "Connected to X"
 * balloon. cbSize = sizeof = 936 is NOTIFYICONDATAW_V2_SIZE, which W2K's shell32 5.0
 * accepts. */
typedef struct { DWORD cbSize; HWND hWnd; UINT uID; UINT uFlags; UINT uCallbackMessage;
                 HICON hIcon; WCHAR szTip[128];
                 DWORD dwState; DWORD dwStateMask;
                 WCHAR szInfo[256]; UINT uTimeout;
                 WCHAR szInfoTitle[64]; DWORD dwInfoFlags; } NOTIFYICONDATAW;   /* V2 size = 936 */
APIimp BOOL WINAPI Shell_NotifyIconW(DWORD, NOTIFYICONDATAW*);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp UINT WINAPI RegisterWindowMessageW(const WCHAR*);

/* --- self-logging so a missing tray icon is diagnosable (<DataDir>\tray.log) --- */
static HANDLE g_log;
static int  sl_(const char* s){ int n=0; while(s[n]) n++; return n; }
static void L(const char* s){ DWORD w; if(g_log && g_log!=(HANDLE)-1) WriteFile(g_log,s,(DWORD)sl_(s),&w,0); }
static void Lx(DWORD v){ char b[11]; int i; b[0]='0'; b[1]='x'; for(i=9;i>=2;i--){ b[i]="0123456789abcdef"[v&0xF]; v>>=4; } b[10]=0; L(b); }
static void logopen(void){ WCHAR lp[MAX_PATH+40]; wf_make_data_path(lp,MAX_PATH+40,L"tray.log"); g_log=CreateFileW(lp,4,3,0,4,0x80000000u,0); }

/* ---- open "Choose a wireless network" when the tray icon is double-clicked,
 * and a right-click menu (Open / Collect debug log) ---- */
APIimp HWND  WINAPI FindWindowW(const WCHAR*, const WCHAR*);
APIimp BOOL  WINAPI SetForegroundWindow(HWND);
APIimp DWORD WINAPI GetModuleFileNameW(HMODULE, WCHAR*, DWORD);
APIimp BOOL  WINAPI CreateProcessW(const WCHAR*, WCHAR*, PVOID, PVOID, BOOL, DWORD, PVOID, const WCHAR*, PVOID, PVOID);
APIimp PVOID WINAPI CreatePopupMenu(void);
APIimp BOOL  WINAPI AppendMenuW(PVOID,UINT,UINT,const WCHAR*);
APIimp BOOL  WINAPI TrackPopupMenu(PVOID,UINT,int,int,int,HWND,const void*);
APIimp BOOL  WINAPI GetCursorPos(PVOID);
APIimp BOOL  WINAPI DestroyMenu(PVOID);
typedef struct { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                 WORD show, cbr2; PVOID r3; HANDLE in,out,err; } STARTUPW;   /* 68 bytes */
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } PROCINFOt;
typedef struct { LONG x, y; } POINTt;
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONUP     0x0205

typedef HICON (WINAPI *pCIFRE)(const BYTE*, DWORD, BOOL, DWORD, int, int, UINT);

#define WM_DESTROY 2
#define WM_TIMER   0x113
#define NIM_ADD    0
#define NIM_MODIFY 1
#define NIM_DELETE 2
#define NIF_MESSAGE 1
#define NIF_ICON    2
#define NIF_TIP     4
#define NIF_INFO    0x10   /* balloon: szInfo / szInfoTitle / dwInfoFlags are valid */
#define WM_APP      0x8000

static HICON g_frames[6];   /* 0 idle(48) 1 RX(46) 2 TX(47) 3 both(45) : connected flash;
                               4 disconnected(57, monitor+redX) ; 5 no-adapter(51, big redX) */
static int   g_nframes;
static NOTIFYICONDATAW g_nid;
/* genuine W2K LAN animation: screens flash (RX=front, TX=back, both) with idle gaps,
 * mimicking real bursty traffic. Indices into g_frames[0..3]. */
static const unsigned char g_pattern[] = {0,1,0,2,1,3,0,2,0,1,3,2,1,0,2,3,0,1,2,0,3,1,0,2,1,0};
static int g_pi=0;

/* connection state.  In the VM it comes from the virtual adapter (\\.\VWIFI);
 * on real hardware it comes from the wlset helper (\\.\WLSET), which is bound to
 * the real card and reports the WPA handshake state.  The icon is ALWAYS shown
 * (so a double-click can always open the window) - it never removes itself just
 * because the virtual device is absent, which is why it never appeared on real
 * hardware before. */
#define ST_NODEV 0   /* neither control device present (still show the icon)    */
#define ST_DISC  1   /* adapter present but not associated                      */
#define ST_CONN  2   /* associated + WPA handshake complete (really connected)  */
#define ST_AUTH  3   /* associated, WPA 4-way handshake in progress             */
#define ST_FAIL  4   /* WPA handshake failed (wrong key / security mismatch)    */
#define WLSET_WPA_STATUS 0x80102410u   /* out = 4 bytes {active,done,fail,state} */
#define WLSET_GETLOG     0x80102418u   /* out = the kernel trace ring buffer (text) */
static void zero(void* p,int n){ BYTE* b=(BYTE*)p; int i; for(i=0;i<n;i++) b[i]=0; }

/* Mirror the wlset kernel trace to C:\van\wlset-live.log so it SURVIVES a BSOD.
 * The handshake's detailed trace otherwise lives only in kernel RAM (read back via
 * WiFiDebug), which is lost if the machine bugchecks. The tray runs continuously and
 * already talks to \\.\WLSET, so it flushes the ring to disk every poll - fast during
 * the handshake - leaving the last kernel operation before any crash on disk. */
static DWORD g_lastLogLen = 0xFFFFFFFFu;
static void flush_wlset_log(int force){
    HANDLE h, f; DWORD br=0; static BYTE kb[16384];
    h=CreateFileA("\\\\.\\WLSET", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h==(HANDLE)-1) return;
    if(DeviceIoControl(h, WLSET_GETLOG, 0,0, kb, sizeof(kb), &br, 0) && br>0 && (force || br!=g_lastLogLen)){
        WCHAR lp[MAX_PATH+40];
        wf_make_data_path(lp, MAX_PATH+40, L"wlset-live.log");
        f=CreateFileW(lp, 0x40000000u, 3, 0, 2 /*CREATE_ALWAYS*/, 0x80000000u /*WRITE_THROUGH*/, 0);
        if(f!=(HANDLE)-1){ DWORD w; WriteFile(f, kb, br, &w, 0); CloseHandle(f); g_lastLogLen=br; }
    }
    CloseHandle(h);
}
/* the associated network's SSID (ASCII), captured by adapter_associated() so the tray
 * tooltip and the balloon can name the network, XP-style. */
static char g_curSsid[36]; static int g_curSsidLen=0;
static int g_curSpeedMbps=0, g_curSpeedTenth=0;  /* OID_GEN_LINK_SPEED -> N.N Mbps */
static int g_curRssi=0, g_haveRssi=0;   /* OID_802_11_RSSI (signed dBm) -> signal strength */
static int g_netsInRange=0;             /* OID_802_11_BSSID_LIST count (for the "detected" balloon) */
static int g_detectedShown=0;           /* "networks detected" balloon shown once per disconnected period */
static const WCHAR* rssi_word(int dbm){ /* XP-style signal words */
    if(dbm>=-57) return L"Excellent"; if(dbm>=-68) return L"Good";
    if(dbm>=-80) return L"Low"; return L"Poor"; }
/* Is the real Wi-Fi card associated to a network right now? This is the SAME honest
 * signal the VAN uses (OID_802_11_SSID): true whenever the card is on a network, even
 * if our WPA 'done' latch never set (a looping AP keeps it from latching). Walk the net
 * adapters, pick the wireless one, ask for its current SSID (and capture it). */
static int adapter_associated(void){
    HKEY k; char name[300]; DWORD idx,nl; int assoc=0;
    if(RegOpenKeyExA((HKEY)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0,0x20019,&k)!=0) return 0;
    for(idx=0;;idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid,br,pm; BYTE sb[64];
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(h==(HANDLE)-1) continue;
        oid=0x00010202u; pm=0; br=0;                 /* OID_GEN_PHYSICAL_MEDIUM */
        if(DeviceIoControl(h,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1){
            oid=0x0D010102u; br=0;                   /* OID_802_11_SSID (current assoc) */
            if(DeviceIoControl(h,0x00170002u,&oid,4,sb,sizeof(sb),&br,0)){
                DWORD slv=*(DWORD*)sb;
                if(slv>0 && slv<=32){ DWORD c; assoc=1;
                    for(c=0;c<slv;c++) g_curSsid[c]=(char)sb[4+c];
                    g_curSsid[slv]=0; g_curSsidLen=(int)slv;
                    { DWORD spd=0,sr=0,so=0x00010107u;   /* OID_GEN_LINK_SPEED (100-bps units) */
                      if(DeviceIoControl(h,0x00170002u,&so,4,&spd,4,&sr,0) && spd>0){
                          g_curSpeedMbps=(int)(spd/10000); g_curSpeedTenth=(int)((spd/1000)%10); } }
                    { int rv=0; DWORD sr=0,so=0x0D010206u;   /* OID_802_11_RSSI (signal, dBm) */
                      g_haveRssi=0;
                      if(DeviceIoControl(h,0x00170002u,&so,4,&rv,4,&sr,0)){ g_curRssi=rv; g_haveRssi=1; } }
                }
            }
            /* how many networks are in range -- drives the "wireless networks detected"
             * balloon when we're not connected. OID_802_11_BSSID_LIST's first DWORD is
             * the count. */
            { static unsigned char bl[4096]; DWORD br2=0,bo=0x0D010217u;
              if(DeviceIoControl(h,0x00170002u,&bo,4,bl,sizeof(bl),&br2,0) && br2>=4)
                  g_netsInRange=(int)(*(DWORD*)bl); }
            CloseHandle(h); break;                   /* first wireless adapter only */
        }
        CloseHandle(h);
    }
    RegCloseKey(k);
    return assoc;
}
static int query_state(void){
    HANDLE h; DWORD br; int r;
    /* VM path: the virtual test adapter */
    h=CreateFileA("\\\\.\\VWIFI", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h!=(HANDLE)-1){
        VWIFI_IOCTL_STATE st; zero(&st,sizeof st); r=ST_DISC;
        if(DeviceIoControl(h, IOCTL_VWIFI_STATE, 0,0, &st, sizeof st, &br, 0))
            r = st.Connected ? ST_CONN : ST_DISC;
        CloseHandle(h);
        return r;
    }
    /* real-hardware path. First the honest truth: is the card ASSOCIATED? If so it is
     * connected -- the same thing the VAN shows -- even when our WPA 'done' latch never
     * sets (a looping AP keeps it from latching). That is why the icon never switched to
     * connected. The check walks the registry, so cache it ~2 s (timer fires at 150 ms). */
    { static int acnt=0; static int acached=0;
      if((acnt++ % 13)==0) acached=adapter_associated();
      if(acached) return ST_CONN; }
    /* not associated: the wlset helper's handshake state gives AUTH / FAIL / DISC */
    h=CreateFileA("\\\\.\\WLSET", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h!=(HANDLE)-1){
        UCHAR ws[8]; DWORD n=0; r=ST_DISC;
        zero(ws,sizeof ws);
        if(DeviceIoControl(h, WLSET_WPA_STATUS, 0,0, ws, sizeof ws, &n, 0) && n>=4){
            if(ws[2])      r=ST_FAIL;   /* fail  */
            else if(ws[0]) r=ST_AUTH;   /* active, not yet done */
            else           r=ST_DISC;
        }
        CloseHandle(h);
        return r;
    }
    return ST_NODEV;   /* neither device: still show a (disconnected) icon */
}
static int g_state=-1, g_shown=0, g_tick=0;
static UINT g_taskbarCreated=0;   /* "TaskbarCreated" broadcast: re-add icon when Explorer (re)starts */
static int  g_addTries=0;         /* NIM_ADD retry counter (taskbar may not be ready at logon) */
static void setTip(const WCHAR* s){ int i; for(i=0;i<127 && s[i]; i++) g_nid.szTip[i]=s[i]; g_nid.szTip[i]=0; }
/* append ASCII src (the captured SSID) into a WCHAR buffer at *pp, capped at cap */
static void wapp_ascii(WCHAR* d, int* pp, const char* src, int n, int cap){
    WCHAR tmp[64]; int q, wn;
    wn = wf_bytes_to_wide(src, n, tmp, 64);
    for(q=0; q<wn && *pp<cap; q++) d[(*pp)++] = tmp[q];
}
static void wapp(WCHAR* d, int* pp, const WCHAR* s, int cap){
    int q; for(q=0;s[q] && *pp<cap;q++) d[(*pp)++]=s[q]; }
/* append a non-negative decimal number into a WCHAR buffer */
static void wapp_num(WCHAR* d, int* pp, int n, int cap){
    WCHAR tmp[12]; int t=0; if(n<0) n=0;
    if(n==0){ if(*pp<cap) d[(*pp)++]='0'; return; }
    while(n>0 && t<11){ tmp[t++]=(WCHAR)('0'+(n%10)); n/=10; }
    while(t>0 && *pp<cap) d[(*pp)++]=tmp[--t]; }

/* open the wireless window on a tray double-click: focus it if it is already up,
 * else launch ChooseWirelessNetwork.exe from this tray exe's own directory. */
static const WCHAR g_vanTitle[] = {'W','i','r','e','l','e','s','s',' ','N','e','t','w','o','r','k',' ','C','o','n','n','e','c','t','i','o','n',0};
static const WCHAR g_vanExe[]   = {'C','h','o','o','s','e','W','i','r','e','l','e','s','s','N','e','t','w','o','r','k','.','e','x','e',0};
static const WCHAR g_dbgExe[]   = {'W','i','F','i','D','e','b','u','g','.','e','x','e',0};
static const WCHAR g_mOpenTxt[] = {'&','O','p','e','n',0};
static const WCHAR g_mDbgTxt[]  = {'&','C','o','l','l','e','c','t',' ','d','e','b','u','g',' ','l','o','g',0};
/* launch a sibling exe from this tray exe's own directory (\WiFi Wizard\...) */
static void launch_sibling(const WCHAR* exeName){
    WCHAR path[600]; STARTUPW si; PROCINFOt pi; DWORD n; int i, slash=-1;
    n = GetModuleFileNameW(0, path, 540);
    if(n==0 || n>540) return;
    for(i=0;i<(int)n;i++) if(path[i]=='\\') slash=i;
    if(slash<0) return;
    for(i=0; exeName[i]; i++) path[slash+1+i]=exeName[i];
    path[slash+1+i]=0;
    zero(&si,sizeof si); zero(&pi,sizeof pi); si.cb=sizeof si;
    if(CreateProcessW(path, 0, 0,0,0, 0, 0,0, &si, &pi)){
        if(pi.hThr)  CloseHandle(pi.hThr);
        if(pi.hProc) CloseHandle(pi.hProc);
    }
}
static void launch_or_focus(void){
    HWND w = FindWindowW(0, g_vanTitle);
    if(w){ SetForegroundWindow(w); return; }            /* already open -> focus it */
    launch_sibling(g_vanExe);
}

static LRESULT WINAPI WndProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(g_taskbarCreated && m==g_taskbarCreated){         /* Explorer (re)started the taskbar */
        g_shown=0; g_addTries=0;                         /* force a fresh NIM_ADD on the next tick */
        L("TaskbarCreated -> will re-add icon\r\n");
        return 0;
    }
    if(m==WM_APP){                                       /* tray mouse callback */
        if(l==WM_LBUTTONDBLCLK) launch_or_focus();       /* double-click -> open window */
        else if(l==0x0405 /*NIN_BALLOONUSERCLICK*/) launch_or_focus();  /* click the balloon -> open list */
        else if(l==WM_RBUTTONUP){                         /* right-click -> menu */
            PVOID mnu = CreatePopupMenu(); POINTt pt; int cmd;
            if(mnu){
                AppendMenuW(mnu, 0, 1, g_mOpenTxt);
                AppendMenuW(mnu, 0, 2, g_mDbgTxt);
                GetCursorPos(&pt);
                SetForegroundWindow(h);                  /* so the menu closes on click-away */
                cmd = TrackPopupMenu(mnu, 0x0100 /*TPM_RETURNCMD*/, pt.x, pt.y, 0, h, 0);
                DestroyMenu(mnu);
                if(cmd==1)      launch_or_focus();
                else if(cmd==2) launch_sibling(g_dbgExe);   /* Collect debug log */
            }
        }
        return 0;
    }
    if(m==WM_TIMER){
        HICON ic; WCHAR tipbuf[128]; const WCHAR* tip; UINT flags; int changed; int tp;
        g_tick++;
        /* poll the adapter state every tick (so we catch the brief handshake window),
         * and mirror the kernel trace to disk - forced while the handshake is live. */
        changed=0;
        { int s=query_state(); if(s!=g_state){ g_state=s; changed=1; } }
        flush_wlset_log(g_state==ST_AUTH || changed);
        /* The icon is ALWAYS present (double-click opens the window). The artwork
         * and tooltip reflect where the link is - including, on real hardware, the
         * WPA handshake outcome, so "connects but no internet" is visible: */
        if(g_state==ST_CONN){                       /* authenticated -> animate the two-computers flash */
            int f; g_pi=(g_pi+1)%(int)sizeof(g_pattern); f=g_pattern[g_pi]; if(f>3) f=0;
            ic=g_frames[f];
            /* XP tooltip, exactly: "Wireless Network Connection (<SSID>)\nSpeed: N.N Mbps\n
               Signal Strength: <word>\nStatus: Connected" */
            tp=0; wapp(tipbuf,&tp,L"Wireless Network Connection",126);
            if(g_curSsidLen>0){ wapp(tipbuf,&tp,L" (",126); wapp_ascii(tipbuf,&tp,g_curSsid,g_curSsidLen,126); wapp(tipbuf,&tp,L")",126); }
            if(g_curSpeedMbps>0){ wapp(tipbuf,&tp,L"\r\nSpeed: ",126); wapp_num(tipbuf,&tp,g_curSpeedMbps,126);
                                  wapp(tipbuf,&tp,L".",126); wapp_num(tipbuf,&tp,g_curSpeedTenth,126); wapp(tipbuf,&tp,L" Mbps",126); }
            if(g_haveRssi){ wapp(tipbuf,&tp,L"\r\nSignal Strength: ",126); wapp(tipbuf,&tp,rssi_word(g_curRssi),126); }
            wapp(tipbuf,&tp,L"\r\nStatus: Connected",126);
            tipbuf[tp]=0; tip=tipbuf;
        } else if(g_state==ST_AUTH){                 /* handshake running -> front screen lit */
            ic=g_frames[1]; tip=L"Wireless Network Connection - Checking network key...";
        } else if(g_state==ST_FAIL){                 /* handshake failed -> monitor + red X */
            ic=g_frames[4]; tip=L"Wireless Network Connection - Wrong key or security type";
        } else {                                     /* ST_DISC / ST_NODEV -> monitor + red X */
            ic=g_frames[4]; tip=L"Wireless Network Connection - Not connected";
        }
        flags=NIF_ICON;
        if(!g_shown || changed) flags|=NIF_TIP;     /* refresh tooltip on add / state change only */
        if(!g_shown) flags|=NIF_MESSAGE;
        g_nid.uFlags=flags; g_nid.hIcon=ic; if(flags&NIF_TIP) setTip(tip);
        if(!g_shown){
            /* CRITICAL: at logon, Run-key apps can start before Explorer's tray is
             * ready, so NIM_ADD fails.  Only mark shown on SUCCESS and keep retrying
             * (and TaskbarCreated above re-arms us) - otherwise the icon never appears. */
            if(Shell_NotifyIconW(NIM_ADD,&g_nid)){
                g_shown=1; L("NIM_ADD ok after tries="); Lx((DWORD)g_addTries); L(" state="); Lx((DWORD)g_state); L("\r\n");
            } else {
                g_addTries++;
                if(g_addTries<=8){ L("NIM_ADD failed try="); Lx((DWORD)g_addTries); L("\r\n"); }
            }
        } else {
            Shell_NotifyIconW(NIM_MODIFY,&g_nid);
        }
        /* XP balloons. (a) the moment we connect -- "Wireless Network Connection is now
           connected / Connected to: <SSID> / Signal Strength: <word>" (matches XP: no speed). */
        if(changed && g_state==ST_CONN && g_shown){
            int p=0, r=0;
            wapp(g_nid.szInfo,&p,L"Connected to: ",250);
            if(g_curSsidLen>0) wapp_ascii(g_nid.szInfo,&p,g_curSsid,g_curSsidLen,230);
            else wapp(g_nid.szInfo,&p,L"the wireless network",230);
            if(g_haveRssi){ wapp(g_nid.szInfo,&p,L"\r\nSignal Strength: ",245); wapp(g_nid.szInfo,&p,rssi_word(g_curRssi),250); }
            g_nid.szInfo[p]=0;
            wapp(g_nid.szInfoTitle,&r,L"Wireless Network Connection is now connected",62); g_nid.szInfoTitle[r]=0;
            g_nid.dwInfoFlags=1 /*NIIF_INFO*/; g_nid.uTimeout=10000; g_nid.uFlags=NIF_INFO; g_nid.hIcon=ic;
            Shell_NotifyIconW(NIM_MODIFY,&g_nid);
            g_detectedShown=0;        /* re-arm the "detected" balloon for the next disconnect */
            L("balloon: connected to "); L(g_curSsidLen>0?g_curSsid:"(unknown)"); L("\r\n");
        }
        /* (b) not connected, networks in range -- once: "Wireless networks detected ...". */
        else if(g_shown && g_tick>20 && (g_state==ST_DISC||g_state==ST_NODEV)
                && g_netsInRange>0 && !g_detectedShown){
            int p=0, r=0;
            wapp(g_nid.szInfo,&p,L"One or more wireless networks are in range of this computer. To see the list and connect, click this message.",250);
            g_nid.szInfo[p]=0;
            wapp(g_nid.szInfoTitle,&r,L"Wireless networks detected",62); g_nid.szInfoTitle[r]=0;
            g_nid.dwInfoFlags=1; g_nid.uTimeout=10000; g_nid.uFlags=NIF_INFO; g_nid.hIcon=ic;
            Shell_NotifyIconW(NIM_MODIFY,&g_nid);
            g_detectedShown=1;
            L("balloon: networks detected n="); Lx((DWORD)g_netsInRange); L("\r\n");
        }
        return 0;
    }
    if(m==WM_DESTROY){ g_nid.uFlags=0; Shell_NotifyIconW(NIM_DELETE,&g_nid); PostQuitMessage(0); return 0; }
    return DefWindowProcW(h,m,w,l);
}

static const WCHAR g_trayClsName[] = {'W','2','K','W','i','f','i','T','r','a','y',0};
void __stdcall start(void){
    HINSTANCE hi=GetModuleHandleW(NULL);
    HMODULE hu=LoadLibraryW(L"USER32.DLL");
    pCIFRE Create=(pCIFRE)GetProcAddress(hu,"CreateIconFromResourceEx");
    WNDCLASSW wc; MSGm msg; HWND h; HWND prior; WORD rc;
    logopen();
    L("\r\n=== WiFiTray build=u32 (persistent profiles) ===\r\n");
    /* single instance: the installer launches us AND we auto-start at logon, so
     * bail out if a tray is already running rather than stack two icons. */
    prior = FindWindowW(g_trayClsName, 0);
    L("prior tray window="); Lx((DWORD)(ULONG)prior); L("\r\n");
    if(prior){ L("another instance already running -> exit\r\n"); ExitProcess(0); }
    L("CreateIconFromResourceEx="); Lx((DWORD)(ULONG)Create); L("\r\n");
    if(!Create){ L("icon API missing -> exit(2)\r\n"); ExitProcess(2); }
    g_frames[0]=Create(ico_48, ico_48_len, TRUE, 0x00030000, 16,16, 0);  /* connected idle    */
    g_frames[1]=Create(ico_46, ico_46_len, TRUE, 0x00030000, 16,16, 0);  /* RX: front screen  */
    g_frames[2]=Create(ico_47, ico_47_len, TRUE, 0x00030000, 16,16, 0);  /* TX: back screen   */
    g_frames[3]=Create(ico_45, ico_45_len, TRUE, 0x00030000, 16,16, 0);  /* both screens lit  */
    g_frames[4]=Create(ico_57, ico_57_len, TRUE, 0x00030000, 16,16, 0);  /* disconnected: monitor + red X */
    g_frames[5]=Create(ico_51, ico_51_len, TRUE, 0x00030000, 16,16, 0);  /* no adapter: big red X */
    g_nframes=4;   /* animate the connected set 0..3 */
    L("frames[0]="); Lx((DWORD)(ULONG)g_frames[0]); L(" [4]="); Lx((DWORD)(ULONG)g_frames[4]); L("\r\n");
    zero(&wc,sizeof wc);
    wc.lpfnWndProc=WndProc; wc.hInstance=hi; wc.lpszClassName=L"W2KWifiTray";
    rc=RegisterClassW(&wc);
    L("RegisterClassW atom="); Lx((DWORD)rc); L("\r\n");
    h=CreateWindowExW(0, L"W2KWifiTray", L"", 0, 0,0,0,0, (HWND)0, 0, hi, 0);
    L("CreateWindowExW hwnd="); Lx((DWORD)(ULONG)h); L("\r\n");
    /* ask Explorer to tell us when the taskbar is (re)created, so we can (re-)add the
     * icon - the usual reason a Run-key tray app shows no icon at logon. */
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    L("TaskbarCreated msg="); Lx((DWORD)g_taskbarCreated); L("\r\n");
    zero(&g_nid,sizeof g_nid);
    g_nid.cbSize=sizeof g_nid;             /* 152 = NOTIFYICONDATAW_V1_SIZE */
    g_nid.hWnd=h; g_nid.uID=1;
    g_nid.uCallbackMessage=WM_APP;
    /* the icon is added (with retry) / animated by the WM_TIMER state poll. */
    SetTimer(h,1,150,0);
    L("entering message loop\r\n");
    while(GetMessageW(&msg,0,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    ExitProcess(0);
}
