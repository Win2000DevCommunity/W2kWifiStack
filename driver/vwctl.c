/* vwctl.exe - standalone exerciser for the vwifi control device (\\.\VWIFI).
 *
 * Proves the driver's IOCTL surface end-to-end, independent of the wireless UI:
 * SCAN -> CONNECT(<ssid>) -> STATE -> DISCONNECT -> STATE. Writes results to
 * COM1 (host reads serial.log). This isolates the driver side: if association
 * works here, any remaining connect gap is purely in the UI->wzx->driver wiring.
 *
 * usage (argument optional): vwctl.exe            -> connect-test to HOME-5A2C
 *                            vwctl.exe <ssid>     -> connect-test to <ssid>
 */
#include "vwioctl.h"
#include "../port/sdk/wlbase.h"
#include "../port/sdk/wxpath.h"

#define NULLP ((void*)0)

APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI DeviceIoControl(HANDLE,DWORD,LPVOID,DWORD,LPVOID,DWORD,LPDWORD,LPVOID);
APIimp DWORD  WINAPI GetLastError(void);
APIimp VOID   WINAPI ExitProcess(UINT);
APIimp LPCSTR WINAPI GetCommandLineA(void);

static HANDLE g;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g,s,sl(s),&w,NULLP);}
static void ox(long v){char b[12];int i;unsigned u=(unsigned)v;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[u&0xF];u>>=4;}b[10]=0;o(b);}
static void od(long v){ /* signed decimal */ char b[16];int i=15;int neg=(v<0);unsigned u=neg?(unsigned)(-v):(unsigned)v;b[15]=0;if(!u)b[--i]='0';while(u){b[--i]='0'+(u%10);u/=10;}if(neg)b[--i]='-';o(b+i);}
static void ossid(const unsigned char*s,unsigned n){char b[33];unsigned k;if(n>32)n=32;for(k=0;k<n;k++)b[k]=(char)s[k];b[n]=0;o(b);}

static HANDLE vopen(void){ return CreateFileA("\\\\.\\VWIFI",0xC0000000u,3,NULLP,3,0,NULLP); }

static void dump_state(HANDLE h,const char*tag){
    VWIFI_IOCTL_STATE st; DWORD br; int i;
    for(i=0;i<(int)sizeof(st);i++) ((char*)&st)[i]=0;
    if(DeviceIoControl(h,IOCTL_VWIFI_STATE,NULLP,0,&st,sizeof(st),&br,NULLP)){
        o("  "); o(tag); o(": connected="); od((long)st.Connected);
        o(" ssid='"); ossid(st.Ssid,st.SsidLen); o("'");
        o(" rssi="); od(st.Rssi); o(" enc="); ox((long)st.EncStatus); o(" auth="); ox((long)st.AuthMode); o("\r\n");
    } else { o("  "); o(tag); o(": STATE ioctl FAILED err="); ox((long)GetLastError()); o("\r\n"); }
}

/* tiny: skip program name in the command line, return pointer to first arg (or empty) */
static const char* firstarg(void){
    const char* c=GetCommandLineA(); int inq=0;
    if(!c) return "";
    /* skip argv[0] */
    while(*c){ if(*c=='"') inq=!inq; else if(*c==' '&&!inq) break; c++; }
    while(*c==' ') c++;
    if(*c=='"') c++;
    return c;
}

void __stdcall start(void){
    HANDLE h; DWORD br; int i; const char* arg;
    VWIFI_IOCTL_SCAN scan; VWIFI_IOCTL_CONNECT con;
    const char* target; int tn;

    /* write results to <DataDir>\wzx.log so fileport 'dump' can retrieve them */
    { WCHAR lp[MAX_PATH+40]; wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
      g=CreateFileW(lp,0x40000000u,1,NULLP,2,0,NULLP); }
    o("\r\n===VWCTL=== driver IOCTL exerciser\r\n");

    h=vopen();
    if(h==(HANDLE)-1){ o("open \\\\.\\VWIFI FAILED err="); ox((long)GetLastError()); o("\r\n===VWCTL_DONE(no device)===\r\n"); ExitProcess(1); }
    o("opened \\\\.\\VWIFI OK\r\n");

    /* 1. SCAN */
    for(i=0;i<(int)sizeof(scan);i++) ((char*)&scan)[i]=0;
    if(DeviceIoControl(h,IOCTL_VWIFI_SCAN,NULLP,0,&scan,sizeof(scan),&br,NULLP)){
        o("SCAN: count="); od((long)scan.Count); o("\r\n");
        for(i=0;i<(int)scan.Count && i<VWIFI_IOCTL_MAXNET;i++){
            VWIFI_IOCTL_NET* nw=&scan.Net[i];
            o("  ["); ossid(nw->Ssid,nw->SsidLen); o("] rssi="); od(nw->Rssi);
            o(" enc="); ox((long)nw->EncStatus); o(" auth="); ox((long)nw->AuthMode);
            o(" chan="); od((long)nw->Channel); o("\r\n");
        }
    } else o("SCAN ioctl FAILED\r\n");

    /* 2. STATE before */
    dump_state(h,"STATE(before)");

    /* 3. CONNECT to target (arg, else HOME-5A2C = our WPA2-PSK net) */
    arg=firstarg(); target=(arg&&arg[0])?arg:"HOME-5A2C";
    tn=sl(target); if(tn>32) tn=32;
    for(i=0;i<(int)sizeof(con);i++) ((char*)&con)[i]=0;
    con.SsidLen=(unsigned long)tn;
    for(i=0;i<tn;i++) con.Ssid[i]=(unsigned char)target[i];
    o("CONNECT -> '"); o(target); o("' ... ");
    if(DeviceIoControl(h,IOCTL_VWIFI_CONNECT,&con,sizeof(con),NULLP,0,&br,NULLP)) o("ioctl OK\r\n");
    else { o("ioctl FAILED err="); ox((long)GetLastError()); o("\r\n"); }

    /* 4. STATE after connect */
    dump_state(h,"STATE(after connect)");

    /* 5. DISCONNECT */
    o("DISCONNECT ... ");
    if(DeviceIoControl(h,IOCTL_VWIFI_DISCONNECT,NULLP,0,NULLP,0,&br,NULLP)) o("ioctl OK\r\n");
    else { o("ioctl FAILED err="); ox((long)GetLastError()); o("\r\n"); }

    /* 6. STATE after disconnect */
    dump_state(h,"STATE(after disconnect)");

    CloseHandle(h);
    o("===VWCTL_DONE===\r\n");
    ExitProcess(0);
}
