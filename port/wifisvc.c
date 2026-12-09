/* wifisvc.exe - WiFi Wizard wireless service for Windows 2000.
 *
 * One interactive service (SERVICE_WIN32_OWN_PROCESS | SERVICE_INTERACTIVE_PROCESS)
 * that does everything the old tray app did AND runs resident like XP's wzcsvc:
 *   - starts at BOOT (before anyone logs in),
 *   - keeps a fresh Wi-Fi scan warm in the background so the network list is READY
 *     the instant the user opens "Choose a wireless network" (no wait),
 *   - auto-reconnects to a saved network at boot using the passphrase saved to
 *     C:\van\profiles.dat (update 32), exactly like XP's preferred-network autoconnect,
 *   - shows the classic tray icon + XP-style balloons once the shell is up.
 *
 * Service name is "WiFiWizardSvc" -- deliberately NOT "wzcsvc", which Windows 2000
 * already has, so the two never collide.
 *
 * The scan + reconnect work runs on a background worker thread so the (sometimes
 * multi-second) card scan never freezes the icon on the UI thread. If the exe is
 * launched directly instead of by the Service Control Manager (handy for testing),
 * it detects that and runs the same worker as a normal process.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
#ifndef HEADLESS_SVC
#include "icons_data.h"   /* tray icons -- not needed by the headless service build */
#endif
#include "../driver/vwioctl.h"   /* \\.\VWIFI state ABI (shared with wzx) */

typedef UINT WPARAM; typedef LONG LPARAM; typedef LONG LRESULT;
typedef LRESULT (WINAPI *WNDPROC)(HWND,UINT,WPARAM,LPARAM);

/* ---- kernel32 / user32 / advapi32 imports (wlbase.h already has the basics) ---- */
APIimp VOID    WINAPI ExitProcess(UINT);
APIimp BOOL    WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp BOOL    WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp HANDLE  WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL    WINAPI DeleteFileW(LPCWSTR);
APIimp HANDLE  WINAPI CreateThread(PVOID,DWORD,PVOID,PVOID,DWORD,LPDWORD);
APIimp LONG    WINAPI RegOpenKeyExA(HKEY,LPCSTR,DWORD,DWORD,PHKEY);
APIimp LONG    WINAPI RegEnumKeyExA(HKEY,DWORD,LPSTR,LPDWORD,LPDWORD,LPSTR,LPDWORD,PVOID);
/* RegCloseKey and the Reg*W / SERVICE_STATUS declarations come from wlbase.h */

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
APIimp BOOL    WINAPI PostMessageW(HWND,UINT,WPARAM,LPARAM);
APIimp UINT    WINAPI SetTimer(HWND,UINT,UINT,PVOID);
APIimp VOID    WINAPI PostQuitMessage(int);
APIimp HWND    WINAPI FindWindowW(const WCHAR*, const WCHAR*);
APIimp BOOL    WINAPI SetForegroundWindow(HWND);
APIimp DWORD   WINAPI GetModuleFileNameW(HMODULE, WCHAR*, DWORD);
APIimp BOOL    WINAPI CreateProcessW(const WCHAR*, WCHAR*, PVOID, PVOID, BOOL, DWORD, PVOID, const WCHAR*, PVOID, PVOID);
APIimp PVOID   WINAPI CreatePopupMenu(void);
APIimp BOOL    WINAPI AppendMenuW(PVOID,UINT,UINT,const WCHAR*);
APIimp BOOL    WINAPI TrackPopupMenu(PVOID,UINT,int,int,int,HWND,const void*);
APIimp BOOL    WINAPI GetCursorPos(PVOID);
APIimp BOOL    WINAPI DestroyMenu(PVOID);
APIimp UINT    WINAPI RegisterWindowMessageW(const WCHAR*);

/* Shell v5 (Windows 2000) NOTIFYICONDATAW V2 (936 bytes) with balloon fields. */
typedef struct { DWORD cbSize; HWND hWnd; UINT uID; UINT uFlags; UINT uCallbackMessage;
                 HICON hIcon; WCHAR szTip[128];
                 DWORD dwState; DWORD dwStateMask;
                 WCHAR szInfo[256]; UINT uTimeout;
                 WCHAR szInfoTitle[64]; DWORD dwInfoFlags; } NOTIFYICONDATAW;
APIimp BOOL WINAPI Shell_NotifyIconW(DWORD, NOTIFYICONDATAW*);

/* ---- Service Control Manager (service side; SERVICE_STATUS is from wlbase.h) ---- */
typedef VOID (WINAPI *LPHANDLER_FUNCTION)(DWORD);
typedef VOID (WINAPI *LPSERVICE_MAIN_FUNCTIONA)(DWORD, char**);
typedef struct { char* lpServiceName; LPSERVICE_MAIN_FUNCTIONA lpServiceProc; } SERVICE_TABLE_ENTRYA;
APIimp BOOL  WINAPI StartServiceCtrlDispatcherA(const SERVICE_TABLE_ENTRYA*);
APIimp HANDLE WINAPI RegisterServiceCtrlHandlerA(const char*, LPHANDLER_FUNCTION);
APIimp BOOL  WINAPI SetServiceStatus(HANDLE, LPSERVICE_STATUS);

/* Top-level fault logging. If a wireless OID query ever faults on an unfamiliar
 * card, we want the fault address in C:\van\wifisvc.log (and no Dr Watson hang)
 * rather than a silent process death that the SCM reports as a vague 1053. */
typedef struct { DWORD ExceptionCode; DWORD ExceptionFlags; PVOID ExceptionRecord;
                 PVOID ExceptionAddress; DWORD NumberParameters; DWORD ExceptionInformation[15]; } EXREC;
typedef struct { EXREC* ExceptionRecord; PVOID ContextRecord; } EXPTRS;
APIimp PVOID WINAPI SetUnhandledExceptionFilter(PVOID);

#define SERVICE_WIN32_OWN_PROCESS   0x00000010u
#define SERVICE_INTERACTIVE_PROCESS 0x00000100u
#define SERVICE_STOPPED        1u
#define SERVICE_START_PENDING  2u
#define SERVICE_STOP_PENDING   3u
/* SERVICE_RUNNING (0x4) comes from wlbase.h */
#define SERVICE_CONTROL_STOP     1u
#define SERVICE_CONTROL_SHUTDOWN 5u
#define SERVICE_ACCEPT_STOP      1u
#define SERVICE_ACCEPT_SHUTDOWN  4u
#define ERROR_FAILED_SERVICE_CONTROLLER_CONNECT 1063u

#define WM_DESTROY 2
#define WM_CLOSE   0x0010
#define WM_TIMER   0x113
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONUP     0x0205
#define WM_APP     0x8000
#define NIM_ADD    0
#define NIM_MODIFY 1
#define NIM_DELETE 2
#define NIF_MESSAGE 1
#define NIF_ICON    2
#define NIF_TIP     4
#define NIF_INFO    0x10

static void zero(void* p,int n){ BYTE* b=(BYTE*)p; int i; for(i=0;i<n;i++) b[i]=0; }
static int  slen(const char* s){ int n=0; while(s[n]) n++; return n; }

/* ---- logging (<DataDir>\wifisvc.log) ---- */
static HANDLE g_log;
static void L(const char* s){ DWORD w; if(g_log && g_log!=(HANDLE)-1) WriteFile(g_log,s,(DWORD)slen(s),&w,0); }
static void Lx(DWORD v){ char b[11]; int i; b[0]='0'; b[1]='x'; for(i=9;i>=2;i--){ b[i]="0123456789abcdef"[v&0xF]; v>>=4; } b[10]=0; L(b); }
static void logopen(void){ WCHAR lp[MAX_PATH+40]; wf_make_data_path(lp,MAX_PATH+40,L"wifisvc.log"); g_log=CreateFileW(lp,4,3,0,4,0x80000000u,0); }
/* last-resort fault logger: records where a crash happened, then terminates
 * quietly (return 1 = EXCEPTION_EXECUTE_HANDLER) so the box doesn't hang on a
 * Dr Watson dialog. The service start no longer depends on any of this running. */
static LONG WINAPI topfilter(EXPTRS* p){
    L("\r\n!!! wifisvc FAULT code=");
    if(p && p->ExceptionRecord){ Lx(p->ExceptionRecord->ExceptionCode);
        L(" at="); Lx((DWORD)(ULONG)p->ExceptionRecord->ExceptionAddress); }
    L(" (service was already RUNNING; worker thread hit the radio)\r\n");
    return 1;
}
/* the connect code below was lifted verbatim from the (working) wzx shim; keep its
 * dlog/dhex/dhexb calls working by routing them to our logger. */
static void dlog(const char* s){ L(s); }
static void dhex(DWORD v){ Lx(v); }
static void dhexb(const unsigned char* p,int n){ int i; for(i=0;i<n;i++){ char b[3]; b[0]="0123456789abcdef"[(p[i]>>4)&0xF]; b[1]="0123456789abcdef"[p[i]&0xF]; b[2]=0; L(b); } }

/* ============================================================================
 *  SCAN + CONNECT PIPELINE  (copied verbatim from the proven wzx.c shim, so the
 *  service drives the card EXACTLY the way the GUI path does)
 * ==========================================================================*/
