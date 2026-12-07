/* ndisq2.exe - WiFi diagnostic for the real adapter. Writes <Desktop>\wifidiag.txt
 * (or %TEMP%\wifidiag.txt). */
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
APIimp int    WINAPI MessageBoxW(HWND,LPCWSTR,LPCWSTR,UINT);

#define QGS 0x00170002u
#define HKLM ((HKEY)0x80000002)
#define KEY_RD 0x20019u

static HANDLE g_f;
static void W(const char*s){int n=0;while(s[n])n++;DWORD w;if(g_f&&g_f!=(HANDLE)-1)WriteFile(g_f,s,n,&w,0);}
static void WB(const void*p,int n){DWORD w;if(g_f&&g_f!=(HANDLE)-1)WriteFile(g_f,p,(DWORD)n,&w,0);}
static const char HX[]="0123456789abcdef";
static void Wx(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]=HX[v&0xF];v>>=4;}b[10]=0;W(b);}
static void Wd(LONG v){char b[16];int i=15,neg=0;unsigned u;b[15]=0;if(v<0){neg=1;u=(unsigned)(-v);}else u=(unsigned)v;
    if(!u){W("0");return;}while(u&&i>0){b[--i]=(char)('0'+u%10);u/=10;}if(neg&&i>0)b[--i]='-';W(b+i);}
/* hex-dump buf to the file, 16 bytes/line with offset */
static void dump(const BYTE*b,DWORD n){DWORD o;for(o=0;o<n;o+=16){int i;char line[80];int p=0;
    DWORD oo=o;for(i=7;i>=0;i--){line[p+i]=HX[oo&0xF];oo>>=4;}p+=8;line[p++]=' ';line[p++]=' ';
    for(i=0;i<16;i++){if(o+(DWORD)i<n){line[p++]=HX[(b[o+i]>>4)&0xF];line[p++]=HX[b[o+i]&0xF];}else{line[p++]=' ';line[p++]=' ';}line[p++]=' ';}
    line[p++]=' ';for(i=0;i<16;i++){BYTE c=(o+(DWORD)i<n)?b[o+i]:' ';line[p++]=(c>=32&&c<127)?(char)c:'.';}
    line[p++]='\r';line[p++]='\n';WB(line,p);} }

static BYTE g_buf[16384];
/* query one OID, log name + byte-count + a short hex of the value */
static void q(HANDLE h,const char*nm,DWORD oid,int showbytes){
    DWORD br=0;int ok;W("  ");W(nm);W(" ("); Wx(oid); W(") = ");
    ok=DeviceIoControl(h,QGS,&oid,4,g_buf,sizeof(g_buf),&br,0);
    if(!ok){W("FAIL err=");Wx(GetLastError());W("\r\n");return;}
    W("len=");Wd((LONG)br);W("  ");
    { DWORD k;int m=(int)br;if(showbytes&&m>showbytes)m=showbytes;
      for(k=0;k<(DWORD)m;k++){W((const char[]){HX[(g_buf[k]>>4)&0xF],0});W((const char[]){HX[g_buf[k]&0xF],0});W(" ");} }
    W("\r\n");
}
/* same, but also decode as an NDIS_802_11_SSID (len@0, chars@4) */
static void w_ssid_utf8(const BYTE* src, DWORD sl){
    WCHAR w[40]; char u[128]; int wn, un;
    if(sl > 32) sl = 32;
    wn = wf_bytes_to_wide((const char*)src, (int)sl, w, 40);
    un = wf_wide_to_utf8(w, wn, u, sizeof(u));
    if(un > 0) WB(u, un);
}
static void qssid(HANDLE h,const char*nm,DWORD oid){
    DWORD br=0;W("  ");W(nm);W(" (");Wx(oid);W(") = ");
    if(!DeviceIoControl(h,QGS,&oid,4,g_buf,sizeof(g_buf),&br,0)){W("FAIL err=");Wx(GetLastError());W("\r\n");return;}
    { DWORD sl=*(DWORD*)g_buf;W("len=");Wd((LONG)br);W(" ssidlen=");Wd((LONG)sl);W(" \"");
      if(sl<=32) w_ssid_utf8(g_buf+4, sl);
      W("\"\r\n"); }
}

