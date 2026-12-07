/* wlsetup.exe - install + smoke-test the wlset.sys helper driver.
 * 1) copy D:\WLSET.SYS -> C:\wlset.sys
 * 2) create + start the "wlset" kernel service (no signing bypass: plain kernel driver)
 * 3) open \\.\WLSET, QUERY OID_802_11_SSID, SET it to "HOME-5A2C", QUERY again
 * Logs everything to C:\wltest.txt.  Freestanding, clang/lld-link. */
#include "../port/sdk/wlbase.h"
#include "../port/sdk/wxpath.h"
#include "wpasupp.h"   /* validated WPA2 crypto + EK_/KI_ layout (AP side reuses it) */

APIimp HANDLE WINAPI CreateFileA(LPCSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp VOID   WINAPI Sleep(DWORD);
APIimp BOOL   WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI CopyFileW(LPCWSTR,LPCWSTR,BOOL);
APIimp int    WINAPI MessageBoxW(HWND,LPCWSTR,LPCWSTR,UINT);
APIimp HANDLE WINAPI OpenSCManagerA(LPCSTR,LPCSTR,DWORD);
APIimp HANDLE WINAPI CreateServiceA(HANDLE,LPCSTR,LPCSTR,DWORD,DWORD,DWORD,DWORD,LPCSTR,LPCSTR,PVOID,LPCSTR,LPCSTR,LPCSTR);
APIimp HANDLE WINAPI OpenServiceA(HANDLE,LPCSTR,DWORD);
APIimp BOOL   WINAPI StartServiceA(HANDLE,DWORD,PVOID);
APIimp BOOL   WINAPI DeleteService(HANDLE);
APIimp BOOL   WINAPI CloseServiceHandle(HANDLE);
APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE,LPWSTR,DWORD);
APIimp BOOL   WINAPI OpenProcessToken(HANDLE,DWORD,PVOID);
APIimp BOOL   WINAPI LookupPrivilegeValueW(PVOID,PVOID,PVOID);
APIimp BOOL   WINAPI AdjustTokenPrivileges(HANDLE,BOOL,PVOID,DWORD,PVOID,PVOID);
APIimp LONG   WINAPI NtLoadDriver(PVOID);
APIimp VOID   WINAPI RtlInitUnicodeString(PVOID,PVOID);
APIimp VOID   WINAPI ExitProcess(UINT);

/* Enable SeLoadDriverPrivilege so StartService can load a kernel driver.
 * Admins hold it but it is DISABLED in the token by default -> StartService
 * returns ERROR_ACCESS_DENIED (5) for a SERVICE_KERNEL_DRIVER without it. */
#define TOKEN_ADJUST_PRIVILEGES 0x20
#define TOKEN_QUERY             0x08
#define SE_PRIVILEGE_ENABLED    0x02
static int enable_load_driver_priv(void){
    HANDLE tok; DWORD r; BYTE luid[8];
    struct { DWORD count; BYTE luid[8]; DWORD attr; } tp;
    /* L"SeLoadDriverPrivilege" */
    static const unsigned short NM[]={'S','e','L','o','a','d','D','r','i','v','e','r',
        'P','r','i','v','i','l','e','g','e',0};
    if(!OpenProcessToken((HANDLE)-1, TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY, &tok)) return 0;
    if(!LookupPrivilegeValueW(0,(PVOID)NM,luid)){ CloseHandle(tok); return 0; }
    tp.count=1; { int i; for(i=0;i<8;i++) tp.luid[i]=luid[i]; } tp.attr=SE_PRIVILEGE_ENABLED;
    AdjustTokenPrivileges(tok,0,&tp,sizeof(tp),0,0);
    r=GetLastError(); CloseHandle(tok);
    return r==0;
}

#define SC_MANAGER_ALL_ACCESS 0xF003F
#define SERVICE_ALL_ACCESS    0xF01FF
#define SERVICE_KERNEL_DRIVER 1
#define SERVICE_DEMAND_START  3
#define SERVICE_ERROR_NORMAL  1
#define GENERIC_RW  0xC0000000u
#define OPEN_EXISTING 3
#define CTL_CODE(dt,fn,m,acc) (((dt)<<16)|((acc)<<14)|((fn)<<2)|(m))
#define IOCTL_WLSET_SET_OID    CTL_CODE(0x8010,0x900,0,0)
#define IOCTL_WLSET_QUERY_OID  CTL_CODE(0x8010,0x901,0,0)
#define IOCTL_WLSET_BIND       CTL_CODE(0x8010,0x902,0,0)
#define OID_802_11_SSID 0x0D010102u