#define IOCTL_NDIS_QUERY_GLOBAL_STATS 0x00170002u
#define NDISOID_PHYSICAL_MEDIUM 0x00010202u
#define NDISOID_80211_SSID      0x0D010102u
#define NDISOID_GEN_MEDIACONN   0x00010114u   /* OID_GEN_MEDIA_CONNECT_STATUS: 0=connected */
#define NDISOID_80211_BSSIDLIST 0x0D010217u
#define HKEY_LM ((HKEY)0x80000002)
#define KEY_RD  0x20019u
static BYTE g_scanbuf[16384];
static struct { char ssid[33]; ULONG enc; LONG rssi; ULONG auth; UCHAR bssid[6]; ULONG channel; }
    g_nets[VWIFI_IOCTL_MAXNET];
static int g_nnets=0, g_connected=0, g_connIdx=-1;
static int g_forceScan=0;
static int g_mediaUp=0;   /* card reports MEDIA_CONNECT (may be mid-4-way-handshake, SSID not set yet) */

static void classify_security(BYTE* ie, DWORD ielen, ULONG* penc, ULONG* pauth){
    ULONG caps; DWORD p; int wpa2=0, wpa=0, psk2=0, pskw=0;
    if(ielen < 12){ *penc = 1; *pauth = 0; return; }
    caps = (ULONG)ie[10] | ((ULONG)ie[11] << 8);
    p = 12;
    while(p + 2 <= ielen){
        BYTE id = ie[p], ln = ie[p+1]; DWORD d = p + 2;
        if(d + ln > ielen) break;
        if(id == 48 && ln >= 2){
            wpa2 = 1;
            { DWORD q = d + 2 + 4;
              if(q + 2 <= d + ln){ int pc = ie[q] | (ie[q+1] << 8); q += 2 + 4*(DWORD)pc;
                if(q + 2 <= d + ln){ int ac = ie[q] | (ie[q+1] << 8); int a; q += 2;
                  for(a=0; a<ac && q+4 <= d+ln; a++, q+=4)
                    if(ie[q]==0x00 && ie[q+1]==0x0f && ie[q+2]==0xac && ie[q+3]==0x02) psk2=1; } } }
        } else if(id == 221 && ln >= 4 &&
                  ie[d]==0x00 && ie[d+1]==0x50 && ie[d+2]==0xf2 && ie[d+3]==0x01){
            wpa = 1;
            { DWORD q = d + 4 + 2 + 4;
              if(q + 2 <= d + ln){ int pc = ie[q] | (ie[q+1] << 8); q += 2 + 4*(DWORD)pc;
                if(q + 2 <= d + ln){ int ac = ie[q] | (ie[q+1] << 8); int a; q += 2;
                  for(a=0; a<ac && q+4 <= d+ln; a++, q+=4)
                    if(ie[q]==0x00 && ie[q+1]==0x50 && ie[q+2]==0xf2 && ie[q+3]==0x02) pskw=1; } } }
        }
        p = d + ln;
    }
    if(wpa2){ *penc = 6; *pauth = psk2 ? 7 : 6; }
    else if(wpa){ *penc = 4; *pauth = pskw ? 4 : 3; }
    else if(caps & 0x10){ *penc = 0; *pauth = 1; }
    else { *penc = 1; *pauth = 0; }
}
static void parse_bssid_list(BYTE* b, DWORD len){
    DWORD n, i, off;
    if(len < 4) return;
    n = *(DWORD*)b; if(n > VWIFI_IOCTL_MAXNET) n = VWIFI_IOCTL_MAXNET;
    off = 4;
    for(i=0; i<n && off+104 <= len; i++){
        BYTE* e = b+off;
        DWORD elen = *(DWORD*)(e+0);
        DWORD sl   = *(DWORD*)(e+12);
        DWORD priv = *(DWORD*)(e+48);
        LONG  rssi = *(LONG*)(e+52);
        DWORD iel  = 0; BYTE* ie = 0;
        int k; if(sl>32) sl=32;
        for(k=0;k<(int)sl;k++) g_nets[i].ssid[k] = (char)e[16+k];
        g_nets[i].ssid[sl] = 0;
        for(k=0;k<6;k++) g_nets[i].bssid[k] = e[4+k];
        g_nets[i].rssi    = rssi;
        g_nets[i].channel = *(DWORD*)(e+72);
        if(off+116 <= len && elen >= 116){
            iel = *(DWORD*)(e+112);
            if(iel >= 12 && 116+iel <= elen && off+116+iel <= len) ie = e+116;
        }
        if(ie) classify_security(ie, iel, &g_nets[i].enc, &g_nets[i].auth);
        else { g_nets[i].enc = priv ? 0 : 1; g_nets[i].auth = priv ? 1 : 0; }
        if(elen>=104 && elen<8192) off += elen; else off += 104;
    }
    g_nnets = (int)i;   /* count actually parsed, not the claimed NumberOfItems */
}

/* --- WLSET helper interface + WPA key derivation --- */
#define WL_IOCTL_SET   0x80102400u
#define WL_IOCTL_BIND  0x80102408u
#define WL_IOCTL_WPASTART 0x8010240Cu
#define WL_OID_INFRA   0x0D010108u
#define WL_OID_AUTH    0x0D010118u
#define WL_OID_ENC     0x0D01011Bu
#define WL_OID_ADDWEP  0x0D010113u
#define WL_OID_SSIDSET 0x0D010102u
#define WL_OID_BSSIDSET 0x0D010101u   /* OID_802_11_BSSID (associate by AP MAC) */
#define WL_OID_RELOADDEF 0x0D010109u  /* OID_802_11_RELOAD_DEFAULTS (reset card config) */
#define WL_OID_DISASSOC 0x0D010114u
#define WL_OID_BSSID_SCAN 0x0D01011Au

typedef struct { unsigned int h[5], lenLo; unsigned char buf[64]; unsigned int idx; } SHA1C;
static unsigned int ROL(unsigned int v,int n){ return (v<<n)|(v>>(32-n)); }
static void sha1_block(SHA1C* s,const unsigned char* p){
    unsigned int w[80],a,b,c,d,e,i,f,k,t;
    for(i=0;i<16;i++) w[i]=((unsigned int)p[i*4]<<24)|((unsigned int)p[i*4+1]<<16)|((unsigned int)p[i*4+2]<<8)|p[i*4+3];
    for(i=16;i<80;i++) w[i]=ROL(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];
    for(i=0;i<80;i++){
        if(i<20){f=(b&c)|((~b)&d);k=0x5A827999u;}
        else if(i<40){f=b^c^d;k=0x6ED9EBA1u;}
        else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8F1BBCDCu;}
        else{f=b^c^d;k=0xCA62C1D6u;}
        t=ROL(a,5)+f+e+k+w[i]; e=d;d=c;c=ROL(b,30);b=a;a=t;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;
}
static void sha1_init(SHA1C* s){ s->h[0]=0x67452301u;s->h[1]=0xEFCDAB89u;s->h[2]=0x98BADCFEu;s->h[3]=0x10325476u;s->h[4]=0xC3D2E1F0u;s->lenLo=0;s->idx=0; }
static void sha1_update(SHA1C* s,const unsigned char* p,unsigned int n){
    unsigned int i; for(i=0;i<n;i++){ s->buf[s->idx++]=p[i]; s->lenLo++; if(s->idx==64){ sha1_block(s,s->buf); s->idx=0; } } }