void __stdcall start(void){
    HKEY k; char name[300]; DWORD idx, nl; int found=0;
    WCHAR dir[MAX_PATH], outPath[MAX_PATH+40], msg[MAX_PATH+96];
    wf_get_writable_log_dir(dir, MAX_PATH, 1);
    wf_wcscpy(outPath, MAX_PATH+40, dir);
    wf_wcscat(outPath, MAX_PATH+40, L"\\wifidiag.txt");
    g_f=CreateFileW(outPath,0x40000000u,3,0,2,0,0);
    if(g_f==(HANDLE)-1){
        wf_get_temp_file_path(outPath, MAX_PATH+40, L"wifidiag.txt");
        g_f=CreateFileW(outPath,0x40000000u,3,0,2,0,0);
    }
    W("=== WiFi Wizard adapter diagnostic ===\r\n");
    if(RegOpenKeyExA(HKLM,"SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",0,KEY_RD,&k)!=0){
        W("RegOpen net class FAIL\r\n"); goto done; }
    for(idx=0;;idx++){
        char dev[320];int i,j;HANDLE h;DWORD oid,br,pm;
        nl=sizeof(name);
        if(RegEnumKeyExA(k,idx,name,&nl,0,0,0,0)!=0) break;
        if(name[0]!='{') continue;
        j=0;dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++)dev[j++]=name[i];dev[j]=0;
        h=CreateFileA(dev,0xC0000000u,3,0,3,0,0);
        if(h==(HANDLE)-1) continue;
        oid=0x00010202u;pm=0;br=0;                 /* OID_GEN_PHYSICAL_MEDIUM */
        if(!DeviceIoControl(h,QGS,&oid,4,&pm,4,&br,0)||pm!=1){CloseHandle(h);continue;}
        found=1;
        W("\r\n--- wireless adapter ");W(name);W(" ---\r\n");
        W("ASSOCIATION / STATE:\r\n");
        q(h,"MEDIA_CONNECT_STATUS",0x00010114u,4);  /* 0=connected 1=disconnected */
        qssid(h,"802_11_SSID        ",0x0D010102u); /* CORRECT SSID oid */
        q(h,"802_11_BSSID        ",0x0D010101u,6);
        q(h,"802_11_INFRA_MODE   ",0x0D010108u,4);  /* 0=adhoc 1=infra 2=auto */
        q(h,"802_11_AUTH_MODE    ",0x0D010118u,4);  /* 0 open 1 shared 3/4 WPA 6/7 WPA2 */
        q(h,"802_11_ENCRYPTION   ",0x0D01011Bu,4);  /* 1 off 0 WEP 4 TKIP 6 AES */
        q(h,"802_11_NET_TYPE_USE ",0x0D010204u,4);
        q(h,"GEN_LINK_SPEED      ",0x00010107u,4);
        q(h,"802_11_RSSI         ",0x0D010206u,4);
        q(h,"802_11_CAPABILITY   ",0x0D010122u,16); /* WPA2/WPA support flags */
        /* supported OID list: which association/key SET OIDs the driver implements
         * (OID_802_11_SSID/ADD_KEY/ADD_WEP/BSSID_LIST_SCAN) -> the real-connect path */
        { DWORD oid2=0x00010101u,br2=0;                /* OID_GEN_SUPPORTED_LIST */
          W("\r\nOID_GEN_SUPPORTED_LIST (OIDs the driver implements):\r\n");
          if(DeviceIoControl(h,QGS,&oid2,4,g_buf,sizeof(g_buf),&br2,0)){
              DWORD cnt=br2/4,ci;W("  count=");Wd((LONG)cnt);W("\r\n  ");
              for(ci=0;ci<cnt;ci++){Wx(((DWORD*)g_buf)[ci]);W((ci%8==7)?"\r\n  ":" ");}
              W("\r\n");
          } else { W("  FAIL err=");Wx(GetLastError());W("\r\n"); } }
        /* full BSSID list hex dump */
        oid=0x0D010217u;br=0;
        W("\r\nOID_802_11_BSSID_LIST raw (hex): ");
        if(DeviceIoControl(h,QGS,&oid,4,g_buf,sizeof(g_buf),&br,0)){
            W("len=");Wd((LONG)br);W(" nItems=");Wd((LONG)*(DWORD*)g_buf);W("\r\n");
            dump(g_buf,br>4096?4096:br);
            /* this port's parse: SSID + detected security per entry */
            W("\r\nPARSED (SSID / security as the key dialog will see it):\r\n");
            { DWORD n=*(DWORD*)g_buf,ii,off=4;
              for(ii=0;ii<n && off+104<=br;ii++){BYTE*e=g_buf+off;DWORD elen=*(DWORD*)(e+0);
                DWORD sl=*(DWORD*)(e+12),priv=*(DWORD*)(e+48),iel=0;BYTE*ie=0;
                W("  [");if(sl>32)sl=32;w_ssid_utf8(e+16, sl);W("] ");
                if(off+116<=br&&elen>=116){iel=*(DWORD*)(e+112);if(iel>=12&&116+iel<=elen&&off+116+iel<=br)ie=e+116;}
                if(ie){ULONG caps=ie[10]|(ie[11]<<8);DWORD p=12;int wpa2=0,wpa=0;
                    while(p+2<=iel){BYTE id=ie[p],ln=ie[p+1];DWORD d=p+2;if(d+ln>iel)break;
                        if(id==48)wpa2=1;else if(id==221&&ln>=4&&ie[d]==0&&ie[d+1]==0x50&&ie[d+2]==0xf2&&ie[d+3]==1)wpa=1;p=d+ln;}
                    W("IEs: ");if(wpa2)W("WPA2");else if(wpa)W("WPA");else if(caps&0x10)W("WEP");else W("OPEN");
                    W(" (caps=");Wx(caps);W(" IElen=");Wd((LONG)iel);W(")");
                }else{W("no IEs (basic entry) priv=");Wd((LONG)priv);}
                W("\r\n");
                if(elen>=104&&elen<8192)off+=elen;else off+=104;}
            }
        } else { W("FAIL err=");Wx(GetLastError());W("\r\n"); }
        CloseHandle(h);
        break;
    }
    RegCloseKey(k);
done:
    if(!found) W("\r\nNO wireless adapter found (OID_GEN_PHYSICAL_MEDIUM != WirelessLan)\r\n");
    W("\r\n=== end ===\r\n");
    if(g_f&&g_f!=(HANDLE)-1) CloseHandle(g_f);
    wf_wcscpy(msg, MAX_PATH+96, L"Diagnostic written to:\n");
    wf_wcscat(msg, MAX_PATH+96, outPath);
    wf_wcscat(msg, MAX_PATH+96, L"\nPlease send that file.");
    MessageBoxW(0,msg,L"WiFi Wizard Diagnostic",0x40);
    ExitProcess(0);
}