APIimp LONG WINAPI RegOpenKeyExA(PVOID,LPCSTR,DWORD,DWORD,PVOID);
APIimp LONG WINAPI RegEnumKeyExA(PVOID,DWORD,LPSTR,LPDWORD,PVOID,LPSTR,LPDWORD,PVOID);
APIimp LONG WINAPI RegCloseKey(PVOID);
APIimp LONG WINAPI RegSetValueExA(PVOID,LPCSTR,DWORD,DWORD,const void*,DWORD);
APIimp LONG WINAPI RegCreateKeyExA(PVOID,LPCSTR,DWORD,LPSTR,DWORD,DWORD,PVOID,PVOID,PVOID);
static void L(const char*s);   /* defined below */

/* Set HKLM\...\Services\wlset\Linkage\Bind to the wireless adapter so NDIS
 * calls wlset's ProtocolBindAdapter when the driver registers. Must run BEFORE
 * StartService. Returns 1 if a wireless adapter was found and Linkage written. */
static int set_linkage(void){
    void* k; char name[300]; DWORD idx,nl,br,disp; int i,j,found=0;
    if(RegOpenKeyExA((PVOID)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0,0x20019,&k)!=0){ L("linkage: RegOpen FAIL\r\n"); return 0; }
    for(idx=0; !found; idx++){
        char dev[320]; HANDLE a; DWORD oid,pm; int wl; void* lk; char bind[400]; const char* pfx="\\Device\\";
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        a=CreateFileA(dev,GENERIC_RW,3,0,OPEN_EXISTING,0,0);
        if(a==(HANDLE)-1) continue;
        oid=0x00010202u; pm=0; br=0;
        wl=(DeviceIoControl(a,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1);
        CloseHandle(a);
        if(!wl) continue;
        found=1;
        j=0; for(i=0;pfx[i];i++) bind[j++]=pfx[i];
        for(i=0;name[i];i++) bind[j++]=name[i];
        bind[j++]=0; bind[j++]=0;                 /* REG_MULTI_SZ double-NUL */
        if(RegCreateKeyExA((PVOID)0x80000002,
            "SYSTEM\\CurrentControlSet\\Services\\wlset\\Linkage",0,0,0,0xF003Fu,0,&lk,&disp)==0){
            RegSetValueExA(lk,"Bind",0,7,bind,(DWORD)j);   /* REG_MULTI_SZ=7 */
            RegCloseKey(lk);
            L("linkage Bind set: "); L(name); L("\r\n");
        } else L("linkage RegCreate FAIL\r\n");
    }
    RegCloseKey(k);
    return found;
}

/* Keep a bugcheck on screen (W2K reboots on crash by default) so we can read it. */
static void set_no_autoreboot(void){
    void* k; DWORD z=0;
    if(RegOpenKeyExA((PVOID)0x80000002,"SYSTEM\\CurrentControlSet\\Control\\CrashControl",0,0x20006,&k)==0){
        RegSetValueExA(k,"AutoReboot",0,4,&z,4); RegCloseKey(k);
    }
}

static HANDLE g_log;
static void L(const char*s){DWORD w;int n=0;while(s[n])n++;if(g_log&&g_log!=(HANDLE)-1)WriteFile(g_log,s,n,&w,0);}
static const char HX[]="0123456789abcdef";
static void LX(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]=HX[v&0xF];v>>=4;}b[10]=0;L(b);}

/* Tell the driver which adapter to bind. We confirm wireless in USER MODE
 * (open \\.\{GUID}, query OID_GEN_PHYSICAL_MEDIUM==1) and only then hand the
 * ONE wireless "\Device\{GUID}" to IOCTL_WLSET_BIND. The driver never probes
 * or opens any other adapter, which is what bugchecked W2K before. */
static int bind_adapter(HANDLE h){
    void* k; char name[300]; DWORD idx,nl,br,st; int i,j;
    if(RegOpenKeyExA((PVOID)0x80000002,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0,0x20019,&k)!=0){ L("bind: RegOpen FAIL\r\n"); return 0; }
    for(idx=0;;idx++){
        BYTE buf[320]; unsigned short* w; const char* pfx="\\Device\\";
        char dev[320]; HANDLE a; DWORD oid,pm; int wl;
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        /* confirm wireless first, via the standard query path */
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        a=CreateFileA(dev,GENERIC_RW,3,0,OPEN_EXISTING,0,0);
        if(a==(HANDLE)-1) continue;
        oid=0x00010202u; pm=0; br=0;                        /* OID_GEN_PHYSICAL_MEDIUM */
        wl = (DeviceIoControl(a,0x00170002u,&oid,4,&pm,4,&br,0) && pm==1);
        CloseHandle(a);
        if(!wl) continue;   /* bind the wireless adapter */
        /* -> bind "\Device\{GUID}" */
        for(i=0;i<320;i++) buf[i]=0;
        w=(unsigned short*)(buf+8); j=0;
        for(i=0;pfx[i];i++) w[j++]=(unsigned short)pfx[i];
        for(i=0;name[i];i++) w[j++]=(unsigned short)name[i];
        w[j]=0;
        *(DWORD*)(buf+4)=(DWORD)(j*2);
        L("bind wireless "); L(name); L("\r\n");
        if(DeviceIoControl(h,IOCTL_WLSET_BIND,buf,8+(DWORD)(j*2+2),buf,sizeof(buf),&br,0)){
            st=*(DWORD*)(buf+4); L("  st="); LX(st); L("\r\n");
            if(st==0){ RegCloseKey(k); return 1; }
        } else { L("  ioctl FAIL err="); LX(GetLastError()); L("\r\n"); }
    }
    RegCloseKey(k);
    return 0;
}