static void sha1_final(SHA1C* s,unsigned char* out){
    unsigned int bits=s->lenLo*8; unsigned char pad=0x80,z=0,lb[8]; int i;
    sha1_update(s,&pad,1);
    while(s->idx!=56) sha1_update(s,&z,1);
    lb[0]=lb[1]=lb[2]=lb[3]=0;
    lb[4]=(unsigned char)(bits>>24);lb[5]=(unsigned char)(bits>>16);lb[6]=(unsigned char)(bits>>8);lb[7]=(unsigned char)bits;
    sha1_update(s,lb,8);
    for(i=0;i<5;i++){ out[i*4]=(unsigned char)(s->h[i]>>24);out[i*4+1]=(unsigned char)(s->h[i]>>16);out[i*4+2]=(unsigned char)(s->h[i]>>8);out[i*4+3]=(unsigned char)s->h[i]; }
}
static void hmac_sha1(const unsigned char* key,int kl,const unsigned char* msg,int ml,unsigned char* out){
    unsigned char k[64],ip[64],op[64],ih[20]; int i; SHA1C s;
    for(i=0;i<64;i++) k[i]=0;
    if(kl>64){ sha1_init(&s); sha1_update(&s,key,(unsigned)kl); sha1_final(&s,k); } else { for(i=0;i<kl;i++) k[i]=key[i]; }
    for(i=0;i<64;i++){ ip[i]=(unsigned char)(k[i]^0x36); op[i]=(unsigned char)(k[i]^0x5c); }
    sha1_init(&s); sha1_update(&s,ip,64); sha1_update(&s,msg,(unsigned)ml); sha1_final(&s,ih);
    sha1_init(&s); sha1_update(&s,op,64); sha1_update(&s,ih,20); sha1_final(&s,out);
}
static void pbkdf2_sha1(const unsigned char* pw,int pl,const unsigned char* salt,int sl,int iter,unsigned char* out,int dkLen){
    int blk=1,done=0,i,j,n; unsigned char U[20],T[20],sb[68];
    while(done<dkLen){
        for(i=0;i<sl&&i<64;i++) sb[i]=salt[i];
        sb[sl]=(unsigned char)(blk>>24);sb[sl+1]=(unsigned char)(blk>>16);sb[sl+2]=(unsigned char)(blk>>8);sb[sl+3]=(unsigned char)blk;
        hmac_sha1(pw,pl,sb,sl+4,U);
        for(i=0;i<20;i++) T[i]=U[i];
        for(j=1;j<iter;j++){ hmac_sha1(pw,pl,U,20,U); for(i=0;i<20;i++) T[i]=(unsigned char)(T[i]^U[i]); }
        n=dkLen-done; if(n>20) n=20;
        for(i=0;i<n;i++) out[done+i]=T[i];
        done+=n; blk++;
    }
}
static HANDLE wl_open(void){ return CreateFileA("\\\\.\\WLSET",0xC0000000u,3,0,3,0,0); }
static int wl_set(HANDLE h,DWORD oid,const void* pl,DWORD pn){
    unsigned char b[320]; DWORD br=0,i; if(pn>(DWORD)sizeof(b)-8) pn=(DWORD)sizeof(b)-8;
    *(DWORD*)b=oid; *(DWORD*)(b+4)=pn; for(i=0;i<pn;i++) b[8+i]=((const unsigned char*)pl)[i];
    return DeviceIoControl(h,WL_IOCTL_SET,b,8+pn,b,sizeof(b),&br,0);
}
static int wl_bind(HANDLE h){
    HKEY k; char name[300]; DWORD idx,nl,br,st; int i,j;
    if(RegOpenKeyExA((HKEY)0x80000002,"SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",0,0x20019,&k)!=0) return 0;
    for(idx=0;;idx++){
        unsigned char b[320]; unsigned short* w; const char* pfx="\\Device\\";
        char dev[320]; HANDLE a; DWORD oid,pm; int wl;
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        a=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(a==(HANDLE)-1) continue;
        oid=0x00010202u; pm=0; br=0;
        wl=(DeviceIoControl(a,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1);
        CloseHandle(a);
        if(!wl) continue;
        for(i=0;i<320;i++) b[i]=0;
        w=(unsigned short*)(b+8); j=0;
        for(i=0;pfx[i];i++) w[j++]=(unsigned short)pfx[i];
        for(i=0;name[i];i++) w[j++]=(unsigned short)name[i];
        w[j]=0; *(DWORD*)(b+4)=(DWORD)(j*2);
        if(DeviceIoControl(h,WL_IOCTL_BIND,b,8+(DWORD)(j*2+2),b,sizeof(b),&br,0)){
            st=*(DWORD*)(b+4); if(st==0){ RegCloseKey(k); return 1; }
        }
    }
    RegCloseKey(k); return 0;
}
static void wlset_trigger_scan(void){
    HANDLE h = wl_open();
    DWORD dummy = 0;
    if(h == (HANDLE)-1){ dlog("\r\nscan-trigger: no wlset helper"); return; }
    if(!wl_bind(h)){ dlog("\r\nscan-trigger: wlset not bound -> cannot scan"); CloseHandle(h); return; }
    wl_set(h, WL_OID_BSSID_SCAN, &dummy, 4);
    wl_set(h, WL_OID_BSSID_SCAN, &dummy, 0);
    dlog("\r\nscan-trigger: BSSID_LIST_SCAN issued via wlset");
    CloseHandle(h);
}
/* returns 1 if a wireless adapter was found + scanned */
static int ndis_scan(void){
    HKEY k; char name[300]; DWORD idx, nl; int found=0;
    if(RegOpenKeyExA(HKEY_LM,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0, KEY_RD, &k) != 0) return 0;
    for(idx=0;;idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid,br,pm;
        nl=sizeof(name);
        if(RegEnumKeyExA(k, idx, name, &nl, 0,0,0,0) != 0) break;
        if(name[0] != '{') continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev, 0xC0000000u, 3, 0, 3, 0, 0);
        if(h==(HANDLE)-1) continue;
        oid=NDISOID_PHYSICAL_MEDIUM; pm=0; br=0;
        if(!DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,&pm,4,&br,0) || pm!=1){ CloseHandle(h); continue; }
        found=1;
        dlog("\r\nndis_scan: wireless adapter "); dlog(name);
        { BYTE ab[40]; DWORD ar=0, aoid=NDISOID_80211_SSID; int assoc_now=0;
          if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&aoid,4,ab,sizeof(ab),&ar,0)){
              DWORD cur=*(DWORD*)ab; if(cur>0 && cur<=32) assoc_now=1; }
          /* CRITICAL: also treat MEDIA_CONNECT as "busy, don't touch". During the WPA
           * 4-way handshake the card is media-connected but OID_802_11_SSID is still
           * empty -- if we go only by SSID we think the card is idle, fire a background
           * scan (which pulls the radio off the AP's channel), and the half-finished
           * handshake dies (the "connects then drops" trace). Querying media-connect
           * keeps us off the radio until the handshake finishes and the SSID appears. */
          { DWORD moid=NDISOID_GEN_MEDIACONN, ms=1, mr=0;
            if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&moid,4,&ms,4,&mr,0) && ms==0){ assoc_now=1; g_mediaUp=1; } }
          { static DWORD s_lastScan = 0; DWORD now = GetTickCount();
            if(!assoc_now && (g_forceScan || s_lastScan == 0 || (now - s_lastScan) > 5000)){
                wlset_trigger_scan();
                s_lastScan = GetTickCount();
                Sleep(2500);
            }
            g_forceScan = 0;
            if(assoc_now) dlog(g_mediaUp ? " [media up -> keep link, no scan]" : " [associated -> keep link, no scan]");
          } }
        oid=NDISOID_80211_BSSIDLIST; br=0;
        if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,g_scanbuf,sizeof(g_scanbuf),&br,0)){
            parse_bssid_list(g_scanbuf, br);
            dlog(" nets="); dhex((DWORD)g_nnets);   /* background scan result: list is ready */
        }
        else { dlog(" BSSIDLIST fail err="); dhex(GetLastError()); }
        { BYTE sb[40]; DWORD sr=0; oid=NDISOID_80211_SSID;
          if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,sb,sizeof(sb),&sr,0)){
             DWORD sl=*(DWORD*)sb; if(sl>0 && sl<=32){ int jj;
                for(jj=0;jj<g_nnets;jj++){ int n2=slen(g_nets[jj].ssid);
                    if(n2==(int)sl){ int eq=1,kk; for(kk=0;kk<n2;kk++) if((BYTE)g_nets[jj].ssid[kk]!=sb[4+kk]){eq=0;break;}
                        if(eq){ g_connected=1; g_connIdx=jj; break; } } } } } }
        CloseHandle(h);
        break;
    }
    RegCloseKey(k);
    return found;
}

/* ============================================================================
 *  SAVED PROFILES  (read side of update 32's C:\van\profiles.dat)
 * ==========================================================================*/
static struct { char ssid[33]; DWORD klen; unsigned char key[64]; } g_keys[8];
static int g_nkeys;
static unsigned char pobf(unsigned char b, int j){ return (unsigned char)(b ^ (0xA5 + j*0x1B)); }
static DWORD lookup_key(const unsigned char* ssid, int sl, unsigned char* out){
    int i,j; for(i=0;i<g_nkeys;i++){ int m=(sl>0&&sl<=32); for(j=0;j<sl&&m;j++) if(g_keys[i].ssid[j]!=(char)ssid[j]) m=0;
        if(m && g_keys[i].ssid[sl]==0){ for(j=0;j<(int)g_keys[i].klen;j++) out[j]=g_keys[i].key[j]; return g_keys[i].klen; } }
    return 0;
}
static void pstore_load(void){
    WCHAR ppath[MAX_PATH+40];
    HANDLE f; DWORD r=0; unsigned char buf[810]; int n,i,j,p=0;
    g_nkeys=0;
    wf_make_data_path(ppath, MAX_PATH+40, L"profiles.dat");
    f=CreateFileW(ppath, 0x80000000u, 1, 0, 3, 0, 0);
    if(f==(HANDLE)-1) return;
    if(!ReadFile(f, buf, sizeof(buf), &r, 0)){ CloseHandle(f); return; }
    CloseHandle(f);
    if(r<1) return;
    n=buf[p++]; if(n<0||n>8) return;
    for(i=0;i<n;i++){
        if((DWORD)(p+33+1+64) > r) break;
        for(j=0;j<33;j++) g_keys[i].ssid[j]=(char)buf[p++];
        g_keys[i].ssid[32]=0;
        { DWORD kl=buf[p++]; if(kl>64) kl=64; g_keys[i].klen=kl; }
        for(j=0;j<64;j++) g_keys[i].key[j]=pobf(buf[p++], j);
        g_nkeys=i+1;
    }
}

/* ============================================================================
 *  AUTO-RECONNECT  (XP-style: join a saved network that is in range)
 * ==========================================================================*/
/* connect to g_nets[ni] with the given passphrase, via the wlset helper, exactly
 * like wzx's wlset_connect_cfg (minus the GUI config plumbing). */
