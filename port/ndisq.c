/* ndisq.exe - experiment: can W2K user-mode query a wireless adapter's 802.11 scan
 * list DIRECTLY (open \\.\{GUID} + IOCTL_NDIS_QUERY_GLOBAL_STATS), or is a kernel
 * helper required? Enumerates net adapters from the registry, opens each, and tries
 * OID_GEN_PHYSICAL_MEDIUM + OID_802_11_BSSID_LIST. Logs to C:\van\wzx.log. */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"
APIimp HANDLE WINAPI CreateFileA(LPCSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI WriteFile(HANDLE,const void*,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI CloseHandle(HANDLE);
APIimp BOOL   WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp DWORD  WINAPI GetLastError(void);
APIimp LONG   WINAPI RegOpenKeyExA(HKEY,LPCSTR,DWORD,DWORD,PHKEY);
APIimp LONG   WINAPI RegEnumKeyExA(HKEY,DWORD,LPSTR,LPDWORD,LPDWORD,LPSTR,LPDWORD,PVOID);
APIimp LONG   WINAPI RegCloseKey(HKEY);
APIimp VOID   WINAPI ExitProcess(UINT);

#define IOCTL_NDIS_QUERY_GLOBAL_STATS 0x00170002
#define OID_GEN_PHYSICAL_MEDIUM 0x00010202
#define OID_GEN_MEDIA_SUPPORTED 0x00010103
#define OID_802_11_BSSID_LIST   0x0D010217
#define HKLM ((HKEY)0x80000002)
#define KEY_READ 0x20019

static HANDLE g_log;
static void L(const char*s){int n=0;while(s[n])n++;DWORD w;if(g_log&&g_log!=(HANDLE)-1)WriteFile(g_log,s,n,&w,0);}
static void LX(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;L(b);}

void __stdcall start(void){
    HKEY k; char name[300]; DWORD idx, nl; static BYTE buf[8192];
    { WCHAR lp[MAX_PATH+40]; wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
      g_log=CreateFileW(lp,0x40000000,3,0,2,0,0); }
    L("=== NDISQ experiment ===\r\n");
    if(RegOpenKeyExA(HKLM,"SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",0,KEY_READ,&k)!=0){
        L("RegOpen net class FAIL\r\n"); ExitProcess(1); }
    for(idx=0;;idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid,br,val;
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;                 /* adapter instance GUIDs only */
        L("\r\nadapter "); L(name);
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(h==(HANDLE)-1){ L(" OPEN fail err="); LX(GetLastError()); continue; }
        L(" OPEN ok");
        oid=OID_GEN_PHYSICAL_MEDIUM; val=0; br=0;
        if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,&val,4,&br,0)){ L(" phymed="); LX(val); }
        else { L(" phymed fail err="); LX(GetLastError()); }
        oid=OID_802_11_BSSID_LIST; br=0;
        { DWORD z; for(z=0;z<16;z++) buf[z]=0; }
        if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,buf,sizeof(buf),&br,0)){
            L(" BSSIDLIST ok br="); LX(br); L(" nItems="); LX(*(DWORD*)buf);
        } else { L(" BSSIDLIST fail err="); LX(GetLastError()); }
        CloseHandle(h);
    }
    RegCloseKey(k);
    L("\r\n=== NDISQ done ===\r\n");
    ExitProcess(0);
}