static void query_ssid(HANDLE h,const char* tag){
    BYTE buf[128]; DWORD br=0; int i;
    for(i=0;i<128;i++) buf[i]=0;
    *(DWORD*)buf=OID_802_11_SSID; *(DWORD*)(buf+4)=0;
    L(tag);
    if(DeviceIoControl(h,IOCTL_WLSET_QUERY_OID,buf,8,buf,sizeof(buf),&br,0)){
        DWORD sl=*(DWORD*)(buf+8);
        L(" ok ssidlen="); LX(sl); L(" ssid='");
        if(sl<=32){DWORD k;for(k=0;k<sl;k++){char c[2]={(char)buf[12+k],0};L(c);}}
        L("'\r\n");
    } else { L(" FAIL err="); LX(GetLastError()); L("\r\n"); }
}

/* ================= WPA2 4-way handshake test (plays the AP) =================
 * Drives wlset through IOCTL_WLSET_RX_INJECT: synthesise the AP's msg1/msg3,
 * inject them as Ethernet/EAPOL frames (exactly what the adapter hands up), and
 * read back the msg2/msg4 wlset produced -- verifying each MIC with the PTK we
 * derive on the AP side. Exercises the REAL in-kernel receive handler, the
 * supplicant, NdisSend, and the OID key-install path. Same wpacrypt.h/wpasupp.h
 * validated natively against RFC vectors + a reference AP. */
#define OID_802_3_CURRENT_ADDRESS 0x01010102u
#define IOCTL_WLSET_WPA_START  CTL_CODE(0x8010,0x903,0,0)
#define IOCTL_WLSET_WPA_STATUS CTL_CODE(0x8010,0x904,0,0)
#define IOCTL_WLSET_RX_INJECT  CTL_CODE(0x8010,0x905,0,0)

static void LX2(unsigned v){ char b[3]; b[0]=HX[(v>>4)&0xF]; b[1]=HX[v&0xF]; b[2]=0; L(b); }

static int ap_msg1(const u8* replay,const u8* anonce,u8* out){
    int i,p; for(i=0;i<256;i++) out[i]=0;
    out[0]=2; out[1]=3; put_be16_(out+EK_KEYINFO,0x0002|KI_PAIRWISE|KI_ACK);
    put_be16_(out+EK_KEYLEN,16);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=anonce[i];
    put_be16_(out+EK_KDLEN,0); p=EK_KDATA; put_be16_(out+2,p-4);
    return p;
}
static int ap_msg3(const u8* replay,const u8* anonce,const u8* kck,const u8* kek,
                   const u8* gtk,int gtklen,int gtkid,u8* out){
    u8 kde[64],wrapped[80]; int i,p,kdeLen,n8;
    kde[0]=0xdd; kde[1]=(u8)(6+gtklen);
    kde[2]=0x00;kde[3]=0x0f;kde[4]=0xac;kde[5]=0x01; kde[6]=(u8)gtkid; kde[7]=0;
    for(i=0;i<gtklen;i++) kde[8+i]=gtk[i];
    kdeLen=8+gtklen; while(kdeLen%8){ kde[kdeLen++]=0xdd; } n8=kdeLen;
    aes_wrap(kek,kde,n8,wrapped);
    for(i=0;i<256;i++) out[i]=0;
    out[0]=2; out[1]=3;
    put_be16_(out+EK_KEYINFO,0x0002|KI_PAIRWISE|KI_INSTALL|KI_ACK|KI_MIC|KI_SECURE|KI_ENCRYPTED);
    put_be16_(out+EK_KEYLEN,16);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=anonce[i];
    put_be16_(out+EK_KDLEN,n8+8);
    for(i=0;i<n8+8;i++) out[EK_KDATA+i]=wrapped[i];
    p=EK_KDATA+n8+8; put_be16_(out+2,p-4);
    { u8 hh[20]; hmac_sha1(kck,16,out,p,hh); for(i=0;i<16;i++) out[EK_MIC+i]=hh[i]; }
    return p;
}
static int ap_verify_mic(const u8* kck,const u8* fr,int len){
    u8 tmp[256],hh[20]; int i; if(len>256)return 0;
    for(i=0;i<len;i++) tmp[i]=fr[i]; for(i=0;i<16;i++) tmp[EK_MIC+i]=0;
    hmac_sha1(kck,16,tmp,len,hh); return memcmp_(hh,fr+EK_MIC,16)==0;
}
/* inject one AP->STA EAPOL frame; return the EAPOL payload wlset sent back */
static int inject_eapol(HANDLE h,const u8* ap,const u8* sta,const u8* eapol,int len,u8* out){
    BYTE buf[400]; DWORD br=0,rl; int i,j;
    for(i=0;i<400;i++) buf[i]=0;
    *(DWORD*)buf=0; j=8;
    for(i=0;i<6;i++) buf[j++]=sta[i];        /* dst = STA */
    for(i=0;i<6;i++) buf[j++]=ap[i];         /* src = AP  */
    buf[j++]=0x88; buf[j++]=0x8E;            /* ethertype EAPOL */
    for(i=0;i<len;i++) buf[j++]=eapol[i];
    *(DWORD*)(buf+4)=(DWORD)(14+len);
    if(!DeviceIoControl(h,IOCTL_WLSET_RX_INJECT,buf,(DWORD)j,buf,sizeof(buf),&br,0)) return -1;
    rl=*(DWORD*)(buf+4);
    if(rl>0 && rl<=256){ for(i=0;i<(int)rl;i++) out[i]=buf[8+i]; return (int)rl; }
    return 0;
}
/* ---- WPA/TKIP (key descriptor version 1) AP-side frame builders ----
 * Reproduces exactly what the user's real TKIP network sends, to drive wlset's
 * version-1 path in-kernel: HMAC-MD5 MIC, RC4 key data, 32-byte TKIP key install,
 * and the separate group-key handshake. */