static int svc_connect_net(int ni, const unsigned char* key, DWORD klen){
    HANDLE h=wl_open(); DWORD v; int sl,i; DWORD authMode,encv;
    if(h==(HANDLE)-1) return 0;
    if(!wl_bind(h)){ CloseHandle(h); dlog("\r\nsvc_connect: wlset not bound"); return 0; }
    sl=slen(g_nets[ni].ssid); if(sl>32) sl=32;
    authMode=g_nets[ni].auth; encv=g_nets[ni].enc;
    { DWORD dz=0; wl_set(h,WL_OID_DISASSOC,&dz,4); Sleep(150); }  /* OID takes a 4-byte arg; len 0 drew BUFFER_TOO_SHORT on the Dell 1702 */
    v=1;        wl_set(h,WL_OID_INFRA,&v,4);
    v=authMode; wl_set(h,WL_OID_AUTH,&v,4);
    v=encv;     wl_set(h,WL_OID_ENC,&v,4);
    if(klen>0 && klen<=63){
        if(authMode>=3){
            unsigned char pmk[32],wb[64],bssid[6]; DWORD br2=0,j;
            for(i=0;i<6;i++) bssid[i]=(unsigned char)g_nets[ni].bssid[i];
            if(klen==32){ for(i=0;i<32;i++) pmk[i]=key[i]; }
            else pbkdf2_sha1(key,(int)klen,(const unsigned char*)g_nets[ni].ssid,sl,4096,pmk,32);
            for(j=0;j<sizeof(wb);j++) wb[j]=0;
            *(DWORD*)wb=0; *(DWORD*)(wb+4)=38;
            for(i=0;i<32;i++) wb[8+i]=pmk[i];
            for(i=0;i<6;i++)  wb[8+32+i]=bssid[i];
            DeviceIoControl(h,WL_IOCTL_WPASTART,wb,8+38,wb,sizeof(wb),&br2,0);
            dlog("\r\nsvc_connect: WPA supplicant armed bssid="); dhexb(bssid,6);
        } else {
            unsigned char wep[48]; DWORD kl=klen; if(kl>32)kl=32;
            for(i=0;i<48;i++) wep[i]=0;
            *(DWORD*)(wep)=16+kl; *(DWORD*)(wep+4)=0x80000000u; *(DWORD*)(wep+8)=kl;
            for(i=0;i<(int)kl;i++) wep[16+i]=key[i];
            wl_set(h,WL_OID_ADDWEP,wep,16+kl);
        }
    }
    { unsigned char sb[40]; for(i=0;i<40;i++) sb[i]=0; *(DWORD*)sb=(DWORD)sl;
      for(i=0;i<sl;i++) sb[4+i]=(unsigned char)g_nets[ni].ssid[i];
      /* Send the FULL 36-byte NDIS_802_11_SSID (4-byte SsidLength + 32-byte Ssid[32]),
       * exactly as XP's WZC does. The Dell Wireless 1702 is STRICT about buffer size:
       * it rejected our old truncated (4+len) buffer with NDIS_STATUS_BUFFER_TOO_SHORT
       * (0xC0010016 -- literally "buffer too short"), so SSID-set failed, we fell back
       * to BSSID-set, the card associated WITHOUT a proper WPA context, and the 4-way
       * handshake could never complete. The lenient Ralink accepted either size. Try
       * the full 36-byte form first, then the short form, then BSSID as a last resort. */
      if(!wl_set(h,WL_OID_SSIDSET,sb,36) && !wl_set(h,WL_OID_SSIDSET,sb,4+sl)){
          unsigned char bm[6]; int q;
          dlog("\r\n  svc SSID-set REJECTED -> trying BSSID-set");
          for(q=0;q<6;q++) bm[q]=(unsigned char)g_nets[ni].bssid[q];
          if(wl_set(h,WL_OID_BSSIDSET,bm,6)) dlog(" ...BSSID-set OK"); else dlog(" ...BSSID-set rejected");
          { DWORD z=0; wl_set(h,WL_OID_RELOADDEF,&z,4); }
          if(wl_set(h,WL_OID_SSIDSET,sb,36)) dlog(" ...SSID-set after reset OK");
      } else dlog("\r\n  svc SSID-set OK (36-byte NDIS_802_11_SSID)"); }
    CloseHandle(h);
    dlog("\r\nsvc_connect ssid="); dlog(g_nets[ni].ssid); dlog(" auth="); dhex(authMode); dlog(" enc="); dhex(encv);
    return 1;
}
/* A manual "Disconnect" from the GUI drops <DataDir>\noauto.dat so we don't immediately
 * re-join behind the user's back. It is cleared on a manual connect and at service
 * start, so a fresh boot always auto-connects (just like XP's preferred networks). */
static int noauto_suppressed(void){
    WCHAR np[MAX_PATH+40]; HANDLE f;
    wf_make_data_path(np, MAX_PATH+40, L"noauto.dat");
    f=CreateFileW(np,0x80000000u,3,0,3,0,0);
    if(f==(HANDLE)-1) return 0;
    CloseHandle(f); return 1;
}
/* Advanced settings, written by wzx.dll's "Change advanced settings" dialog:
 * <DataDir>\advanced.dat = 'A', netType(0 any/1 infra/2 adhoc), autoNonPref(0/1). */
static int g_advNetType=0, g_advNonPref=0;
static void adv_load(void){
    WCHAR ap[MAX_PATH+40]; HANDLE f;
    wf_make_data_path(ap, MAX_PATH+40, L"advanced.dat");
    f=CreateFileW(ap,0x80000000u,3,0,3,0,0);
    g_advNetType=0; g_advNonPref=0;
    if(f!=(HANDLE)-1){ unsigned char b[4]={0,0,0,0}; DWORD br=0;
        if(ReadFile(f,b,4,&br,0) && br>=3 && b[0]=='A'){ g_advNetType=b[1]; g_advNonPref=b[2]?1:0; }
        CloseHandle(f); }
}
/* locate a scanned network by SSID -> index in g_nets[], else -1 */
static int svc_find_net(const char* ssid, int sl){
    int i,k; for(i=0;i<g_nnets;i++){ int n=slen(g_nets[i].ssid); if(n!=sl) continue;
        { int eq=1; for(k=0;k<sl;k++) if(g_nets[i].ssid[k]!=ssid[k]){eq=0;break;} if(eq) return i; } }
    return -1;
}
static char g_lastTrySsid[33]; static DWORD g_lastTryTick=0;
static int same_as_lasttry(const char* ssid,int sl){
    int same=(slen(g_lastTrySsid)==sl),q; for(q=0;q<sl&&same;q++) if(g_lastTrySsid[q]!=ssid[q]) same=0;
    /* 45 s, not 20: each connect DISASSOCiates then re-arms the WPA supplicant, so
     * retrying too fast tears down a 4-way handshake before it can finish and the card
     * never settles (the "connects then drops in a loop" trace). Give it room. */
    return (same && g_lastTryTick && (GetTickCount()-g_lastTryTick)<45000);
}
static void mark_lasttry(const char* ssid,int sl){ int q; for(q=0;q<=sl;q++) g_lastTrySsid[q]=ssid[q]; g_lastTryTick=GetTickCount(); }
static void try_autoreconnect(void){
    int ki,i; unsigned char key[64];
    if(noauto_suppressed()) return;
    pstore_load();                 /* re-read: picks up reorder/remove from the preferred dialog */
    adv_load();
    /* "Computer-to-computer (ad hoc) networks only": we only surface infrastructure
     * networks, so there is nothing to auto-join under that policy. */
    if(g_advNetType==2) return;
    /* 1) Preferred networks, in SAVED ORDER -- the first one that is in range wins.
     *    This is what the "Change the order of preferred networks" dialog controls. */
    for(ki=0; ki<g_nkeys; ki++){
        int sl=slen(g_keys[ki].ssid);
        int ni=svc_find_net(g_keys[ki].ssid, sl);
        DWORD kl;
        if(ni<0) continue;                        /* this preferred network isn't in range */
        if(same_as_lasttry(g_keys[ki].ssid, sl)) return;   /* throttle */
        kl=lookup_key((const unsigned char*)g_keys[ki].ssid, sl, key);
        dlog("\r\nauto-reconnect(preferred #"); dhex((DWORD)ki); dlog("): "); dlog(g_keys[ki].ssid);
        svc_connect_net(ni, key, kl);
        mark_lasttry(g_keys[ki].ssid, sl);
        return;
    }
    /* 2) "Automatically connect to non-preferred networks": only if the user enabled
     *    it, and only to an OPEN network (auth==0) -- a secured one needs a saved key. */
    if(g_advNonPref){
        for(i=0;i<g_nnets;i++){
            int sl;
            if(g_nets[i].auth!=0) continue;
            sl=slen(g_nets[i].ssid);
            if(same_as_lasttry(g_nets[i].ssid, sl)) return;
            dlog("\r\nauto-reconnect(non-preferred open): "); dlog(g_nets[i].ssid);
            svc_connect_net(i, 0, 0);
            mark_lasttry(g_nets[i].ssid, sl);
            return;
        }
    }
}

/* ============================================================================
 *  TRAY ICON + BALLOONS + STATE  (as the old WiFiTray, now inside the service)
 *
 *  HEADLESS_SVC build excludes this whole block: the service that the SCM
 *  auto-starts at boot must NOT drag in user32/shell32 (loading shell32 that
 *  early in boot, in session 0, can fail before our code even runs -- the exact
 *  "no log + 1053 after reboot" symptom). XP's wzcsvc is likewise headless; the
 *  tray lives in a separate logon-session process (built from this same source
 *  without HEADLESS_SVC).
 * ==========================================================================*/