#define DESC_WPA 254
static int ap_msg1_tkip(const u8* replay,const u8* anonce,u8* out){
    int i,p; for(i=0;i<256;i++) out[i]=0;
    out[0]=1; out[1]=3; out[EK_DESC]=DESC_WPA;                 /* WPA descriptor type */
    put_be16_(out+EK_KEYINFO, 0x0001|KI_PAIRWISE|KI_ACK);      /* ver1|pairwise|ack = 0x89 */
    put_be16_(out+EK_KEYLEN,32);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=anonce[i];
    put_be16_(out+EK_KDLEN,0); p=EK_KDATA; put_be16_(out+2,p-4);
    return p;
}
static int ap_msg3_tkip(const u8* replay,const u8* anonce,const u8* kck,u8* out){
    int i,p; for(i=0;i<256;i++) out[i]=0;                      /* no GTK in msg3 (comes via group hs) */
    out[0]=1; out[1]=3; out[EK_DESC]=DESC_WPA;
    put_be16_(out+EK_KEYINFO, 0x0001|KI_PAIRWISE|KI_INSTALL|KI_ACK|KI_MIC|KI_SECURE);
    put_be16_(out+EK_KEYLEN,32);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=anonce[i];
    put_be16_(out+EK_KDLEN,0); p=EK_KDATA; put_be16_(out+2,p-4);
    { u8 hh[16]; hmac_md5(kck,16,out,p,hh); for(i=0;i<16;i++) out[EK_MIC+i]=hh[i]; }
    return p;
}
static int ap_group_tkip(const u8* replay,const u8* kck,const u8* kek,const u8* gtk,int gtklen,int gtkid,u8* out){
    int i,p; u8 rk[32]; for(i=0;i<256;i++) out[i]=0;
    out[0]=1; out[1]=3; out[EK_DESC]=DESC_WPA;
    put_be16_(out+EK_KEYINFO, 0x0001|KI_MIC|KI_ACK|KI_SECURE|KI_ENCRYPTED|((u32)(gtkid&3)<<4));
    put_be16_(out+EK_KEYLEN,0);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=replay[i];
    for(i=0;i<16;i++) out[EK_IV+i]=(u8)(0x20+i);               /* Key IV = RC4 IV */
    for(i=0;i<16;i++) rk[i]=out[EK_IV+i];
    for(i=0;i<16;i++) rk[16+i]=kek[i];
    rc4_crypt(rk,32,gtk,out+EK_KDATA,gtklen,256);
    put_be16_(out+EK_KDLEN,gtklen);
    p=EK_KDATA+gtklen; put_be16_(out+2,p-4);
    { u8 hh[16]; hmac_md5(kck,16,out,p,hh); for(i=0;i<16;i++) out[EK_MIC+i]=hh[i]; }
    return p;
}
/* Drive wlset's WPA/TKIP path end-to-end via RX_INJECT (real PrReceivePacket path).
 * This is the path the user's real card hits; the VM's vwifi only does CCMP. */
static int wpa_tkip_inject_test(HANDLE h){
    u8 pmk[32],aa[6],spa[6],anonce[32],replay[8],gtk[32],ap_ptk[64];
    u8 m1[256],m3[256],gmsg[256],out[256]; BYTE qb[128]; DWORD br=0; int i,l,l2;
    L("=== TKIP (ver 1) inject test - the real-card path ===\r\n");
    for(i=0;i<128;i++) qb[i]=0; *(DWORD*)qb=OID_802_3_CURRENT_ADDRESS;
    if(DeviceIoControl(h,IOCTL_WLSET_QUERY_OID,qb,8,qb,sizeof(qb),&br,0) && *(DWORD*)(qb+4)>=6)
        for(i=0;i<6;i++) spa[i]=qb[8+i];
    else { for(i=0;i<6;i++) spa[i]=0; spa[0]=0x02; spa[5]=0x44; }
    for(i=0;i<6;i++) aa[i]=0; aa[0]=0x02; aa[5]=0x01;
    pbkdf2_sha1((const u8*)"testpass",8,(const u8*)"Windows 2000",12,4096,pmk,32);
    for(i=0;i<128;i++) qb[i]=0; *(DWORD*)(qb+4)=38;
    for(i=0;i<32;i++) qb[8+i]=pmk[i]; for(i=0;i<6;i++) qb[8+32+i]=aa[i];
    if(!DeviceIoControl(h,IOCTL_WLSET_WPA_START,qb,8+38,qb,sizeof(qb),&br,0)){ L("WPA_START FAIL\r\n"); return 0; }
    L("WPA_START ok\r\n");
    /* msg1 -> msg2 */
    for(i=0;i<32;i++) anonce[i]=(u8)(0xA0^i);
    for(i=0;i<8;i++) replay[i]=0; replay[7]=1;
    l=ap_msg1_tkip(replay,anonce,m1);
    l2=inject_eapol(h,aa,spa,m1,l,out);
    if(l2<=0){ L("FAIL: no msg2\r\n"); return 0; }
    L("msg2 len="); LX((DWORD)l2); L("\r\n");
    wpa_ptk(pmk,aa,spa,anonce,out+EK_NONCE,ap_ptk,64);         /* 512-bit PTK (TKIP) */
    { u8 tmp[256],hh[16]; int ok; for(i=0;i<l2;i++) tmp[i]=out[i]; for(i=0;i<16;i++) tmp[EK_MIC+i]=0;
      hmac_md5(ap_ptk,16,tmp,l2,hh); ok=(memcmp_(hh,out+EK_MIC,16)==0);
      L(ok?"msg2 MIC ok (MD5)\r\n":"msg2 MIC BAD (MD5)\r\n"); if(!ok) return 0; }
    /* msg3 -> msg4  (THIS triggers the 32-byte TKIP pairwise install_key) */
    L("injecting msg3 (-> install 32-byte TKIP key)...\r\n");
    { u8 r2[8]; for(i=0;i<8;i++) r2[i]=replay[i]; r2[7]=2;
      l=ap_msg3_tkip(r2,anonce,ap_ptk,m3); }
    l2=inject_eapol(h,aa,spa,m3,l,out);
    if(l2<=0){ L("FAIL: no msg4\r\n"); return 0; }
    L("msg4 len="); LX((DWORD)l2); L(" (pairwise key installed)\r\n");
    /* group-key handshake -> response  (THIS triggers the 32-byte group install_key) */
    L("injecting group msg1 (-> install 32-byte group key)...\r\n");
    for(i=0;i<32;i++) gtk[i]=(u8)(0xC0+i);
    { u8 r3[8]; for(i=0;i<8;i++) r3[i]=replay[i]; r3[7]=3;
      l=ap_group_tkip(r3,ap_ptk,ap_ptk+16,gtk,32,1,gmsg); }
    l2=inject_eapol(h,aa,spa,gmsg,l,out);
    L("group resp len="); LX((DWORD)l2); L("\r\n");
    for(i=0;i<128;i++) qb[i]=0;
    if(DeviceIoControl(h,IOCTL_WLSET_WPA_STATUS,qb,8,qb,sizeof(qb),&br,0)){
        L("WPA_STATUS active="); LX2(qb[0]); L(" done="); LX2(qb[1]); L(" fail="); LX2(qb[2]); L("\r\n"); }
    /* RE-KEY: a second handshake with a DIFFERENT ANonce, as a mixed-mode/roaming AP
     * does.  wlset must re-install the new pairwise key (look for ">>> AP re-keyed")
     * instead of keeping the stale one - that desync was the real-machine loop. */
    L("=== re-key: 2nd handshake, new ANonce (must re-install) ===\r\n");
    for(i=0;i<32;i++) anonce[i]=(u8)(0x50^i);
    { u8 r4[8]; for(i=0;i<8;i++) r4[i]=replay[i]; r4[7]=4; l=ap_msg1_tkip(r4,anonce,m1); }
    l2=inject_eapol(h,aa,spa,m1,l,out);
    if(l2>0){
        wpa_ptk(pmk,aa,spa,anonce,out+EK_NONCE,ap_ptk,64);
        { u8 r5[8]; for(i=0;i<8;i++) r5[i]=replay[i]; r5[7]=5; l=ap_msg3_tkip(r5,anonce,ap_ptk,m3); }
        l2=inject_eapol(h,aa,spa,m3,l,out);
        L("re-key msg4 len="); LX((DWORD)l2); L(" (kernel log should show re-install)\r\n");
    }
    L("*** TKIP INJECT TEST SURVIVED (no crash) ***\r\n");
    return 1;
}