#ifndef HEADLESS_SVC
typedef HICON (WINAPI *pCIFRE)(const BYTE*, DWORD, BOOL, DWORD, int, int, UINT);
#define ST_NODEV 0
#define ST_DISC  1
#define ST_CONN  2
#define ST_AUTH  3
#define ST_FAIL  4
#define WLSET_WPA_STATUS 0x80102410u
#define WLSET_GETLOG     0x80102418u
static HICON g_frames[6]; static int g_nframes;
static NOTIFYICONDATAW g_nid;
static DWORD g_lastLogLen = 0xFFFFFFFFu;
static void flush_wlset_log(int force){
    HANDLE h, f; DWORD br=0; static BYTE kb[16384];
    h=CreateFileA("\\\\.\\WLSET", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h==(HANDLE)-1) return;
    if(DeviceIoControl(h, WLSET_GETLOG, 0,0, kb, sizeof(kb), &br, 0) && br>0 && (force || br!=g_lastLogLen)){
        WCHAR lp[MAX_PATH+40];
        wf_make_data_path(lp, MAX_PATH+40, L"wlset-live.log");
        f=CreateFileW(lp, 0x40000000u, 3, 0, 2, 0x80000000u, 0);
        if(f!=(HANDLE)-1){ DWORD w; WriteFile(f, kb, br, &w, 0); CloseHandle(f); g_lastLogLen=br; }
    }
    CloseHandle(h);
}
static char g_curSsid[36]; static int g_curSsidLen=0;
static int g_curSpeedMbps=0, g_curSpeedTenth=0;
static int g_curRssi=0, g_haveRssi=0;
static int g_netsInRange=0;
static int g_detectedShown=0;
static const WCHAR* rssi_word(int dbm){
    if(dbm>=-57) return L"Excellent"; if(dbm>=-68) return L"Good";
    if(dbm>=-80) return L"Low"; return L"Poor"; }
/* u62: does a wireless adapter exist at all? XP shows no tray icon for a connection whose
 * adapter is absent, disabled or broken (see WndProc), so the tray needs this separately from
 * "associated". A disabled or unplugged adapter cannot be opened, so it counts as absent. */