static int wpa_handshake_test(HANDLE h){
    u8 pmk[32],aa[6],spa[6],anonce[32],replay[8],gtk[16],ap_ptk[48];
    u8 m1[256],m2[256],m3[256],out[256];
    BYTE qb[128]; DWORD br=0; int i,l1,l2,l3,l4;

    /* STA MAC (SPA) via wlset QUERY so both sides agree byte-for-byte.
     * QUERY_OID returns {oid@0, bytesWritten@4, data@8}; OID_802_3_CURRENT_ADDRESS
     * data is 6 RAW MAC bytes at qb+8 (no length prefix, unlike NDIS_802_11_SSID). */
    for(i=0;i<128;i++) qb[i]=0;
    *(DWORD*)qb=OID_802_3_CURRENT_ADDRESS; *(DWORD*)(qb+4)=0;
    if(DeviceIoControl(h,IOCTL_WLSET_QUERY_OID,qb,8,qb,sizeof(qb),&br,0) && *(DWORD*)(qb+4)>=6)
        for(i=0;i<6;i++) spa[i]=qb[8+i];
    else { for(i=0;i<6;i++) spa[i]=0; spa[0]=0x02;spa[2]=0x5A;spa[3]=0x11;spa[4]=0x22;spa[5]=0x33; }
    L("STA MAC="); for(i=0;i<6;i++) LX2(spa[i]); L("\r\n");

    for(i=0;i<6;i++) aa[i]=0; aa[0]=0x02; aa[5]=0x01;   /* BSSID of HOME-5A2C */
    pbkdf2_sha1((const u8*)"testpass",8,(const u8*)"HOME-5A2C",9,4096,pmk,32);

    /* arm the supplicant: PMK || AP MAC */
    for(i=0;i<128;i++) qb[i]=0;
    *(DWORD*)qb=0; *(DWORD*)(qb+4)=38;
    for(i=0;i<32;i++) qb[8+i]=pmk[i];
    for(i=0;i<6;i++) qb[8+32+i]=aa[i];
    if(!DeviceIoControl(h,IOCTL_WLSET_WPA_START,qb,8+38,qb,sizeof(qb),&br,0)){ L("WPA_START FAIL\r\n"); return 0; }
    L("WPA_START ok\r\n");

    /* msg1 -> msg2 */
    for(i=0;i<32;i++) anonce[i]=(u8)(0xC0^i^(spa[5]<<1));
    for(i=0;i<8;i++) replay[i]=0; replay[7]=1;
    l1=ap_msg1(replay,anonce,m1);
    l2=inject_eapol(h,aa,spa,m1,l1,out);
    if(l2<=0){ L("FAIL: no msg2 returned\r\n"); return 0; }
    for(i=0;i<l2;i++) m2[i]=out[i];
    L("msg2 len="); LX((DWORD)l2); L("\r\n");
    wpa_ptk(pmk,aa,spa,anonce,m2+EK_NONCE,ap_ptk,48);
    if(!ap_verify_mic(ap_ptk,m2,l2)){ L("FAIL: msg2 MIC bad\r\n"); return 0; }
    L("msg2 MIC ok\r\n");

    /* msg3 (install GTK) -> msg4 */
    for(i=0;i<16;i++) gtk[i]=(u8)(0xE0+i);
    { u8 r2[8]; for(i=0;i<8;i++) r2[i]=replay[i]; r2[7]=2;
      l3=ap_msg3(r2,anonce,ap_ptk,ap_ptk+16,gtk,16,1,m3); }
    l4=inject_eapol(h,aa,spa,m3,l3,out);
    if(l4<=0){ L("FAIL: no msg4 returned\r\n"); return 0; }
    L("msg4 len="); LX((DWORD)l4); L("\r\n");
    if(!ap_verify_mic(ap_ptk,out,l4)){ L("FAIL: msg4 MIC bad\r\n"); return 0; }
    L("msg4 MIC ok\r\n");

    /* status: expect done=1 */
    for(i=0;i<128;i++) qb[i]=0; *(DWORD*)qb=0; *(DWORD*)(qb+4)=0;
    if(DeviceIoControl(h,IOCTL_WLSET_WPA_STATUS,qb,8,qb,sizeof(qb),&br,0)){
        L("WPA_STATUS active="); LX2(qb[0]); L(" done="); LX2(qb[1]);
        L(" fail="); LX2(qb[2]); L(" state="); LX2(qb[3]); L("\r\n");
        if(qb[1]!=1){ L("FAIL: handshake not marked done\r\n"); return 0; }
    }
    L("*** 4-WAY HANDSHAKE PASSED (in kernel, on Windows 2000) ***\r\n");
    return 1;
}

/* OVER-THE-AIR test: no inject. Arm the supplicant, associate to the WPA2 demo
 * network, and let vwifi (the AP) run the 4-way handshake through NDIS. We only
 * arm + associate + poll -- the frames fly between the two drivers on their own. */
static int wpa_overair_test(HANDLE h){
    u8 pmk[32],aa[6]; BYTE qb[128]; DWORD br=0; int i,t;
    for(i=0;i<6;i++) aa[i]=0; aa[0]=0x02; aa[5]=0x01;      /* BSSID of HOME-5A2C */
    /* PMK from the AP's demo passphrase + SSID (must match vwifi's VWIFI_AP_PASSPHRASE) */
    pbkdf2_sha1((const u8*)"wifiwizard",10,(const u8*)"HOME-5A2C",9,4096,pmk,32);
    for(i=0;i<128;i++) qb[i]=0;
    *(DWORD*)qb=0; *(DWORD*)(qb+4)=38;
    for(i=0;i<32;i++) qb[8+i]=pmk[i];
    for(i=0;i<6;i++) qb[8+32+i]=aa[i];
    if(!DeviceIoControl(h,IOCTL_WLSET_WPA_START,qb,8+38,qb,sizeof(qb),&br,0)){ L("WPA_START FAIL\r\n"); return 0; }
    L("armed supplicant; associating...\r\n");
    /* auth=WPA2PSK(7) so vwifi's AP triggers the handshake on SSID set */
    { BYTE b[64]; for(i=0;i<64;i++) b[i]=0; *(DWORD*)b=0x0d010118u; *(DWORD*)(b+4)=4; *(DWORD*)(b+8)=7;
      DeviceIoControl(h,IOCTL_WLSET_SET_OID,b,12,b,sizeof(b),&br,0); }
    /* SET SSID=HOME-5A2C -> associate -> AP sends msg1 -> handshake over the air */
    { BYTE b[64]; const char* ss="HOME-5A2C"; int sl=9; for(i=0;i<64;i++) b[i]=0;
      *(DWORD*)b=0x0d010102u; *(DWORD*)(b+4)=4+sl; *(DWORD*)(b+8)=(DWORD)sl;
      for(i=0;i<sl;i++) b[12+i]=(BYTE)ss[i];
      DeviceIoControl(h,IOCTL_WLSET_SET_OID,b,8+4+sl,b,sizeof(b),&br,0); }
    /* poll for the handshake (runs asynchronously between the two drivers) */
    for(t=0;t<50;t++){
        BYTE sb[16]; for(i=0;i<16;i++) sb[i]=0; *(DWORD*)sb=0; *(DWORD*)(sb+4)=0;
        if(DeviceIoControl(h,IOCTL_WLSET_WPA_STATUS,sb,8,sb,sizeof(sb),&br,0)){
            if(sb[1]==1){ L("*** OVER-THE-AIR 4-WAY HANDSHAKE COMPLETE ***\r\n"); return 1; }
            if(sb[2]==1){ L("over-the-air handshake FAILED (wrong key?)\r\n"); return 0; }
        }
        Sleep(100);
    }
    L("over-the-air handshake TIMEOUT\r\n");
    return 0;
}