static int g_wlPresent = 0;
static int adapter_associated(void){
    HKEY k; char name[300]; DWORD idx,nl; int assoc=0, present=0;
    if(RegOpenKeyExA((HKEY)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0,0x20019,&k)!=0){ g_wlPresent=0; return 0; }
    for(idx=0;;idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid,br,pm; BYTE sb[64];
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(h==(HANDLE)-1) continue;
        oid=0x00010202u; pm=0; br=0;
        if(DeviceIoControl(h,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1){
            present=1;                                   /* NdisPhysicalMediumWirelessLan */
            oid=0x0D010102u; br=0;
            if(DeviceIoControl(h,0x00170002u,&oid,4,sb,sizeof(sb),&br,0)){
                DWORD slv=*(DWORD*)sb;
                if(slv>0 && slv<=32){ DWORD c; assoc=1;
                    for(c=0;c<slv;c++) g_curSsid[c]=(char)sb[4+c];
                    g_curSsid[slv]=0; g_curSsidLen=(int)slv;
                    { DWORD spd=0,sr=0,so=0x00010107u;
                      if(DeviceIoControl(h,0x00170002u,&so,4,&spd,4,&sr,0) && spd>0){
                          g_curSpeedMbps=(int)(spd/10000); g_curSpeedTenth=(int)((spd/1000)%10); } }
                    { int rv=0; DWORD sr=0,so=0x0D010206u;
                      g_haveRssi=0;
                      if(DeviceIoControl(h,0x00170002u,&so,4,&rv,4,&sr,0)){ g_curRssi=rv; g_haveRssi=1; } }
                }
            }
            { static unsigned char bl[4096]; DWORD br2=0,bo=0x0D010217u;
              if(DeviceIoControl(h,0x00170002u,&bo,4,bl,sizeof(bl),&br2,0) && br2>=4)
                  g_netsInRange=(int)(*(DWORD*)bl); }
            CloseHandle(h); break;
        }
        CloseHandle(h);
    }
    RegCloseKey(k);
    g_wlPresent = present;
    return assoc;
}
static int query_state(void){
    HANDLE h; DWORD br; int r;
    h=CreateFileA("\\\\.\\VWIFI", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h!=(HANDLE)-1){
        VWIFI_IOCTL_STATE st; zero(&st,sizeof st); r=ST_DISC;
        if(DeviceIoControl(h, IOCTL_VWIFI_STATE, 0,0, &st, sizeof st, &br, 0))
            r = st.Connected ? ST_CONN : ST_DISC;
        CloseHandle(h);
        return r;
    }
    { static int acnt=0; static int acached=0;
      if((acnt++ % 13)==0) acached=adapter_associated();   /* also refreshes g_wlPresent (~2 s) */
      if(acached) return ST_CONN; }
    /* u62: no wireless adapter -> no icon, like XP. Before, this fell through to our own
     * \\.\WLSET helper, which is always loaded, so a PC without any WiFi card still showed a
     * red-X "Not connected" icon. */
    if(!g_wlPresent) return ST_NODEV;
    h=CreateFileA("\\\\.\\WLSET", 0xC0000000u, 3, 0, 3, 0, 0);
    if(h!=(HANDLE)-1){
        UCHAR ws[8]; DWORD n=0; r=ST_DISC;
        zero(ws,sizeof ws);
        if(DeviceIoControl(h, WLSET_WPA_STATUS, 0,0, ws, sizeof ws, &n, 0) && n>=4){
            if(ws[2])      r=ST_FAIL;
            else if(ws[0]) r=ST_AUTH;
            else           r=ST_DISC;
        }
        CloseHandle(h);
        return r;
    }
    return ST_NODEV;
}
static int g_state=-1, g_shown=0, g_tick=0;
static UINT g_taskbarCreated=0;
static int  g_addTries=0;
static void setTip(const WCHAR* s){ int i; for(i=0;i<127 && s[i]; i++) g_nid.szTip[i]=s[i]; g_nid.szTip[i]=0; }
static void wapp_ascii(WCHAR* d, int* pp, const char* src, int n, int cap){
    WCHAR tmp[64]; int q, wn;
    wn = wf_bytes_to_wide(src, n, tmp, 64);
    for(q=0; q<wn && *pp<cap; q++) d[(*pp)++] = tmp[q];
}
static void wapp(WCHAR* d, int* pp, const WCHAR* s, int cap){
    int q; for(q=0;s[q] && *pp<cap;q++) d[(*pp)++]=s[q]; }
static void wapp_num(WCHAR* d, int* pp, int n, int cap){
    WCHAR tmp[12]; int t=0; if(n<0) n=0;
    if(n==0){ if(*pp<cap) d[(*pp)++]='0'; return; }
    while(n>0 && t<11){ tmp[t++]=(WCHAR)('0'+(n%10)); n/=10; }
    while(t>0 && *pp<cap) d[(*pp)++]=tmp[--t]; }

static const WCHAR g_vanTitle[] = {'W','i','r','e','l','e','s','s',' ','N','e','t','w','o','r','k',' ','C','o','n','n','e','c','t','i','o','n',0};
static const WCHAR g_vanExe[]   = {'C','h','o','o','s','e','W','i','r','e','l','e','s','s','N','e','t','w','o','r','k','.','e','x','e',0};
static const WCHAR g_dbgExe[]   = {'W','i','F','i','D','e','b','u','g','.','e','x','e',0};
static const WCHAR g_mOpenTxt[] = {'&','O','p','e','n',0};
static const WCHAR g_mDbgTxt[]  = {'&','C','o','l','l','e','c','t',' ','d','e','b','u','g',' ','l','o','g',0};
static const WCHAR g_oldTrayCls[]= {'W','2','K','W','i','f','i','T','r','a','y',0};
typedef struct { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                 WORD show, cbr2; PVOID r3; HANDLE in,out,err; } STARTUPW;
typedef struct { HANDLE hProc, hThr; DWORD pid, tid; } PROCINFOt;
typedef struct { LONG x, y; } POINTt;
/* The service runs in session 0 (LocalSystem). A child it launches only appears on
 * the user's screen if we aim it at the interactive desktop explicitly, so set
 * lpDesktop = "WinSta0\Default". (Harmless when we run as a normal process too -- that
 * is already the desktop we're on.) This is what makes the tray double-click actually
 * pop the "Choose a wireless network" window when the launcher is a service. */
static const WCHAR g_interactiveDesktop[] =
    {'W','i','n','S','t','a','0','\\','D','e','f','a','u','l','t',0};
static void launch_sibling(const WCHAR* exeName){
    WCHAR path[600]; STARTUPW si; PROCINFOt pi; DWORD n; int i, slash=-1;
    n = GetModuleFileNameW(0, path, 540);
    if(n==0 || n>540) return;
    for(i=0;i<(int)n;i++) if(path[i]=='\\') slash=i;
    if(slash<0) return;
    for(i=0; exeName[i]; i++) path[slash+1+i]=exeName[i];
    path[slash+1+i]=0;
    zero(&si,sizeof si); zero(&pi,sizeof pi); si.cb=sizeof si;
    si.r1 = (PVOID)g_interactiveDesktop;   /* STARTUPINFO.lpDesktop */
    if(CreateProcessW(path, 0, 0,0,0, 0, 0,0, &si, &pi)){
        if(pi.hThr)  CloseHandle(pi.hThr);
        if(pi.hProc) CloseHandle(pi.hProc);
    }
}
typedef BOOL   (WINAPI *pEnumWinSvc)(PVOID, LONG);
typedef HANDLE (WINAPI *pGetPropWSvc)(HWND, LPCWSTR);
static HWND g_vanFound = 0;
static pGetPropWSvc g_getPropSvc = 0;
static BOOL __stdcall find_van_cb(HWND hwnd, LONG lp){
    (void)lp;
    if(g_getPropSvc && g_getPropSvc(hwnd, L"W2KWifiVAN")){ g_vanFound = hwnd; return 0; }
    return 1;
}
static void launch_or_focus(void){
    HWND w = FindWindowW(0, g_vanTitle);
    if(!w){
        HMODULE hu = GetModuleHandleW(L"USER32.DLL");
        if(hu){
            pEnumWinSvc ew = (pEnumWinSvc)GetProcAddress(hu, "EnumWindows");
            if(!g_getPropSvc) g_getPropSvc = (pGetPropWSvc)GetProcAddress(hu, "GetPropW");
            if(ew && g_getPropSvc){ g_vanFound = 0; ew((PVOID)find_van_cb, 0); w = g_vanFound; }
        }
    }
    if(w){ SetForegroundWindow(w); return; }
    launch_sibling(g_vanExe);
}

/* ---- tray icon: XP's LAN activity logic, with the Windows 2000 icons (u62) -----------------
 * Reverse-engineered from XP SP3 netshell.dll with its matching netshell.pdb, not guessed:
 *   CNetStatisticsCentral::HrCreateStatisticsEngineForEntry
 *       SetTimer(NULL, 0x1E26, 1000, TimerCallback)          -> one sample per SECOND
 *   CLanStatEngine::HrUpdateData -> NdisQueryStatistics      (OIDs via IOCTL to \\.\{GUID})
 *       PacketsSent             = OID_GEN_XMIT_OK
 *       DirectedPacketsReceived = OID_GEN_DIRECTED_FRAMES_RCV   (unicast only: broadcast and
 *                                                              multicast chatter is NOT counted)
 *       flags = 0x40000000 if PacketsSent changed since the previous sample   (transmitting)
 *             | 0x80000000 if DirectedPacketsReceived changed               (receiving)
 *       The first sample compares against zero, so both light for one second on connect.
 *   CNetStatisticsEngine::UpdateStatistics: the icon is touched only when the flags CHANGE.
 *   CConnectionTrayStats::OnStatisticsChanged -> IGetCurrentConnectionTrayIconId, LAN branch:
 *       193 idle (both screens dark) | 191 transmitting (FRONT screen lit)
 *       | 192 receiving (BACK screen lit) | 190 both
 *   The Windows 2000 frames we keep have the very same layout, so they map one to one:
 *       g_frames[0] idle | [1] front lit = sending | [2] back lit = receiving | [3] both
 * The u61 build sampled every 150 ms with a 0.45 s hold and counted ALL received frames; XP
 * samples once a second and holds each frame for the whole second by construction.
 * The counters are read on a worker thread: an OID query on a slow USB card can stall behind a
 * scan, and that must never freeze the icon. */
#define OID_GEN_XMIT_OK             0x00020101u
#define OID_GEN_RCV_OK              0x00020102u
#define OID_GEN_DIRECTED_FRAMES_RCV 0x00020208u
#define XP_STATS_PERIOD_MS          1000           /* netshell's statistics timer */
#define XP_FLAG_TRANSMITTING        0x40000000u
#define XP_FLAG_RECEIVING           0x80000000u
static volatile DWORD g_actFlags = 0;              /* flags of the latest 1 s sample */
static HICON g_lastIcon = 0;                        /* icon the shell currently shows */

/* \\.\{GUID} of the first wireless adapter (same selection as adapter_associated). */
static int find_wl_dev(char* dev){
    HKEY k; char name[300]; DWORD idx, nl; int found = 0;
    if(RegOpenKeyExA((HKEY)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0,0x20019,&k)!=0) return 0;
    for(idx=0; !found; idx++){
        int i,j; HANDLE h; DWORD oid=0x00010202u, pm=0, br=0;   /* OID_GEN_PHYSICAL_MEDIUM */
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{' || nl > 290) continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(h==(HANDLE)-1) continue;
        if(DeviceIoControl(h,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1) found = 1;
        CloseHandle(h);
    }
    RegCloseKey(k);
    return found;
}
static int read_counter(HANDLE h, DWORD oid, DWORD* lo, DWORD* hi){
    DWORD v[2]; DWORD br = 0;
    v[0] = v[1] = 0;
    if(!DeviceIoControl(h, 0x00170002u /*IOCTL_NDIS_QUERY_GLOBAL_STATS*/, &oid, 4, v, 8, &br, 0) || br < 4)
        return 0;
    *lo = v[0]; *hi = (br >= 8) ? v[1] : 0;           /* NDIS 5: 32- or 64-bit counter */
    return 1;
}
static DWORD WINAPI traffic_sampler(PVOID arg){
    char dev[320]; HANDLE h = (HANDLE)-1; int useDirected = 1, warned = 0;
    DWORD txl=0, txh=0, rxl=0, rxh=0, ptxl=0, ptxh=0, prxl=0, prxh=0;
    (void)arg;
    for(;;){
        Sleep(XP_STATS_PERIOD_MS);                            /* XP: one sample per second */
        if(*(volatile int*)&g_state != ST_CONN){
            /* XP drops the statistics engine when the connection goes away and the next one
             * starts from zero -- hence the one-second "both" frame right after connecting. */
            ptxl = ptxh = prxl = prxh = 0;
            g_actFlags = 0;
            if(h != (HANDLE)-1){ CloseHandle(h); h = (HANDLE)-1; }
            continue;
        }
        if(h == (HANDLE)-1){
            if(!find_wl_dev(dev)){ Sleep(1000); continue; }
            h = CreateFileA(dev, 0xC0000000u, 3, 0, 3, 0, 0);
            if(h == (HANDLE)-1){ Sleep(1000); continue; }
            useDirected = 1;
        }
        if(!read_counter(h, OID_GEN_XMIT_OK, &txl, &txh)){     /* XP: PacketsSent */
            CloseHandle(h); h = (HANDLE)-1;                    /* adapter went away: re-find it */
            continue;
        }
        if(useDirected && !read_counter(h, OID_GEN_DIRECTED_FRAMES_RCV, &rxl, &rxh)){
            /* XP: DirectedPacketsReceived. This OID is optional for NDIS 5 miniports; on real XP
             * a driver without it never lights the receive screen. We fall back to all received
             * frames instead -- the one deliberate difference -- and say so in the log. */
            useDirected = 0;
            prxl = prxh = 0;
            if(!warned){ warned = 1; L("tray: driver lacks OID_GEN_DIRECTED_FRAMES_RCV -> using OID_GEN_RCV_OK\r\n"); }
        }
        if(!useDirected && !read_counter(h, OID_GEN_RCV_OK, &rxl, &rxh)){
            CloseHandle(h); h = (HANDLE)-1;
            continue;
        }
        g_actFlags = ((txl != ptxl || txh != ptxh) ? XP_FLAG_TRANSMITTING : 0)
                   | ((rxl != prxl || rxh != prxh) ? XP_FLAG_RECEIVING    : 0);
        ptxl = txl; ptxh = txh; prxl = rxl; prxh = rxh;
    }
}

static LRESULT WINAPI WndProc(HWND h, UINT m, WPARAM w, LPARAM l){
    if(g_taskbarCreated && m==g_taskbarCreated){
        g_shown=0; g_addTries=0;
        L("TaskbarCreated -> will re-add icon\r\n");
        return 0;
    }
    if(m==WM_APP){
        if(l==WM_LBUTTONDBLCLK) launch_or_focus();
        else if(l==0x0405) launch_or_focus();
        else if(l==WM_RBUTTONUP){
            PVOID mnu = CreatePopupMenu(); POINTt pt; int cmd;
            if(mnu){
                AppendMenuW(mnu, 0, 1, g_mOpenTxt);
                AppendMenuW(mnu, 0, 2, g_mDbgTxt);
                GetCursorPos(&pt);
                SetForegroundWindow(h);
                cmd = TrackPopupMenu(mnu, 0x0100, pt.x, pt.y, 0, h, 0);
                DestroyMenu(mnu);
                if(cmd==1)      launch_or_focus();
                else if(cmd==2) launch_sibling(g_dbgExe);
            }
        }
        return 0;
    }
    if(m==WM_TIMER){
        HICON ic; WCHAR tipbuf[128]; const WCHAR* tip; UINT flags; int changed; int tp;
        g_tick++;
        changed=0;
        { int s=query_state(); if(s!=g_state){ g_state=s; changed=1; } }
        flush_wlset_log(g_state==ST_AUTH || changed);
        if(g_state==ST_NODEV){
            /* XP, CConFoldEntry::FShouldHaveTrayIconDisplayed: a connection whose adapter is not
             * present / disabled / malfunctioning (NETCON_STATUS 4, 0/5, 6) gets NO tray icon;
             * only media-disconnected (7), invalid address (11), connected (2) and the
             * authentication states (8-10, 12) show one. Remove ours until an adapter appears. */
            if(g_shown){
                g_nid.uFlags=0; Shell_NotifyIconW(NIM_DELETE,&g_nid);
                g_shown=0; g_lastIcon=0;
                L("tray: no wireless adapter -> icon hidden (XP behaviour)\r\n");
            }
            return 0;
        }
        if(g_state==ST_CONN){
            /* u62: XP's LAN rule -- the frame is a pure function of the latest 1 s sample's flags
             * (see traffic_sampler), so it changes at most once a second. */
            DWORD fl = g_actFlags;
            int f = ((fl & XP_FLAG_TRANSMITTING) ? 1 : 0) | ((fl & XP_FLAG_RECEIVING) ? 2 : 0);
            ic = g_frames[f];
            tp=0; wapp(tipbuf,&tp,L"Wireless Network Connection",126);
            if(g_curSsidLen>0){ wapp(tipbuf,&tp,L" (",126); wapp_ascii(tipbuf,&tp,g_curSsid,g_curSsidLen,126); wapp(tipbuf,&tp,L")",126); }
            if(g_curSpeedMbps>0){ wapp(tipbuf,&tp,L"\r\nSpeed: ",126); wapp_num(tipbuf,&tp,g_curSpeedMbps,126);
                                  wapp(tipbuf,&tp,L".",126); wapp_num(tipbuf,&tp,g_curSpeedTenth,126); wapp(tipbuf,&tp,L" Mbps",126); }
            if(g_haveRssi){ wapp(tipbuf,&tp,L"\r\nSignal Strength: ",126); wapp(tipbuf,&tp,rssi_word(g_curRssi),126); }
            wapp(tipbuf,&tp,L"\r\nStatus: Connected",126);
            tipbuf[tp]=0; tip=tipbuf;
        } else if(g_state==ST_AUTH){
            ic=g_frames[1]; tip=L"Wireless Network Connection - Checking network key...";
        } else if(g_state==ST_FAIL){
            ic=g_frames[4]; tip=L"Wireless Network Connection - Wrong key or security type";
        } else {
            ic=g_frames[4]; tip=L"Wireless Network Connection - Not connected";
        }
        flags=NIF_ICON;
        if(!g_shown || changed) flags|=NIF_TIP;
        if(!g_shown) flags|=NIF_MESSAGE;
        g_nid.uFlags=flags; g_nid.hIcon=ic; if(flags&NIF_TIP) setTip(tip);
        if(!g_shown){
            if(Shell_NotifyIconW(NIM_ADD,&g_nid)){
                g_shown=1; g_lastIcon=ic;
                L("NIM_ADD ok after tries="); Lx((DWORD)g_addTries); L(" state="); Lx((DWORD)g_state); L("\r\n");
            } else {
                g_addTries++;
                if(g_addTries<=8){ L("NIM_ADD failed try="); Lx((DWORD)g_addTries); L("\r\n"); }
            }
        } else if(ic != g_lastIcon || (flags & NIF_TIP)){
            /* only touch the shell when the picture or tip really changes (was: every 150 ms) */
            if(Shell_NotifyIconW(NIM_MODIFY,&g_nid)) g_lastIcon=ic;
        }
        if(changed && g_state==ST_CONN && g_shown){
            int p=0, r=0;
            wapp(g_nid.szInfo,&p,L"Connected to: ",250);
            if(g_curSsidLen>0) wapp_ascii(g_nid.szInfo,&p,g_curSsid,g_curSsidLen,230);
            else wapp(g_nid.szInfo,&p,L"the wireless network",230);
            if(g_haveRssi){ wapp(g_nid.szInfo,&p,L"\r\nSignal Strength: ",245); wapp(g_nid.szInfo,&p,rssi_word(g_curRssi),250); }
            g_nid.szInfo[p]=0;
            wapp(g_nid.szInfoTitle,&r,L"Wireless Network Connection is now connected",62); g_nid.szInfoTitle[r]=0;
            g_nid.dwInfoFlags=1; g_nid.uTimeout=10000; g_nid.uFlags=NIF_INFO; g_nid.hIcon=ic;
            Shell_NotifyIconW(NIM_MODIFY,&g_nid);
            g_detectedShown=0;
            L("balloon: connected to "); L(g_curSsidLen>0?g_curSsid:"(unknown)"); L("\r\n");
        }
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
#endif /* !HEADLESS_SVC */

/* ============================================================================
 *  WORKER THREAD: keep the scan warm + auto-reconnect  (off the UI thread so a
 *  multi-second card scan never freezes the icon)
 * ==========================================================================*/
static volatile int g_stop=0;
static DWORD WINAPI scan_worker(PVOID arg){
    (void)arg;
    Sleep(1200);                           /* let the SCM latch RUNNING before we touch the radio */
    { WCHAR np[MAX_PATH+40]; wf_make_data_path(np, MAX_PATH+40, L"noauto.dat"); DeleteFileW(np); }    /* fresh session -> auto-connect enabled */
    pstore_load();
    L("scan_worker: nkeys="); Lx((DWORD)g_nkeys); L("\r\n");
    for(;;){
        int i;
        if(g_stop) break;
        g_nnets=0; g_connected=0; g_connIdx=-1; g_mediaUp=0;
        ndis_scan();                        /* triggers a scan when idle, fills g_nets[] */
        /* Don't reconnect while the card is already media-connected: it may be in the
         * middle of a 4-way handshake (associated, SSID not confirmed yet). Re-arming
         * now would DISASSOCiate and restart the handshake, so it could never finish. */
        if(!g_connected && !g_mediaUp) try_autoreconnect();
        for(i=0;i<20 && !g_stop;i++) Sleep(250);   /* ~5 s, but wake fast on stop */
    }
    return 0;
}

/* ============================================================================
 *  SERVICE SCAFFOLDING
 * ==========================================================================*/
static const char  g_svcName[]   = "WiFiWizardSvc";
static HANDLE       g_ssh=0;      /* SERVICE_STATUS_HANDLE */
static SERVICE_STATUS g_ss;
static HWND         g_hwnd=0;
static int          g_isService=0;
static DWORD        g_cp=0;

static void report_status(DWORD state, DWORD waitHint){
    if(!g_isService || !g_ssh) return;
    g_ss.dwServiceType  = SERVICE_WIN32_OWN_PROCESS;   /* headless: no INTERACTIVE (tray is a separate process, like XP) */
    g_ss.dwCurrentState = state;
    g_ss.dwControlsAccepted = (state==SERVICE_START_PENDING) ? 0 : (SERVICE_ACCEPT_STOP|SERVICE_ACCEPT_SHUTDOWN);
    g_ss.dwWin32ExitCode = 0;
    g_ss.dwServiceSpecificExitCode = 0;
    g_ss.dwCheckPoint = (state==SERVICE_RUNNING || state==SERVICE_STOPPED) ? 0 : (++g_cp);
    g_ss.dwWaitHint = waitHint;
    SetServiceStatus(g_ssh, &g_ss);
}

static const WCHAR g_svcClsName[] = {'W','2','K','W','i','f','i','S','v','c',0};

/* SERVICE mode (SCM-launched at boot): background scan + auto-reconnect ONLY, no tray.
 * A service that starts before anyone logs in lives on a window station the shell's
 * taskbar never reaches, so Shell_NotifyIcon just fails there forever (the Compaq log
 * showed exactly that -- NIM_ADD failing even after TaskbarCreated). The icon is drawn
 * instead by a separate logon instance (run_tray) that lives in the user's own session,
 * where the shell is. The service just keeps the scan warm and reconnects. */
/* Self-heal the logon autostart so the tray launches DIRECTLY as wifitray.exe.
 * Some in-place upgrades left an HKLM Run entry pointing at wifisvc.exe (a pre-split
 * name); at logon that ran the headless service binary as a non-service, which then had
 * to spawn the tray -- a fragile extra hop that sometimes failed to bring the icon up
 * after a reboot (the u50 log showed exactly that hand-off). The service runs as
 * LocalSystem at every boot, before the user logs in, so it rewrites the key to the
 * correct direct launch and drops the legacy value. Winlogon then reads the fixed key
 * at logon and starts wifitray.exe straight away. Harmless (a no-op) when already right. */
static void heal_run_key(void){
    HKEY k; WCHAR path[600], cmd[620]; DWORD n; int i, slash=-1, cl=0;
    static const char tray[]="wifitray.exe";
    n = GetModuleFileNameW(0, path, 560);          /* ...\wifisvc.exe */
    if(!n || n>=560) return;
    for(i=0;i<(int)n;i++) if(path[i]=='\\') slash=i;
    if(slash<0) return;
    /* QUOTE the path: the install dir ("...\WiFi Wizard\") contains a space, and an
     * unquoted Run value with a space fails to launch at logon -- that was the u51 bug. */
    { int p=0; cmd[p++]=(WCHAR)'"';
      for(i=0;i<=slash;i++) cmd[p++]=path[i];
      for(i=0;tray[i];i++) cmd[p++]=(WCHAR)(unsigned char)tray[i];
      cmd[p++]=(WCHAR)'"'; cmd[p]=0; cl=p; }
    if(RegOpenKeyExW(HKEY_LM, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, 0x20006, &k)==0){
        RegDeleteValueW(k, L"WiFiTray");           /* legacy pre-split value (pointed at wifisvc.exe) */
        RegSetValueExW(k, L"WiFiWizardTray", 0, 1 /*REG_SZ*/, (const BYTE*)cmd, (DWORD)((cl+1)*2));
        RegCloseKey(k);
        L("heal_run_key: HKLM Run 'WiFiWizardTray' -> wifitray.exe\r\n");
    }
}
static void run_service(void){
    DWORD tid;
    heal_run_key();                /* make sure logon launches the tray directly, as wifitray.exe */
    /* XP's wzcsvc reports SERVICE_RUNNING as soon as its framework is up and only
     * then starts the NDIS engine (RE: WZCSvcMain sets dwCurrentState=4 and calls
     * SetServiceStatus BEFORE the vtable call that drives the radio). We do the same:
     * tell the SCM we are RUNNING first, THEN spawn the worker that touches the card.
     * Previously the worker was created first and raced the RUNNING report, so a slow
     * or faulting first OID query on an unfamiliar card could sink the whole start
     * (SCM never saw RUNNING) -> Error 1053. */
    report_status(SERVICE_RUNNING, 0);
    L("service: RUNNING reported to SCM; launching scan worker\r\n");
    CreateThread(0,0,(PVOID)scan_worker,0,0,&tid);
    L("service: background scan+reconnect running (tray is the logon instance)\r\n");
    while(!g_stop) Sleep(200);
}

/* TRAY mode (launched at logon from the Run key, or by hand): the icon + XP balloons,
 * running in the logged-in user's session where Shell_NotifyIcon works. It only DISPLAYS
 * state -- the scanning and auto-reconnect belong to the service -- so there is NO worker
 * thread here, just the window/timer/tray. Excluded from the HEADLESS_SVC build. */
#ifndef HEADLESS_SVC
static void run_tray(void){
    HINSTANCE hi=GetModuleHandleW(NULL);
    HMODULE hu=LoadLibraryW(L"USER32.DLL");
    pCIFRE Create=(pCIFRE)GetProcAddress(hu,"CreateIconFromResourceEx");
    WNDCLASSW wc; MSGm msg; HWND h, oldtray;
    /* retire any old standalone tray so we don't show two icons */
    oldtray = FindWindowW(g_oldTrayCls, 0);
    if(oldtray){ L("closing old WiFiTray instance\r\n"); PostMessageW(oldtray, WM_CLOSE, 0, 0); }
    /* retire any previous instance of THIS tray too (e.g. an update relaunch), by asking it
     * to close -- then we proceed and show the icon ourselves. We do NOT just exit if one is
     * found: a stale/hung instance that never drew its icon must not be able to suppress a
     * fresh, visible one (that was the u51 "manual launch does nothing" trap). */
    { HWND ex = FindWindowW(g_svcClsName, 0);
      if(ex){ L("asking previous tray instance to close\r\n"); PostMessageW(ex, WM_CLOSE, 0, 0); } }
    if(!Create){ L("icon API missing\r\n"); return; }
    g_frames[0]=Create(ico_48, ico_48_len, TRUE, 0x00030000, 16,16, 0);
    g_frames[1]=Create(ico_46, ico_46_len, TRUE, 0x00030000, 16,16, 0);
    g_frames[2]=Create(ico_47, ico_47_len, TRUE, 0x00030000, 16,16, 0);
    g_frames[3]=Create(ico_45, ico_45_len, TRUE, 0x00030000, 16,16, 0);
    g_frames[4]=Create(ico_57, ico_57_len, TRUE, 0x00030000, 16,16, 0);
    g_frames[5]=Create(ico_51, ico_51_len, TRUE, 0x00030000, 16,16, 0);
    g_nframes=4;
    zero(&wc,sizeof wc);
    wc.lpfnWndProc=WndProc; wc.hInstance=hi; wc.lpszClassName=g_svcClsName;
    RegisterClassW(&wc);
    h=CreateWindowExW(0, g_svcClsName, L"", 0, 0,0,0,0, (HWND)0, 0, hi, 0);
    g_hwnd=h;
    L("tray: CreateWindowExW hwnd="); Lx((DWORD)(ULONG)h); L("\r\n");
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    zero(&g_nid,sizeof g_nid);
    g_nid.cbSize=sizeof g_nid;
    g_nid.hWnd=h; g_nid.uID=1;
    g_nid.uCallbackMessage=WM_APP;
    SetTimer(h,1,150,0);
    CreateThread(0, 0, (PVOID)traffic_sampler, 0, 0, 0);   /* u62: XP-exact 1 s statistics sampler */
    L("tray: XP LAN activity logic on the W2K icons (u62: 1 s sample, XMIT_OK + DIRECTED_FRAMES_RCV)\r\n");
    L("tray: entering message loop\r\n");
    while(GetMessageW(&msg,0,0,0)>0){ TranslateMessage(&msg); DispatchMessageW(&msg); }
    g_stop=1;
}
#endif /* !HEADLESS_SVC */

#ifdef HEADLESS_SVC
/* If the headless service binary is ever launched as a NON-service -- a stale Run-key
 * entry still pointing at wifisvc.exe (from before the split), or a quick file-swap that
 * didn't rewrite the Run key -- there is no SCM to talk to and no tray in this binary.
 * Rather than just exit and leave the user with no icon, hand off to wifitray.exe in the
 * same folder. (When the installer has set the Run key to wifitray.exe this never runs.) */
static void launch_tray_sibling(void){
    struct SI { DWORD cb; PVOID r0,r1,r2; DWORD x,y,xs,ys,xc,yc,fill,flags;
                WORD show,cbr2; PVOID r3; HANDLE in,out,err; } si;
    struct PI { HANDLE p,t; DWORD a,b; } pi;
    WCHAR path[548]; DWORD n; int i, slash=-1; DWORD z;
    for(z=0;z<sizeof(si);z++) ((char*)&si)[z]=0; si.cb=sizeof(si);
    n=GetModuleFileNameW(0,path,540); if(!n||n>=540) return;
    for(i=0;path[i];i++) if(path[i]=='\\') slash=i;
    if(slash<0) return;
    { const char* t="wifitray.exe"; int j; for(j=0;t[j];j++) path[slash+1+j]=(WCHAR)(unsigned char)t[j]; path[slash+1+j]=0; }
    { static const WCHAR desk[]={'W','i','n','S','t','a','0','\\','D','e','f','a','u','l','t',0};
      si.r1=(PVOID)desk; }                 /* lpDesktop: make sure the icon lands on the user's visible desktop */
    L("headless svc launched as non-service -> starting wifitray.exe\r\n");
    CreateProcessW(path,0,0,0,0,0,0,0,(PVOID)&si,(PVOID)&pi);
}
#endif

static void WINAPI SvcCtrlHandler(DWORD ctl){
    if(ctl==SERVICE_CONTROL_STOP || ctl==SERVICE_CONTROL_SHUTDOWN){
        L("SvcCtrlHandler: STOP\r\n");
        report_status(SERVICE_STOP_PENDING, 2000);
        g_stop=1;                  /* run_service's wait loop sees this and returns */
    }
}
static void WINAPI ServiceMain(DWORD argc, char** argv){
    (void)argc; (void)argv;
    g_ssh = RegisterServiceCtrlHandlerA(g_svcName, SvcCtrlHandler);
    L("ServiceMain: ssh="); Lx((DWORD)(ULONG)g_ssh); L("\r\n");
    report_status(SERVICE_START_PENDING, 3000);
    run_service();                 /* reports RUNNING once the worker is up */
    report_status(SERVICE_STOPPED, 0);
}

void __stdcall start(void){
    logopen();
    SetUnhandledExceptionFilter((PVOID)topfilter);   /* capture any fault location in the log */
#ifdef HEADLESS_SVC
    {
        SERVICE_TABLE_ENTRYA ste[2];
        L("\r\n=== WiFiWizardSvc build=u52 HEADLESS (self-heal Run key, quoted path) ===\r\n");
        ste[0].lpServiceName = (char*)g_svcName;
        ste[0].lpServiceProc = ServiceMain;
        ste[1].lpServiceName = 0; ste[1].lpServiceProc = 0;
        g_isService = 1;
        if(!StartServiceCtrlDispatcherA(ste)){     /* launched outside the SCM (stale Run key) */
            DWORD e=GetLastError(); g_isService = 0;
            L("StartServiceCtrlDispatcher failed err="); Lx(e); L(" (headless -> hand off to wifitray.exe)\r\n");
            launch_tray_sibling();
        }
    }
#else
    /* wifitray.exe is NEVER an SCM service -- it is the logon-session tray. Earlier builds
     * called StartServiceCtrlDispatcher first and only drew the icon after it failed, which
     * on some machines stalls on a long SCM-connect timeout -- so the icon appeared late or,
     * on a hand double-click, seemed never to start. Go straight to the icon. */
    L("\r\n=== WiFiWizardTray build=u62 (logon-session tray; XP LAN activity logic, icon only with an adapter) ===\r\n");
    g_isService = 0;
    run_tray();
#endif
    ExitProcess(0);
}