static int g_testpass;
void __stdcall start(void){
    HANDLE scm, svc, h; DWORD e;
    WCHAR logPath[MAX_PATH+40], msg[MAX_PATH+160];
    wf_make_data_path(logPath, MAX_PATH+40, L"wltest.txt");
    g_log=CreateFileW(logPath,0x40000000u,3,0,2,0,0);
    L("=== wlset install + smoke test ===\r\n");
    set_no_autoreboot();   /* leave any bugcheck on screen */
    (void)bind_adapter; (void)enable_load_driver_priv; (void)e;

    enable_load_driver_priv();
    h=CreateFileA("\\\\.\\WLSET",GENERIC_RW,3,0,OPEN_EXISTING,0,0);
    if(h!=(HANDLE)-1){ L("driver already loaded -> testing\r\n"); goto test; }

    L("driver not loaded; installing as DEMAND-start\r\n");
    { WCHAR win[MAX_PATH], dst[MAX_PATH+60], src[MAX_PATH+40];
      wf_get_windows_dir(win, MAX_PATH);
      wf_wcscpy(dst, MAX_PATH+60, win);
      wf_wcscat(dst, MAX_PATH+60, L"\\system32\\drivers\\wlset.sys");
      wf_get_module_dir(0, src, MAX_PATH+40);
      if(src[0]) wf_wcscat(src, MAX_PATH+40, L"\\wlset.sys");
      else wf_wcscpy(src, MAX_PATH+40, L"wlset.sys");
      if(CopyFileW(src, dst, 0)) L("driver copied\r\n");
      else { L("CopyFile err="); LX(GetLastError()); L("\r\n"); } }

    scm=OpenSCManagerA(0,0,SC_MANAGER_ALL_ACCESS);
    if(!scm){ L("OpenSCManager FAIL err="); LX(GetLastError()); L("\r\n"); }
    else {
        svc=OpenServiceA(scm,"wlset",SERVICE_ALL_ACCESS);
        if(svc){ DeleteService(svc); CloseServiceHandle(svc); svc=0; }
        /* DEMAND_START(3), no group: load on StartService while vwifi is already up. */
        svc=CreateServiceA(scm,"wlset","WiFi Wizard set helper",SERVICE_ALL_ACCESS,
             SERVICE_KERNEL_DRIVER,SERVICE_DEMAND_START,SERVICE_ERROR_NORMAL,
             "System32\\Drivers\\wlset.sys",0,0,0,0,0);
        if(!svc){ L("CreateService err="); LX(GetLastError()); L("\r\n"); }
        else { L("service created (demand-start)\r\n"); CloseServiceHandle(svc); }
        if(set_linkage()) L("linkage ready\r\n"); else L("linkage: no wireless adapter\r\n");
        CloseServiceHandle(scm);
    }
    L("=== StartService (load) now ===\r\n");
    scm=OpenSCManagerA(0,0,SC_MANAGER_ALL_ACCESS);
    svc=OpenServiceA(scm,"wlset",SERVICE_ALL_ACCESS);
    if(svc){ if(StartServiceA(svc,0,0)) L("StartService ok\r\n");
             else { L("StartService err="); LX(GetLastError()); L("\r\n"); }
             CloseServiceHandle(svc); }
    CloseServiceHandle(scm);
    h=CreateFileA("\\\\.\\WLSET",GENERIC_RW,3,0,OPEN_EXISTING,0,0);
    if(h==(HANDLE)-1){ L("open WLSET after load FAIL err="); LX(GetLastError()); L("\r\n"); goto done; }

test:
    L("opened \\\\.\\WLSET\r\n");
    /* hand-open the wireless adapter (IOCTL_WLSET_BIND -> NdisOpenAdapter) */
    if(!bind_adapter(h)){ L("bind_adapter FAILED (see serial)\r\n"); goto done; }
    L("bind_adapter OK\r\n");
    /* sanity: the kernel OID path through the binding (the NdisRequest 3-arg fix) */
    { BYTE buf[128]; DWORD br=0; int i; for(i=0;i<128;i++) buf[i]=0;
      *(DWORD*)buf=0x00010202u; *(DWORD*)(buf+4)=0;
      L("QUERY PHYS_MEDIUM:");
      if(DeviceIoControl(h,IOCTL_WLSET_QUERY_OID,buf,8,buf,sizeof(buf),&br,0)){
          L(" ok val="); LX(*(DWORD*)(buf+8)); L("\r\n"); }
      else { L(" FAIL err="); LX(GetLastError()); L("\r\n"); } }
    /* FIRST: the WPA/TKIP path (the user's real-card scenario), via RX_INJECT.
     * vwifi only speaks CCMP, so this is the only way to exercise the version-1
     * 32-byte-key install + group-key handshake that crashes on the real machine. */
    L("--- WPA/TKIP (ver 1) via inject - reproduces the real card ---\r\n");
    (void)wpa_tkip_inject_test(h);
    (void)wpa_handshake_test;
    /* THEN: the full WPA2 4-way handshake, OVER THE AIR: vwifi plays the access
     * point and the frames fly between the two drivers through NDIS -- no inject. */
    L("--- WPA2 4-way handshake (OVER THE AIR, vwifi = AP) ---\r\n");
    g_testpass = wpa_overair_test(h);
    L(g_testpass ? "OVER-THE-AIR TEST: PASS\r\n" : "OVER-THE-AIR TEST: FAIL\r\n");
    CloseHandle(h);
done:
    L("=== done ===\r\n");
    if(g_log&&g_log!=(HANDLE)-1) CloseHandle(g_log);
    wf_wcscpy(msg, MAX_PATH+160, g_testpass
        ? L"WPA2 handshake OVER THE AIR: PASS.\nvwifi (AP) <-> wlset (STA) authenticated.\nSee "
        : L"wlset test done (over-the-air handshake not confirmed).\nSee ");
    wf_wcscat(msg, MAX_PATH+160, logPath);
    MessageBoxW(0, msg, L"WiFi Wizard", 0x40);
    ExitProcess(0);
}
