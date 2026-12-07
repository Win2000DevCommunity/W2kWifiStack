/* wzx.dll - wzcsapi shim.
 *
 * Provides a SYNTHETIC Wireless Zero Config backend so the ported XP wireless UI
 * (wzcdlg's wizard, netshell's "Choose a wireless network" window) shows a live
 * network list and supports connect, WITHOUT a real radio or the W2K WZC service
 * managing an adapter. WZCQueryInterface returns a controllable BSS list;
 * WZCSetInterface accepts a connect and flips the interface to "connected".
 *
 * Also keeps the XP-only helper exports wzcdlg/netshell need, and the resource
 * module loaders. The EAP/802.1X entry points are forwarded to the real W2K
 * wzcsapi via the .def (not used by the WEP/WPA-PSK paths the UI exercises).
 */
#define WZX_BUILD_DLL
#include "../sdk/wlwzc.h"
#include "../sdk/wxpath.h"
#include "../../driver/vwioctl.h"   /* shared \\.\VWIFI control-device ABI */

/* ---- RPC stub allocator (wzcdlg/netshell import these by ordinal 60/61) ---- */
PVOID WINAPI MIDL_user_allocate(DWORD n){ return HeapAlloc(GetProcessHeap(), 0, n?n:1); }
VOID  WINAPI MIDL_user_free(PVOID p){ if(p) HeapFree(GetProcessHeap(), 0, p); }

/* ---- diagnostic logging (in shared DataDir, no hardcoded C:\van) ---- */
APIimp HANDLE WINAPI CreateFileA(LPCSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI WriteFile(HANDLE,const void*,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp BOOL   WINAPI CreateDirectoryA(LPCSTR,PVOID);
APIimp BOOL   WINAPI CloseHandle(HANDLE);
APIimp BOOL   WINAPI DeleteFileA(LPCSTR);
APIimp BOOL   WINAPI DeleteFileW(LPCWSTR);
APIimp BOOL   WINAPI DeviceIoControl(HANDLE,DWORD,PVOID,DWORD,PVOID,DWORD,LPDWORD,PVOID);
APIimp DWORD  WINAPI GetLastError(void);
APIimp VOID   WINAPI Sleep(DWORD);
APIimp DWORD  WINAPI GetTickCount(void);
static int dsl(const char*s){int n=0;while(s[n])n++;return n;}
static void dlog(const char*s){ WCHAR p[MAX_PATH+40]; HANDLE h; wf_make_data_path(p,MAX_PATH+40,L"wzx.log"); h=CreateFileW(p,4,3,0,4,0,0); if(h!=(HANDLE)-1){DWORD w;WriteFile(h,s,dsl(s),&w,0);CloseHandle(h);} }
static void dhex(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;dlog(b);}
static void dhexb(const unsigned char* p, int n){ int i; char b[4]; for(i=0;i<n;i++){ b[0]="0123456789abcdef"[(p[i]>>4)&0xF]; b[1]="0123456789abcdef"[p[i]&0xF]; b[2]=' '; b[3]=0; dlog(b); } }

/* wzcdlg can deliver the network key through a different field (preferred-list
 * config, or a separate WZCSetInterface call) than the one the connect reads.
 * Remember every key we see, by SSID, so the connect can recover it. */
static struct { char ssid[33]; DWORD klen; unsigned char key[64]; } g_keys[8];
static int g_nkeys;
static unsigned char g_targetSsid[36];
static int g_targetSsidLen = 0;

/* ---- persistent profiles (XP keeps these in the registry; we keep an equivalent
 * machine-wide file in shared DataDir so the key survives a reboot). */
static int g_pstore_loading = 0;
static unsigned char pobf(unsigned char b, int j){ return (unsigned char)(b ^ (0xA5 + j*0x1B)); }
static void pstore_save(void){
    WCHAR ppath[MAX_PATH+40];
    HANDLE f; DWORD w; unsigned char buf[810]; int p=0,i,j;
    if(g_pstore_loading) return;                 /* don't rewrite while loading */
    buf[p++]=(unsigned char)g_nkeys;
    for(i=0;i<g_nkeys && i<8;i++){
        for(j=0;j<33;j++) buf[p++]=(unsigned char)g_keys[i].ssid[j];
        buf[p++]=(unsigned char)(g_keys[i].klen & 0xFF);
        for(j=0;j<64;j++) buf[p++]=pobf((j<(int)g_keys[i].klen)?g_keys[i].key[j]:0, j);
    }
    wf_make_data_path(ppath, MAX_PATH+40, L"profiles.dat");
    f=CreateFileW(ppath, 0x40000000u, 0, 0, 2 /*CREATE_ALWAYS*/, 0, 0);
    if(f!=(HANDLE)-1){ WriteFile(f, buf, (DWORD)p, &w, 0); CloseHandle(f); }
}
static void cache_key(const unsigned char* ssid, int sl, const unsigned char* key, DWORD klen){
    int i,j; if(sl<=0||sl>32||klen==0||klen>64) return;
    for(i=0;i<g_nkeys;i++){ int m=1; for(j=0;j<sl;j++) if(g_keys[i].ssid[j]!=(char)ssid[j]){m=0;break;}
        if(m && g_keys[i].ssid[sl]==0){ g_keys[i].klen=klen; for(j=0;j<(int)klen;j++) g_keys[i].key[j]=key[j]; pstore_save(); return; } }
    if(g_nkeys>=8) return; i=g_nkeys++;
    for(j=0;j<sl;j++) g_keys[i].ssid[j]=(char)ssid[j]; g_keys[i].ssid[sl]=0;
    g_keys[i].klen=klen; for(j=0;j<(int)klen;j++) g_keys[i].key[j]=key[j];
    pstore_save();
}
static DWORD lookup_key(const unsigned char* ssid, int sl, unsigned char* out){
    int i,j; for(i=0;i<g_nkeys;i++){ int m=(sl>0&&sl<=32); for(j=0;j<sl&&m;j++) if(g_keys[i].ssid[j]!=(char)ssid[j]) m=0;
        if(m && g_keys[i].ssid[sl]==0){ for(j=0;j<(int)g_keys[i].klen;j++) out[j]=g_keys[i].key[j]; return g_keys[i].klen; } }
    return 0;
}
/* Load the saved profiles back into g_keys[] once, at startup. g_pstore_loading
 * stops cache_key from re-writing the file while we replay it into memory. */
static void pstore_load(void){
    WCHAR ppath[MAX_PATH+40];
    HANDLE f; DWORD r=0; unsigned char buf[810]; int n,i,j,p=0;
    wf_make_data_path(ppath, MAX_PATH+40, L"profiles.dat");
    f=CreateFileW(ppath, 0x80000000u, 1 /*share read*/, 0, 3 /*OPEN_EXISTING*/, 0, 0);
    if(f==(HANDLE)-1) return;
    if(!ReadFile(f, buf, sizeof(buf), &r, 0)){ CloseHandle(f); return; }
    CloseHandle(f);
    if(r<1) return;
    n=buf[p++]; if(n<0||n>8) return;
    g_pstore_loading=1;
    for(i=0;i<n;i++){
        char ss[33]; unsigned char kk[64]; DWORD kl;
        if((DWORD)(p+33+1+64) > r) break;
        for(j=0;j<33;j++) ss[j]=(char)buf[p++];
        ss[32]=0;
        kl=buf[p++]; if(kl>64) kl=64;
        for(j=0;j<64;j++) kk[j]=pobf(buf[p++], j);
        { int sl=0; while(sl<32 && ss[sl]) sl++;
          if(sl>0 && kl>0) cache_key((const unsigned char*)ss, sl, kk, kl); }
    }
    g_pstore_loading=0;
}
static void set_target_ssid(const unsigned char* ssid, int sl){
    int i;
    if(!ssid || sl<=0){ g_targetSsidLen = 0; return; }
    if(sl > 32) sl = 32;
    for(i=0; i<sl; i++) g_targetSsid[i] = ssid[i];
    g_targetSsid[sl] = 0;
    g_targetSsidLen = sl;
}
/* Exported so the VAN watcher (same process, it hosts wzcdlg + us) can hand us the
 * WPA passphrase it reads straight from the key dialog's edit control -- the XP
 * dialog keeps that key to itself and never passes it through the WZC config, so
 * this side channel is how the handshake gets the password the user typed. */
void WINAPI WzxStashKey(const char* ssid, int sl, const unsigned char* key, int kl){
    cache_key((const unsigned char*)ssid, sl, key, (DWORD)kl);
    set_target_ssid((const unsigned char*)ssid, sl);
    dlog("\r\nWzxStashKey sl="); dhex((DWORD)sl); dlog(" kl="); dhex((DWORD)kl);
}
int WINAPI WzxGetTargetSsid(unsigned char* out, int cap){
    int i, n = g_targetSsidLen;
    if(n <= 0 || n > 32) return 0;
    if(out && cap > 0){
        if(n > cap) n = cap;
        for(i=0; i<n; i++) out[i] = g_targetSsid[i];
    }
    return g_targetSsidLen;
}

static void zero(void* p, DWORD n){ BYTE* b=(BYTE*)p; while(n--) *b++=0; }
static void bcopy_(void* d, const void* s, DWORD n){ BYTE* a=(BYTE*)d; const BYTE* b=(const BYTE*)s; while(n--) *a++=*b++; }
static int slen(const char* s){ int n=0; while(s[n]) n++; return n; }

/* ---- the REAL airwaves: mirrored live from the vwifi driver --------------- */
/* No hard-coded network list here any more. g_nets[] is refreshed from the
 * vwifi NDIS miniport through its \\.\VWIFI control device, so the list the VAN
 * shows, the security it classifies, and the association state are all the
 * DRIVER's - one source of truth. The VAN reads two fields to classify:
 *   enc  (Ndis802_11*EncryptionStatus): 1=open, 0=WEP, 4=TKIP(WPA), 6=AES(WPA2)
 *   auth (Ndis802_11AuthenticationMode): 0=Open 1=Shared 3/4=WPA(-PSK) 6/7=WPA2(-PSK) */
static struct { char ssid[33]; ULONG enc; LONG rssi; ULONG auth; UCHAR bssid[6]; ULONG channel; }
    g_nets[VWIFI_IOCTL_MAXNET];
static int g_nnets     = 0;
#define NNETS g_nnets

/* current association state (read back from the driver) */
static int g_connected = 0;
static int g_connIdx   = -1;
static char g_lastAssocSsid[33] = {0};  /* last SSID the card reported joined, so a
                                         * mid-scan empty read can still name the link */

/* ======================= REAL-ADAPTER SCAN (standard NDIS) ==================
 * W2K lets user mode query an adapter directly: open its \\.\{GUID} device and
 * DeviceIoControl(IOCTL_NDIS_QUERY_GLOBAL_STATS, oid). This is the SAME call a
 * real Wi-Fi card answers and that vwifi answers in the VM, so one code path
 * scans the virtual test adapter here and a real adapter on the user's machine.
 * We enumerate net adapters from the registry, pick the wireless one
 * (OID_GEN_PHYSICAL_MEDIUM == NdisPhysicalMediumWirelessLan), and read its
 * OID_802_11_BSSID_LIST (the live scan) + OID_802_11_SSID (current association). */
APIimp LONG WINAPI RegOpenKeyExA(HKEY,LPCSTR,DWORD,DWORD,PHKEY);
APIimp LONG WINAPI RegEnumKeyExA(HKEY,DWORD,LPSTR,LPDWORD,LPDWORD,LPSTR,LPDWORD,PVOID);
APIimp LONG WINAPI RegCloseKey(HKEY);
#define IOCTL_NDIS_QUERY_GLOBAL_STATS 0x00170002u
#define NDISOID_PHYSICAL_MEDIUM 0x00010202u
#define NDISOID_80211_SSID      0x0D010102u
#define NDISOID_80211_BSSIDLIST 0x0D010217u
#define HKEY_LM ((HKEY)0x80000002)
#define KEY_RD  0x20019u
static BYTE g_scanbuf[16384];

/* classify a network's security from its beacon/probe information elements.
 * ie -> NDIS_802_11_FIXED_IEs: Timestamp[8], BeaconInterval(2), Capabilities(2),
 * then variable IEs { id(1), len(1), data[len] }.  RSN IE (id 48) => WPA2;
 * vendor IE 221 with OUI 00:50:F2 type 1 => WPA; else Privacy bit => WEP; else open.
 * Sets *penc (6=AES/WPA2, 4=TKIP/WPA, 0=WEP, 1=open) and *pauth (7/4=PSK, 6/3=802.1X,
 * 1=shared/WEP, 0=open) so the key dialog asks for + validates the RIGHT key type. */
static void classify_security(BYTE* ie, DWORD ielen, ULONG* penc, ULONG* pauth){
    ULONG caps; DWORD p; int wpa2=0, wpa=0, psk2=0, pskw=0;
    if(ielen < 12){ *penc = 1; *pauth = 0; return; }          /* no fixed IEs -> treat open */
    caps = (ULONG)ie[10] | ((ULONG)ie[11] << 8);              /* capability info */
    p = 12;
    while(p + 2 <= ielen){
        BYTE id = ie[p], ln = ie[p+1]; DWORD d = p + 2;
        if(d + ln > ielen) break;
        if(id == 48 && ln >= 2){                              /* RSN IE -> WPA2 */
            wpa2 = 1;
            { DWORD q = d + 2 + 4;                             /* skip version + group cipher */
              if(q + 2 <= d + ln){ int pc = ie[q] | (ie[q+1] << 8); q += 2 + 4*(DWORD)pc;
                if(q + 2 <= d + ln){ int ac = ie[q] | (ie[q+1] << 8); int a; q += 2;
                  for(a=0; a<ac && q+4 <= d+ln; a++, q+=4)
                    if(ie[q]==0x00 && ie[q+1]==0x0f && ie[q+2]==0xac && ie[q+3]==0x02) psk2=1; } } }
        } else if(id == 221 && ln >= 4 &&
                  ie[d]==0x00 && ie[d+1]==0x50 && ie[d+2]==0xf2 && ie[d+3]==0x01){ /* WPA IE */
            wpa = 1;
            { DWORD q = d + 4 + 2 + 4;                         /* skip oui + version + group */
              if(q + 2 <= d + ln){ int pc = ie[q] | (ie[q+1] << 8); q += 2 + 4*(DWORD)pc;
                if(q + 2 <= d + ln){ int ac = ie[q] | (ie[q+1] << 8); int a; q += 2;
                  for(a=0; a<ac && q+4 <= d+ln; a++, q+=4)
                    if(ie[q]==0x00 && ie[q+1]==0x50 && ie[q+2]==0xf2 && ie[q+3]==0x02) pskw=1; } } }
        }
        p = d + ln;
    }
    if(wpa2){ *penc = 6; *pauth = psk2 ? 7 : 6; }             /* WPA2 (PSK / 802.1X) */
    else if(wpa){ *penc = 4; *pauth = pskw ? 4 : 3; }         /* WPA  (PSK / 802.1X) */
    else if(caps & 0x10){ *penc = 0; *pauth = 1; }            /* WEP + shared-key */
    else { *penc = 1; *pauth = 0; }                           /* open */
}

/* parse a raw NDIS_802_11_BSSID_LIST (basic NDIS_WLAN_BSSID entries, 104 bytes each;
 * EX entries carry IELength@104 + IEs@108 - we advance by each entry's Length either way)
 * into g_nets[]. Offsets: Length@0 Mac@4 SsidLen@12 Ssid@16 Privacy@48 Rssi@52 DSConfig@72. */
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
        /* EX entry -> parse the real beacon IEs for WEP/WPA/WPA2; basic entry (or vwifi,
         * which returns no IEs) -> fall back to the Privacy bit (secured=WEP / open).
         * NDIS_WLAN_BSSID_EX uses a 16-byte NDIS_802_11_RATES_EX, so IELength is at +112
         * and the IEs at +116 (NOT +104/+108 which assumes an 8-byte basic rates field). */
        if(off+116 <= len && elen >= 116){
            iel = *(DWORD*)(e+112);
            if(iel >= 12 && 116+iel <= elen && off+116+iel <= len) ie = e+116;
        }
        if(ie) classify_security(ie, iel, &g_nets[i].enc, &g_nets[i].auth);
#ifdef FORCE_WPA2
        else { g_nets[i].enc = priv ? 6 : 1; g_nets[i].auth = priv ? 7 : 0; }  /* TEST ONLY: secured -> WPA2PSK, to exercise the WPA2 connect path on vwifi */
#else
        else { g_nets[i].enc = priv ? 0 : 1; g_nets[i].auth = priv ? 1 : 0; }
#endif
        if(elen>=104 && elen<8192) off += elen; else off += 104;
    }
    g_nnets = (int)n;
}
/* trigger a fresh scan through the wlset kernel helper (fwd decl; defined after
 * the wl_* helpers below, which it reuses). */
static void wlset_trigger_scan(void);
/* set by WZCRefreshInterface so an explicit user "Refresh network list" click
 * always forces a fresh card scan, bypassing the automatic-poll throttle below. */
static int g_forceScan = 0;

/* returns 1 if a wireless adapter was found + scanned via the standard path */
static int ndis_scan(void){
    HKEY k; char name[300]; DWORD idx, nl; int found=0;
    if(RegOpenKeyExA(HKEY_LM,
        "SYSTEM\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}",
        0, KEY_RD, &k) != 0) return 0;
    for(idx=0;;idx++){
        char dev[320]; int i,j; HANDLE h; DWORD oid,br,pm;
        nl=sizeof(name);
        if(RegEnumKeyExA(k, idx, name, &nl, 0,0,0,0) != 0) break;
        if(name[0] != '{') continue;                 /* adapter instance GUIDs only */
        j=0; dev[j++]='\\';dev[j++]='\\';dev[j++]='.';dev[j++]='\\';
        for(i=0;name[i];i++) dev[j++]=name[i]; dev[j]=0;
        h=CreateFileA(dev, 0xC0000000u, 3, 0, 3, 0, 0);
        if(h==(HANDLE)-1) continue;
        oid=NDISOID_PHYSICAL_MEDIUM; pm=0; br=0;
        if(!DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,&pm,4,&br,0) || pm!=1){ CloseHandle(h); continue; }
        found=1;
        dlog("\r\nndis_scan: wireless adapter "); dlog(name);
        /* Are we already associated? Ask the card (OID_802_11_SSID). A scan makes the
         * radio leave the current channel, which DROPS an active link -- that is why
         * clicking Refresh while connected reverted the row to "Automatic". So trigger a
         * scan (OID_802_11_BSSID_LIST_SCAN, the SET OID user mode can't issue, driven
         * through wlset) ONLY when NOT associated; when associated, keep the link and
         * just re-read the cached list. Throttled to once per 5 s otherwise. */
        { int media_conn=0, assoc_now=0; char cur_ssid[33]; int cur_sl=0;
          /* OID_GEN_MEDIA_CONNECT_STATUS is the STABLE "am I connected?" signal: it
           * stays Connected across the brief off-channel scans the card/service run,
           * unlike OID_802_11_SSID which can read EMPTY mid-scan and wrongly flip the
           * VAN to "not connected" -- the exact cause of the status dropping when you
           * returned from the Advanced dialog (the background service scans every ~5s,
           * and a longer dialog gives more chances to land on a bad moment). */
          { DWORD ms=1,mr=0,moid=0x00010114u; /* OID_GEN_MEDIA_CONNECT_STATUS */
            if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&moid,4,&ms,4,&mr,0)) media_conn=(ms==0); }
          { BYTE ab[40]; DWORD ar=0, aoid=NDISOID_80211_SSID;
            if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&aoid,4,ab,sizeof(ab),&ar,0)){
                DWORD cur=*(DWORD*)ab; if(cur>0 && cur<=32){ int k; cur_sl=(int)cur;
                    for(k=0;k<(int)cur;k++) cur_ssid[k]=(char)ab[4+k]; cur_ssid[cur]=0; } } }
          assoc_now = (cur_sl>0) || media_conn;            /* either signal = still joined */
          if(cur_sl>0){ int k; for(k=0;k<=cur_sl;k++) g_lastAssocSsid[k]=cur_ssid[k]; }  /* remember name */
          else if(!media_conn){ g_lastAssocSsid[0]=0; }    /* truly down: forget the name */
          { static DWORD s_lastScan = 0; DWORD now = GetTickCount();
            if(!assoc_now && (g_forceScan || s_lastScan == 0 || (now - s_lastScan) > 5000)){
                wlset_trigger_scan();
                s_lastScan = GetTickCount();
                Sleep(2500);               /* card scans ~1-3 s, then BSSID_LIST is ready */
            }
            g_forceScan = 0;               /* consume an explicit-refresh request either way */
            if(assoc_now) dlog(" [associated (media="); dhex((DWORD)media_conn); dlog(" ssid="); dhex((DWORD)cur_sl); dlog(") -> keep link]");
          }
          oid=NDISOID_80211_BSSIDLIST; br=0;
          if(DeviceIoControl(h,IOCTL_NDIS_QUERY_GLOBAL_STATS,&oid,4,g_scanbuf,sizeof(g_scanbuf),&br,0))
              parse_bssid_list(g_scanbuf, br);
          else { dlog(" BSSIDLIST fail err="); dhex(GetLastError()); }
          /* Report connected from the stable signals above, naming the link from the
           * current SSID, or -- when that read empty during a scan but the media link
           * is still up -- from the remembered SSID. Synthesize a g_nets[] entry if the
           * joined net isn't in the (possibly un-rescanned) list, so g_connIdx is valid. */
          { const char* nm=0; int nl=0;
            if(cur_sl>0){ nm=cur_ssid; nl=cur_sl; }
            else if(media_conn && g_lastAssocSsid[0]){ nm=g_lastAssocSsid; nl=slen(g_lastAssocSsid); }
            if(nm && nl>0){ int jj, hit=-1;
                for(jj=0;jj<g_nnets;jj++){ int n2=slen(g_nets[jj].ssid);
                    if(n2==nl){ int eq=1,kk; for(kk=0;kk<n2;kk++) if(g_nets[jj].ssid[kk]!=nm[kk]){eq=0;break;} if(eq){hit=jj;break;} } }
                if(hit<0 && g_nnets < (int)(sizeof(g_nets)/sizeof(g_nets[0]))){
                    unsigned char kb[64]; int kk, sec; hit=g_nnets++;
                    for(kk=0;kk<nl;kk++) g_nets[hit].ssid[kk]=nm[kk]; g_nets[hit].ssid[nl]=0;
                    sec = (lookup_key((const unsigned char*)nm,nl,kb) > 0);
                    g_nets[hit].enc  = sec ? 4u : 1u;   /* WPA/TKIP if we hold a key, else open */
                    g_nets[hit].auth = sec ? 4u : 0u;
                    g_nets[hit].rssi = -55; g_nets[hit].channel = 0;
                    for(kk=0;kk<6;kk++) g_nets[hit].bssid[kk]=0;
                    dlog(" [assoc -> synth idx="); dhex((DWORD)hit); dlog("]");
                }
                if(hit>=0){ g_connected=1; g_connIdx=hit; } } } }
        CloseHandle(h);
        break;
    }
    RegCloseKey(k);
    return found;
}

/* open the vwifi control device (GENERIC_READ|WRITE, share R|W, OPEN_EXISTING) */
static HANDLE vwx_open(void){
    return CreateFileA("\\\\.\\VWIFI", 0xC0000000u, 3, 0, 3, 0, 0);
}

/* pull the live scan list + association state into g_nets[].
 * PRIMARY: the standard NDIS 802.11 query against whatever wireless adapter is
 * present (real card, or vwifi in the VM). FALLBACK: vwifi's private \\.\VWIFI
 * IOCTL (richer WPA/WPA2 classification for the virtual demo). */
static int vwx_refresh(void){
    HANDLE h; VWIFI_IOCTL_SCAN scan; VWIFI_IOCTL_STATE st; DWORD br; int i;
    g_nnets = 0; g_connected = 0; g_connIdx = -1;
    if(ndis_scan()){
        dlog("\r\nvwx_refresh(ndis): nets="); dhex((DWORD)g_nnets);
        dlog(" conn="); dhex((DWORD)g_connected); dlog(" idx="); dhex((DWORD)g_connIdx);
        return 1;
    }
    h = vwx_open();
    if(h == (HANDLE)-1){ dlog("\r\nvwx_refresh: open \\\\.\\VWIFI FAILED err="); dhex(GetLastError()); return 0; }
    zero(&scan, sizeof(scan));
    if(DeviceIoControl(h, IOCTL_VWIFI_SCAN, 0, 0, &scan, sizeof(scan), &br, 0)){
        int n = (int)scan.Count; if(n > VWIFI_IOCTL_MAXNET) n = VWIFI_IOCTL_MAXNET;
        for(i = 0; i < n; i++){
            VWIFI_IOCTL_NET* s = &scan.Net[i]; int k; int L = (int)s->SsidLen; if(L > 32) L = 32;
            for(k = 0; k < L; k++) g_nets[i].ssid[k] = (char)s->Ssid[k];
            g_nets[i].ssid[L] = 0;
            g_nets[i].enc = s->EncStatus; g_nets[i].rssi = s->Rssi; g_nets[i].auth = s->AuthMode;
            for(k = 0; k < 6; k++) g_nets[i].bssid[k] = s->Bssid[k];
            g_nets[i].channel = s->Channel;
        }
        g_nnets = n;
    } else { dlog("\r\nvwx_refresh: SCAN ioctl failed err="); dhex(GetLastError()); }
    zero(&st, sizeof(st));
    if(DeviceIoControl(h, IOCTL_VWIFI_STATE, 0, 0, &st, sizeof(st), &br, 0)){
        g_connected = st.Connected ? 1 : 0;
        if(st.Connected && st.SsidLen){
            int j; for(j = 0; j < g_nnets; j++){
                int n = slen(g_nets[j].ssid);
                if(n == (int)st.SsidLen){ int k, eq = 1;
                    for(k = 0; k < n; k++) if((BYTE)g_nets[j].ssid[k] != st.Ssid[k]){ eq = 0; break; }
                    if(eq){ g_connIdx = j; break; } }
            }
        }
    }
    CloseHandle(h);
    dlog("\r\nvwx_refresh: nets="); dhex((DWORD)g_nnets); dlog(" conn="); dhex((DWORD)g_connected); dlog(" idx="); dhex((DWORD)g_connIdx);
    return 1;
}

/* drive a connect/disconnect down to the driver */
static void vwx_connect(const BYTE* ssid, int len){
    HANDLE h = vwx_open(); VWIFI_IOCTL_CONNECT c; DWORD br; int k;
    if(h == (HANDLE)-1) return;
    zero(&c, sizeof(c)); c.SsidLen = (ULONG)(len > 32 ? 32 : len);
    for(k = 0; k < (int)c.SsidLen; k++) c.Ssid[k] = ssid[k];
    DeviceIoControl(h, IOCTL_VWIFI_CONNECT, &c, sizeof(c), 0, 0, &br, 0);
    CloseHandle(h);
    dlog("\r\nvwx_connect len="); dhex((DWORD)c.SsidLen);
}
static void vwx_disconnect(void){
    HANDLE h = vwx_open(); DWORD br;
    if(h == (HANDLE)-1) return;
    DeviceIoControl(h, IOCTL_VWIFI_DISCONNECT, 0, 0, 0, 0, &br, 0);
    CloseHandle(h);
    dlog("\r\nvwx_disconnect");
}

/* ===================== standard-NDIS connect via \\.\WLSET =================
 * vwx_connect() above uses vwifi's private control device, which exists only
 * in the VM. The portable connect (real cards AND vwifi) is to SET the 802.11
 * OIDs through the wlset.sys helper: bind the adapter, then infrastructure ->
 * auth mode -> encryption -> key -> SSID (the SSID SET triggers association).
 * One path drives the VM test and real hardware. */
#define WL_IOCTL_SET   0x80102400u   /* CTL_CODE(0x8010,0x900,0,0) */
#define WL_IOCTL_BIND  0x80102408u   /* CTL_CODE(0x8010,0x902,0,0) */
#define WL_IOCTL_WPASTART 0x8010240Cu /* CTL_CODE(0x8010,0x903,0,0): PMK||BSSID -> arm supplicant */
#define WL_IOCTL_WPASTAT  0x80102410u /* CTL_CODE(0x8010,0x904,0,0): {active,done,fail,state} */
#define WL_OID_INFRA   0x0D010108u
#define WL_OID_AUTH    0x0D010118u
#define WL_OID_ENC     0x0D01011Bu
#define WL_OID_ADDWEP  0x0D010113u
#define WL_OID_ADDKEY  0x0D01011Du
#define WL_OID_SSIDSET 0x0D010102u
#define WL_OID_DISASSOC 0x0D010114u    /* OID_802_11_DISASSOCIATE (reset before associating) */
#define WL_OID_BSSIDSET  0x0D010101u   /* OID_802_11_BSSID (associate by AP MAC) */
#define WL_OID_RELOADDEF 0x0D010109u   /* OID_802_11_RELOAD_DEFAULTS (reset card config) */

/* ---- SHA-1 / HMAC-SHA1 / PBKDF2 : WPA/WPA2 PSK passphrase -> 256-bit PMK ---- */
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
/* ensure the helper is bound to the wireless adapter (idempotent in the driver).
 * We confirm wireless in user mode and bind only that one \Device\{GUID}; the
 * driver trusts the caller and never opens any other adapter. */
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
        oid=0x00010202u; pm=0; br=0;                       /* OID_GEN_PHYSICAL_MEDIUM */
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

/* OID_802_11_BSSID_LIST_SCAN (0x0D01011A): a SET OID that tells the card to run a
 * fresh scan. W2K user mode can't SET an 802.11 OID, so we issue it through the
 * bound wlset helper -- the SAME bind the connect path already uses on this card,
 * so no new kernel surface. Asking the card to scan is benign (it scans on its own
 * when idle anyway). We send both the 4-byte ULONG form and the DDK zero-length
 * form so whichever the miniport expects is accepted. Non-fatal if wlset is absent
 * or won't bind -- then the list simply stays empty and the log says why. */
#define WL_OID_BSSID_SCAN 0x0D01011Au
static void wlset_trigger_scan(void){
    HANDLE h = wl_open();
    DWORD dummy = 0;
    if(h == (HANDLE)-1){ dlog("\r\nscan-trigger: no wlset helper"); return; }
    if(!wl_bind(h)){ dlog("\r\nscan-trigger: wlset not bound -> cannot scan"); CloseHandle(h); return; }
    wl_set(h, WL_OID_BSSID_SCAN, &dummy, 4);     /* common ULONG form */
    wl_set(h, WL_OID_BSSID_SCAN, &dummy, 0);     /* DDK zero-length form */
    dlog("\r\nscan-trigger: BSSID_LIST_SCAN issued via wlset");
    CloseHandle(h);
}

/* Associate to the chosen network through the standard OIDs.
 * Returns 1 if the WLSET helper was present (this path handled the connect). */
static int wlset_connect_cfg(PWZC_WLAN_CONFIG c){
    HANDLE h=wl_open(); DWORD v; int sl,i,ni=-1; DWORD authMode,encv;
    /* The user is deliberately connecting -> clear any "do not auto-reconnect" flag so
     * the WiFiWizard service resumes keeping this network connected. */
    { WCHAR np[MAX_PATH+40]; wf_make_data_path(np, MAX_PATH+40, L"noauto.dat"); DeleteFileW(np); }
    if(h==(HANDLE)-1) return 0;                 /* helper not installed -> caller falls back */
    if(!wl_bind(h)){ CloseHandle(h); dlog("\r\nwlset: not bound by NDIS -> fallback"); return 0; }
    sl=(int)c->Ssid.SsidLength; if(sl>32) sl=32;
    /* Use the security the SCAN actually saw for this SSID, NOT wzcdlg's config
     * fields: the VAN sometimes hands auth=WPA(4) and a garbage Privacy for a network
     * that is really WPA2/CCMP, so the card tried WPA/TKIP against a WPA2-only AP and
     * the AP refused the association (MEDIA_DISCONNECT -- the phone-hotspot failure).
     * g_nets[].auth/.enc come straight from the beacon RSN/WPA IEs (classify_security),
     * so matching this SSID to the scan entry gives the cipher the AP really wants. */
    { int j,q; for(j=0;j<g_nnets;j++){ if(slen(g_nets[j].ssid)!=sl) continue;
        for(q=0;q<sl;q++) if(g_nets[j].ssid[q]!=(char)c->Ssid.Ssid[q]) break;
        if(q==sl){ ni=j; break; } } }
    if(ni>=0){ authMode=g_nets[ni].auth; encv=g_nets[ni].enc; }
    else { authMode=c->AuthenticationMode;              /* unknown SSID -> old heuristic */
           if(authMode>=6) encv=6; else if(authMode>=3) encv=4; else encv=c->Privacy; }
    /* Reset the card's 802.11 state before associating -- XP's WZC always disassociates
     * first. Some cards (e.g. the Dell Wireless 1702) otherwise reject the later SSID-set
     * with NDIS_STATUS_NOT_ACCEPTED (0xC0010016) and never associate. Harmless and quick
     * when the card is already idle (the Ralink that works today). */
    { DWORD dz=0; wl_set(h,WL_OID_DISASSOC,&dz,4); Sleep(150); }  /* 4-byte arg; len 0 drew BUFFER_TOO_SHORT on the Dell 1702 */
    v=1;        wl_set(h,WL_OID_INFRA,&v,4);
    v=authMode; wl_set(h,WL_OID_AUTH,&v,4);
    v=encv;     wl_set(h,WL_OID_ENC,&v,4);
    if(c->KeyLength>0 && c->KeyLength<=63){
        /* Choose WPA vs WEP by the AUTH mode, never by Privacy: wzcdlg hands the
         * connect config auth=WPA(2)-PSK but sometimes Privacy=0, which must NOT be
         * misread as WEP. */
        if(authMode>=3){   /* WPA/WPA2-PSK -> arm the 4-way handshake */
            unsigned char pmk[32],wb[64],bssid[6]; DWORD kl=c->KeyLength,br2=0,j; int z;
            /* resolve the AP BSSID: the connect config's MacAddress can be zero, so
             * fall back to the scan entry for this SSID -> our PTK matches the AP's. */
            for(i=0;i<6;i++) bssid[i]=c->MacAddress[i];
            z=1; for(i=0;i<6;i++) if(bssid[i]) z=0;
            if(z){ for(j=0;j<(DWORD)g_nnets;j++){ int m=1,q;
                     for(q=0;q<sl;q++) if(g_nets[j].ssid[q]!=(char)c->Ssid.Ssid[q]){m=0;break;}
                     if(m && g_nets[j].ssid[sl]==0){ for(i=0;i<6;i++) bssid[i]=(unsigned char)g_nets[j].bssid[i]; break; } } }
            /* PMK = PBKDF2(passphrase, SSID); the supplicant derives + installs the
             * real pairwise TK + group GTK from the handshake the AP then runs. */
            if(kl==32){ for(i=0;i<32;i++) pmk[i]=c->KeyMaterial[i]; }
            else pbkdf2_sha1(c->KeyMaterial,(int)kl,c->Ssid.Ssid,sl,4096,pmk,32);
            for(j=0;j<sizeof(wb);j++) wb[j]=0;
            *(DWORD*)wb=0; *(DWORD*)(wb+4)=38;
            for(i=0;i<32;i++) wb[8+i]=pmk[i];
            for(i=0;i<6;i++)  wb[8+32+i]=bssid[i];
            DeviceIoControl(h,WL_IOCTL_WPASTART,wb,8+38,wb,sizeof(wb),&br2,0);
            dlog("\r\nwlset: WPA2 supplicant armed bssid="); dhexb(bssid,6);
        } else {   /* WEP: NDIS_802_11_WEP {Length,KeyIndex,KeyLength,KeyMaterial} */
            unsigned char wep[48]; DWORD kl=c->KeyLength; if(kl>32)kl=32;
            for(i=0;i<48;i++) wep[i]=0;
            *(DWORD*)(wep)=16+kl; *(DWORD*)(wep+4)=0x80000000u; *(DWORD*)(wep+8)=kl;
            for(i=0;i<(int)kl;i++) wep[16+i]=c->KeyMaterial[i];
            wl_set(h,WL_OID_ADDWEP,wep,16+kl);
        }
    }
    { unsigned char sb[40]; for(i=0;i<40;i++) sb[i]=0; *(DWORD*)sb=(DWORD)sl; for(i=0;i<sl;i++) sb[4+i]=c->Ssid.Ssid[i];
      /* Send the FULL 36-byte NDIS_802_11_SSID (4-byte SsidLength + 32-byte Ssid[32]),
       * the same buffer XP's WZC sends. The Dell Wireless 1702 is STRICT about size and
       * rejected the old truncated (4+len) buffer with NDIS_STATUS_BUFFER_TOO_SHORT
       * (0xC0010016) -- so SSID-set failed, it fell back to BSSID-set, associated with no
       * WPA context, and the handshake stalled. The Ralink accepted either size, so its
       * working path is unchanged. Try the full 36-byte form first, then the short form,
       * then the BSSID/reset fallbacks, and trace which (if any) the card accepts. */
      if(!wl_set(h,WL_OID_SSIDSET,sb,36) && !wl_set(h,WL_OID_SSIDSET,sb,4+sl)){
          dlog("\r\n  SSID-set REJECTED by card -> trying alternatives");
          /* 1) associate by BSSID (some Broadcom cards accept this where SSID is refused) */
          if(ni>=0){ unsigned char bm[6]; int q; for(q=0;q<6;q++) bm[q]=(unsigned char)g_nets[ni].bssid[q];
              if(wl_set(h,WL_OID_BSSIDSET,bm,6)) dlog("\r\n  BSSID-set OK"); else dlog("\r\n  BSSID-set rejected"); }
          /* 2) reset the card's config, then retry the SSID */
          { DWORD z=0; if(wl_set(h,WL_OID_RELOADDEF,&z,4)) dlog("\r\n  RELOAD_DEFAULTS OK"); else dlog("\r\n  RELOAD_DEFAULTS rejected"); }
          if(wl_set(h,WL_OID_SSIDSET,sb,36)) dlog("\r\n  SSID-set after reset OK"); else dlog("\r\n  SSID-set after reset still rejected");
      } else dlog("\r\n  SSID-set OK (36-byte NDIS_802_11_SSID)"); }
    CloseHandle(h);
    dlog("\r\nwlset_connect_cfg sl="); dhex((DWORD)sl); dlog(" auth="); dhex(authMode); dlog(" enc="); dhex(encv); dlog(" keyLen="); dhex(c->KeyLength); dlog(" ni="); dhex((DWORD)ni);
    return 1;
}

/* Lightweight xorshift PRNG (seeded from the tick count + stack entropy) used to
 * build a random "disconnect" SSID. Not crypto -- it only has to be unlikely to
 * match any real network, which is exactly what XP's WzcRndGenBuffer is used for
 * here (XP pulls from CryptGenRandom; we don't need that strength for an SSID). */
static DWORD wl_rng(void){
    static DWORD s = 0; static DWORD ctr = 0;
    if(!s) s = GetTickCount() ^ 0x9e3779b9u;
    s ^= (DWORD)(unsigned long)(void*)&ctr;
    s += (++ctr) * 2654435761u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}

/* Disassociate the real card -- XP's "Disconnect", reverse-engineered from XP
 * wzcsvc.dll's DevioSetRandomSsid(). The OLD code cleared the desired SSID to
 * EMPTY (SsidLength=0); on the Ralink/most miniports an empty desired-SSID means
 * "associate to ANY/best network", so the card instantly re-joined the strongest
 * known AP -- the logs showed conn staying 1 right after every disconnect. XP does
 * NOT clear the SSID: it sets OID_802_11_SSID to a 32-byte RANDOM SSID (each byte
 * 1..0xFF, no NULs) so the card hunts for a network that does not exist and stays
 * disconnected, then resets OID_802_11_ENCRYPTION_STATUS to drop the cipher state.
 * We replicate that exact sequence. vwx_disconnect() handles the virtual adapter. */
static int wlset_disconnect(void){
    HANDLE h=wl_open(); DWORD dz=0; int ok=0;
    int ci = g_connIdx, secured = 0;
    if(ci>=0){ unsigned char kt[64]; int n=slen(g_nets[ci].ssid);
               if(lookup_key((const unsigned char*)g_nets[ci].ssid, n, kt) > 0) secured=1; }
    if(h==(HANDLE)-1) return 0;
    if(wl_bind(h)){
        int d1 = wl_set(h,WL_OID_DISASSOC,&dz,4);     /* tear down the current association (4-byte arg) */
        /* XP DevioSetRandomSsid: desired SSID <- 32 random bytes (never 0x00), so the
         * card can NOT re-associate to the real network it just left. */
        int d2; { unsigned char sb[40]; int q; DWORD r;
                  for(q=0;q<40;q++) sb[q]=0;
                  sb[0]=32;                               /* NDIS_802_11_SSID.SsidLength = 32 (LE) */
                  for(q=0;q<32;q++){ r = wl_rng(); sb[4+q] = (unsigned char)((r % 255u) + 1u); }
                  d2 = wl_set(h,WL_OID_SSIDSET,sb,36); }  /* 4-byte len + 32 SSID bytes */
        /* XP also resets encryption status (DevioSetEnumOID, OID_802_11_ENCRYPTION_STATUS):
         * 4 = Encryption2Enabled for a secured net, 1 = EncryptionDisabled for open. */
        int d3; { DWORD enc = secured ? 4u : 1u; d3 = wl_set(h,WL_OID_ENC,&enc,4); }
        ok=1; dlog("\r\nwlset_disconnect(u36): DISASSOC d1="); dhex((DWORD)d1);
        dlog(" randSSID d2="); dhex((DWORD)d2); dlog(" encRESET d3="); dhex((DWORD)d3);
    } else dlog("\r\nwlset_disconnect: wlset not bound");
    CloseHandle(h);
    if(ok){ g_connected=0; g_connIdx=-1; g_targetSsidLen=0;
        /* Tell the WiFiWizard service the user DELIBERATELY disconnected, so it does
         * not immediately auto-reconnect behind their back. The service clears this at
         * its own startup, so a fresh boot still auto-connects (like XP). */
        { WCHAR np[MAX_PATH+40]; HANDLE nf;
          wf_make_data_path(np, MAX_PATH+40, L"noauto.dat");
          nf=CreateFileW(np,0x40000000u,3,0,2,0,0);
          if(nf!=(HANDLE)-1){ DWORD w; WriteFile(nf,"1",1,&w,0); CloseHandle(nf); } }
    }
    return ok;
}

static void fill_cfg(PWZC_WLAN_CONFIG c, int i){
    int n = slen(g_nets[i].ssid), k;
    zero(c, sizeof(*c));
    c->Length     = sizeof(WZC_WLAN_CONFIG);
    c->dwCtlFlags = 0;   /* scanned network: no key stored yet */
    /* If we have a saved passphrase for this SSID (loaded from profiles.dat at
     * startup), set WZCCTL_WEP_KEY_PRESENT (0x0001) -- the same bit XP's wzcsvc sets
     * on a configured profile -- so wzcdlg treats the network as already-keyed and
     * does NOT pop the passphrase dialog again. The actual key is NOT placed in this
     * visible list (KeyLength stays 0); the connect path recovers it from g_keys[]. */
    { unsigned char kt[64]; if(lookup_key((const unsigned char*)g_nets[i].ssid, n, kt) > 0) c->dwCtlFlags |= 0x0001; }
    for(k=0;k<6;k++) c->MacAddress[k] = g_nets[i].bssid[k];   /* real BSSID from driver */
    c->Ssid.SsidLength = n;
    for(k=0;k<n;k++) c->Ssid.Ssid[k] = (UCHAR)g_nets[i].ssid[k];
    c->Privacy = g_nets[i].enc;    /* encryption status: 1=open else secured */
    c->Rssi = g_nets[i].rssi;
    c->NetworkTypeInUse = 3;                  /* Ndis802_11OFDM24 */
    c->Configuration.Length = sizeof(NDIS_802_11_CONFIGURATION);
    c->Configuration.BeaconPeriod = 100;
    c->Configuration.DSConfig = g_nets[i].channel;  /* real channel centre, kHz */
    c->Configuration.FHConfig.Length = sizeof(NDIS_802_11_CONFIGURATION_FH);
    c->InfrastructureMode = Ndis802_11Infrastructure;
    c->SupportedRates[0]=0x82; c->SupportedRates[1]=0x84;
    c->SupportedRates[2]=0x8b; c->SupportedRates[3]=0x96;
    c->AuthenticationMode = g_nets[i].auth;
}

/* build a WZC_802_11_CONFIG_LIST blob of all visible networks */
static LPBYTE build_bssid_list(DWORD* pLen){
    DWORD items = NNETS;
    DWORD bytes = sizeof(WZC_802_11_CONFIG_LIST) + (items-1)*sizeof(WZC_WLAN_CONFIG);
    PWZC_802_11_CONFIG_LIST L = (PWZC_802_11_CONFIG_LIST)MIDL_user_allocate(bytes);
    DWORD i;
    if(!L){ *pLen=0; return 0; }
    zero(L, bytes);
    L->NumberOfItems = items;
    L->Index = 0;
    for(i=0;i<items;i++) fill_cfg(&L->Config[i], (int)i);
    *pLen = bytes;
    return (LPBYTE)L;
}

/* Preferred (profile) list == ONLY the network we are connected to right now, if any.
 *
 * NOTE (u35): earlier builds also added every in-range SSID we had a saved passphrase
 * for, to pre-empt the passphrase dialog. That turned out to crash wzcdlg: after a
 * Disconnect (g_connIdx<0) it handed wzcdlg saved-but-not-connected "preferred" entries,
 * and wzcdlg's FlashConfigCreateNetwork walked them with a corrupt count and faulted
 * (0xC0000005) the moment the user tried to connect again. The dialog-skip does NOT need
 * this list -- it comes from WZCCTL_WEP_KEY_PRESENT on the VISIBLE scan entry (fill_cfg),
 * which wzcdlg copies into the connect config (seen as ctl=0x003, keyLen=0 -> we recover
 * the key). So keep this list exactly as the stable builds had it: connected net only. */
static LPBYTE build_pref_list(DWORD* pLen){
    DWORD items = (g_connIdx>=0) ? 1 : 0;
    DWORD bytes = sizeof(WZC_802_11_CONFIG_LIST) + (items? (items-1)*sizeof(WZC_WLAN_CONFIG):0);
    PWZC_802_11_CONFIG_LIST L = (PWZC_802_11_CONFIG_LIST)MIDL_user_allocate(bytes);
    if(!L){ *pLen=0; return 0; }
    zero(L, bytes);
    L->NumberOfItems = items; L->Index = 0;
    if(items) fill_cfg(&L->Config[0], g_connIdx);
    *pLen = bytes;
    return (LPBYTE)L;
}

/* ---- WZCQueryInterface: fill pIntf with synthetic state + the BSS list ---- */
DWORD WINAPI WZCQueryInterface(LPWSTR srv, DWORD inFlags, PINTF_ENTRY pIntf, LPDWORD outFlags){
    static const WCHAR descr[] = {'W','i','r','e','l','e','s','s',' ','N','e','t','w','o','r','k',' ','C','o','n','n','e','c','t','i','o','n',0};
    (void)srv;
    { static int s_loaded=0; if(!s_loaded){ s_loaded=1;
        dlog("\r\n=== wzx build=u57 (honour Disconnect marker despite stale conn flag) ==="); pstore_load();
        dlog("\r\npstore_load: nkeys="); dhex((DWORD)g_nkeys); } }
    vwx_refresh();   /* pull the live BSS list + association state from vwifi */
    dlog("\r\nWZCQuery inFlags="); dhex(inFlags); dlog(" conn="); dhex((DWORD)g_connected);
    if(!pIntf) return 87; /* ERROR_INVALID_PARAMETER */

    /* description (leave wszGuid as the caller set it) */
    {
        DWORD dn = sizeof(descr);
        LPWSTR d = (LPWSTR)MIDL_user_allocate(dn);
        if(d){ bcopy_(d, descr, dn); pIntf->wszDescr = d; }
    }
    pIntf->ulMediaState        = g_connected ? WZC_MEDIA_STATE_CONNECTED : WZC_MEDIA_STATE_DISCONNECTED;
    pIntf->ulMediaType         = 0;                 /* NdisMedium802_3 */
    pIntf->ulPhysicalMediaType = 1;                 /* NdisPhysicalMediumWirelessLan */
    pIntf->nInfraMode          = Ndis802_11Infrastructure;
    pIntf->nAuthMode           = (g_connIdx>=0) ? (LONG)g_nets[g_connIdx].auth : Ndis802_11AuthModeOpen;
    pIntf->nWepStatus          = (g_connIdx>=0) ? (LONG)g_nets[g_connIdx].enc : Ndis802_11WEPDisabled;
    pIntf->dwCtlFlags          = 0x8000;      /* INTFCTL_ENABLED */
    pIntf->dwCapabilities      = 0xFFFFFFFF;  /* renders + connects; bit 0x2000 = the
                                               * connect-dialog's "associated" signal */

    /* current SSID (if connected) -- INTF_ENTRY.rdSSID points to an
     * NDIS_802_11_SSID { ULONG SsidLength; UCHAR Ssid[32]; }, the same shape the
     * VAN matches each scanned config against to mark the connected network. */
    pIntf->rdSSID.dwDataLen = 0; pIntf->rdSSID.pData = 0;
    if(g_connected && g_connIdx>=0){
        int n = slen(g_nets[g_connIdx].ssid), k;
        DWORD sz = sizeof(NDIS_802_11_SSID);
        PNDIS_802_11_SSID s = (PNDIS_802_11_SSID)MIDL_user_allocate(sz);
        if(s){ s->SsidLength=(ULONG)n; for(k=0;k<n;k++) s->Ssid[k]=(UCHAR)g_nets[g_connIdx].ssid[k];
               pIntf->rdSSID.dwDataLen=sz; pIntf->rdSSID.pData=(LPBYTE)s; }
    }
    /* current BSSID (6-byte MAC) when associated - the VAN also keys the
     * "Connected" marker off a non-empty current BSSID matching a scanned entry. */
    pIntf->rdBSSID.dwDataLen = 0; pIntf->rdBSSID.pData = 0;
    if(g_connected && g_connIdx>=0){
        LPBYTE bm = (LPBYTE)MIDL_user_allocate(6);
        if(bm){ int k; for(k=0;k<6;k++) bm[k]=g_nets[g_connIdx].bssid[k];
                pIntf->rdBSSID.dwDataLen=6; pIntf->rdBSSID.pData=bm; }
    }

    /* Respect inFlags: only hand back the RAW_DATA fields the caller asked for,
     * the way real WZC does.  Feeding a field the gate query (0x40cff0f) did not
     * request makes its result-processing choke, so each list is gated here. */
    pIntf->rdBSSIDList.dwDataLen = 0;  pIntf->rdBSSIDList.pData = 0;
    pIntf->rdStSSIDList.dwDataLen = 0; pIntf->rdStSSIDList.pData = 0;
    pIntf->rdNdisScan.dwDataLen = 0;   pIntf->rdNdisScan.pData = 0;

    if(inFlags & 0x01000000){           /* INTF_BSSIDLIST -> rdBSSIDList @0x38 */
        DWORD ln=0; LPBYTE b = build_bssid_list(&ln);
        pIntf->rdBSSIDList.dwDataLen = ln; pIntf->rdBSSIDList.pData = b;
    }
    if(inFlags & 0x02000000){           /* INTF_PREFLIST -> rdStSSIDList @0x40 */
        DWORD ln=0; LPBYTE b = build_pref_list(&ln);
        pIntf->rdStSSIDList.dwDataLen = ln; pIntf->rdStSSIDList.pData = b;
    }
    if(inFlags & 0x00040000){           /* the VAN scan list -> rdNdisScan @0x50 */
        DWORD ln=0; LPBYTE b = build_bssid_list(&ln);
        pIntf->rdNdisScan.dwDataLen = ln; pIntf->rdNdisScan.pData = b;
    }
    /* rdCtrlData @0x48 processed by the VAN before rdNdisScan: it CREATES the
     * config nodes, then the rdNdisScan pass marks the matching ones "in range".
     * Give it the same list so scanned networks become in-range + displayable. */
    pIntf->rdCtrlData.dwDataLen = 0; pIntf->rdCtrlData.pData = 0;
    if(inFlags & 0x04000000){
        DWORD ln=0; LPBYTE b = build_bssid_list(&ln);
        pIntf->rdCtrlData.dwDataLen = ln; pIntf->rdCtrlData.pData = b;
    }
    pIntf->bInitialized = 1;
    pIntf->nValid = 1;

    if(outFlags) *outFlags = inFlags;
    /* diagnostic: the connecting-dialog StateCheck poll uses inFlags==0x040cff0f and
     * gates completion on byte[pIntf+0x25]&0x20 (bit 0x2000 of dwCapabilities@0x24).
     * Log conn + that exact byte each poll so we can SEE the poll fire + its gate value. */
    if(inFlags==0x040cff0f){
        BYTE* rb=(BYTE*)pIntf;
        dlog("\r\n  [SC-poll] conn="); dhex((DWORD)g_connected);
        dlog(" capByte25="); dhex((DWORD)rb[0x25]);
        dlog(" media="); dhex(pIntf->ulMediaState);
    }
    return 0; /* ERROR_SUCCESS */
}

static void log_ssid(const char* tag, RAW_DATA* rd){
    dlog(tag);
    if(rd && rd->pData && rd->dwDataLen>=8){
        PWZC_802_11_CONFIG_LIST L=(PWZC_802_11_CONFIG_LIST)rd->pData;
        dlog(" n="); dhex(L->NumberOfItems);
        if(L->NumberOfItems){ int k; char b[40]; int sl=(int)L->Config[0].Ssid.SsidLength; if(sl>32)sl=32;
            for(k=0;k<sl;k++) b[k]=(char)L->Config[0].Ssid.Ssid[k]; b[sl]=0; dlog(" ssid='"); dlog(b); dlog("'"); }
    } else dlog(" (empty)");
}

/* ---- ReadEapcfgList: our synthetic networks carry no 802.1X/EAP profile.
 * The XP wzcdlg per-network builder calls this; forwarding to W2K wzcsapi
 * returns an XP-incompatible blob that crashes the builder, so return "none". */
PVOID WINAPI ReadEapcfgList(DWORD dwFlags){ (void)dwFlags; return 0; }

/* ---- WZCRefreshInterface: a "scan" - data is already present, succeed ---- */
DWORD WINAPI WZCRefreshInterface(LPWSTR srv, DWORD inFlags, PINTF_ENTRY pIntf, LPDWORD outFlags){
    (void)srv;(void)pIntf;
    dlog("\r\nWZCRefreshInterface inFlags="); dhex(inFlags);
    g_forceScan = 1; /* explicit user "Refresh network list" -> force a fresh card scan */
    vwx_refresh();   /* a rescan: trigger a fresh card scan, then re-read the BSS list */
    if(outFlags) *outFlags = inFlags;
    return 0;
}

/* ---- WZCSetInterface: accept a connect/config request -------------------- */
DWORD WINAPI WZCSetInterface(LPWSTR srv, DWORD inFlags, PINTF_ENTRY pIntf, LPDWORD outFlags){
    (void)srv;
    dlog("\r\nWZCSetInterface inFlags="); dhex(inFlags);
    /* full picture: which fields + ENTRY state the VAN sent, to find the target */
    if(pIntf){
        dlog(" [len S="); dhex(pIntf->rdSSID.dwDataLen);
        dlog(" B="); dhex(pIntf->rdBSSID.dwDataLen);
        dlog(" BL="); dhex(pIntf->rdBSSIDList.dwDataLen);
        dlog(" PL="); dhex(pIntf->rdStSSIDList.dwDataLen);
        dlog(" CT="); dhex(pIntf->rdCtrlData.dwDataLen);
        dlog(" NS="); dhex(pIntf->rdNdisScan.dwDataLen);
        dlog("] media="); dhex(pIntf->ulMediaState);
        dlog(" infra="); dhex((DWORD)pIntf->nInfraMode);
        dlog(" auth="); dhex((DWORD)pIntf->nAuthMode);
        dlog(" wep="); dhex((DWORD)pIntf->nWepStatus);
        dlog(" caps="); dhex(pIntf->dwCapabilities);
    }
    /* preferred-list configs with ctl/key - the likeliest connect carrier */
    if(pIntf && pIntf->rdStSSIDList.pData){
        PWZC_802_11_CONFIG_LIST L=(PWZC_802_11_CONFIG_LIST)pIntf->rdStSSIDList.pData;
        DWORD ci; dlog("\r\n  PREF n="); dhex(L->NumberOfItems);
        for(ci=0; ci<L->NumberOfItems && ci<8; ci++){
            PWZC_WLAN_CONFIG c=&L->Config[ci]; int k; char b[40]; int s2=(int)c->Ssid.SsidLength; if(s2>32)s2=32;
            for(k=0;k<s2;k++) b[k]=(char)c->Ssid.Ssid[k]; b[s2]=0;
            dlog("\r\n    pref["); dlog(b); dlog("] ctl="); dhex(c->dwCtlFlags); dlog(" keyLen="); dhex(c->KeyLength);
            dlog(" key="); dhexb(c->KeyMaterial, 16);
            if(c->KeyLength>0 && c->KeyLength<=64) cache_key(c->Ssid.Ssid, s2, c->KeyMaterial, c->KeyLength);
        }
    }
    if(pIntf && pIntf->rdNdisScan.pData){
        PWZC_802_11_CONFIG_LIST L=(PWZC_802_11_CONFIG_LIST)pIntf->rdNdisScan.pData;
        DWORD ci; dlog(" scanN="); dhex(L->NumberOfItems); dlog(" Index="); dhex(L->Index);
        for(ci=0; ci<L->NumberOfItems && ci<8; ci++){
            PWZC_WLAN_CONFIG c=&L->Config[ci]; int k; char b[40]; int s2=(int)c->Ssid.SsidLength; if(s2>32)s2=32;
            for(k=0;k<s2;k++) b[k]=(char)c->Ssid.Ssid[k]; b[s2]=0;
            dlog("\r\n  ["); dlog(b); dlog("] ctl="); dhex(c->dwCtlFlags); dlog(" priv="); dhex(c->Privacy); dlog(" auth="); dhex(c->AuthenticationMode);
            dlog(" keyLen="); dhex(c->KeyLength); dlog(" key="); dhexb(c->KeyMaterial, 16);
            if(c->KeyLength>0 && c->KeyLength<=64) cache_key(c->Ssid.Ssid, s2, c->KeyMaterial, c->KeyLength);
        }
    }
    if(pIntf){
        dlog(" ENTRYctl="); dhex(pIntf->dwCtlFlags);
        /* rdSSID = raw current-SSID bytes */
        dlog(" setSSID[len="); dhex(pIntf->rdSSID.dwDataLen); dlog("]='");
        if(pIntf->rdSSID.pData){ DWORD q; char b2[40]; int L2=(int)pIntf->rdSSID.dwDataLen; if(L2>32)L2=32;
            for(q=0;q<(DWORD)L2;q++) b2[q]=(char)pIntf->rdSSID.pData[q]; b2[L2]=0; dlog(b2); }
        dlog("'");
        log_ssid(" setStList=", &pIntf->rdStSSIDList);
        log_ssid(" setCtrl=", &pIntf->rdCtrlData);
        if(pIntf->rdCtrlData.pData && pIntf->rdCtrlData.dwDataLen){
            DWORD cl=pIntf->rdCtrlData.dwDataLen; if(cl>64) cl=64;
            dlog(" ctrlHex="); dhexb(pIntf->rdCtrlData.pData, (int)cl);
        }
    }
    /* CONNECT: the VAN conveys the chosen network as rdNdisScan.Index (the index
     * of the selected WZC_WLAN_CONFIG); for a secured net that config also carries
     * WZCCTL_WEP_KEY_PRESENT + the key in KeyMaterial. Associate the driver to it.
     * (An explicit rdSSID / preferred-list set is still honoured as a fallback.) */
    if(pIntf && pIntf->rdNdisScan.pData){
        PWZC_802_11_CONFIG_LIST L=(PWZC_802_11_CONFIG_LIST)pIntf->rdNdisScan.pData;
        /* DISCONNECT: wzcdlg marks a config with dwCtlFlags bit(s) 0x600 AND sets Index
         * PAST the end of the list (Index==NumberOfItems), so the "chosen entry" check
         * below misses it entirely -- which is why Disconnect did nothing. Scan the whole
         * list for the 0x600 marker instead. A plain Connect carries ctl 0x0 or 0x3, so
         * this only ever fires on a real Disconnect. */
        { DWORD ci; int dis=0;
          for(ci=0; ci<L->NumberOfItems && ci<16; ci++)
              if(L->Config[ci].dwCtlFlags & 0x600){ dis=1; break; }
          /* u57: honour the 0x600 Disconnect marker even when our own g_connected flag
           * is momentarily stale. The marker is DISCONNECT-ONLY (a plain Connect carries
           * ctl 0x0 or 0x3), and a real Disconnect also sets Index PAST the end of the
           * list (Index==NumberOfItems) so the chosen-entry connect path below can never
           * handle it. The old "&& g_connected" gate meant that if a background refresh
           * had just reset g_connected to 0 for one poll, the FIRST click (sometimes two)
           * was silently dropped -- the user's "I had to press Disconnect 3 times". Trust
           * the explicit marker: fire whenever it is present AND the request has the
           * disconnect shape (no valid chosen entry) OR we still believe we are linked.
           * Disassociating an already-down card is harmless (it just re-asserts the random
           * SSID + writes noauto.dat so the service won't auto-rejoin). */
          if(dis && (g_connected || L->Index >= L->NumberOfItems)){
              dlog("\r\n  -> DISCONNECT (0x600 marker; conn="); dhex((DWORD)g_connected);
              dlog(" Index="); dhex(L->Index); dlog(" N="); dhex(L->NumberOfItems); dlog(")");
              if(!wlset_disconnect()) vwx_disconnect();
              vwx_refresh();
              if(outFlags) *outFlags = inFlags;
              return 0;                          /* handled; do not fall through to connect */
          } }
        /* wzcdlg sets the list's Index to the chosen network and overwrites that
         * entry with the net's own config (key-present bit + key for secured). Use
         * Index directly - it carried the target reliably in testing, and we never
         * write into the config dwCtlFlags (a watermark there crashed the VAN). */
        if(L->NumberOfItems && L->Index < L->NumberOfItems){
            PWZC_WLAN_CONFIG c=&L->Config[L->Index];
            int sl2=(int)c->Ssid.SsidLength; if(sl2>32) sl2=32;
            /* wzcdlg's "Disconnect" resends the CONNECTED network's config but marks it with
             * dwCtlFlags bit(s) 0x600 (a plain Connect carries 0x0 or 0x3). Seeing that while
             * connected means disassociate the card, NOT re-connect to it. */
            if((c->dwCtlFlags & 0x600) && g_connected){
                dlog("\r\n  -> DISCONNECT (ctl="); dhex(c->dwCtlFlags); dlog(")");
                if(!wlset_disconnect()) vwx_disconnect();
                vwx_refresh();
            }
            else if(sl2>0){
                dlog("\r\n  -> CONNECT idx="); dhex(L->Index); dlog(" keyLen="); dhex(c->KeyLength);
                dlog(" ctl="); dhex(c->dwCtlFlags); dlog(" auth="); dhex(c->AuthenticationMode);
                dlog(" key="); dhexb(c->KeyMaterial, 16);
                /* wzcdlg may deliver the WPA key through the preferred list or a
                 * prior call, not this scan entry. If this entry has no key, recover
                 * the one we cached for this SSID -- into a LOCAL copy, never the
                 * VAN's buffer (its tail holds live list pointers). */
                { static WZC_WLAN_CONFIG cc; PWZC_WLAN_CONFIG use=c;
                  if(c->KeyLength==0){
                    unsigned char kb[64]; DWORD kl=lookup_key(c->Ssid.Ssid, sl2, kb);
                    if(kl){ DWORD q; for(q=0;q<sizeof(cc);q++) ((BYTE*)&cc)[q]=((BYTE*)c)[q];
                            cc.KeyLength=kl; for(q=0;q<kl&&q<32;q++) cc.KeyMaterial[q]=kb[q];
                            use=&cc; dlog(" [recovered key len="); dhex(kl); dlog("]"); }
                  }
                  set_target_ssid(c->Ssid.Ssid, sl2);
                  /* real-hardware path: SET the 802.11 OIDs via wlset.sys. Falls
                   * back to vwifi's private IOCTL only if the helper isn't loaded. */
                  if(!wlset_connect_cfg(use)) vwx_connect(c->Ssid.Ssid, sl2);
                }
                vwx_refresh();                      /* read back resulting state */
            }
            else if(g_connected){                  /* empty SSID at the chosen index = Disconnect */
                dlog("\r\n  -> DISCONNECT (empty SSID at index)");
                if(!wlset_disconnect()) vwx_disconnect();
                vwx_refresh();
            }
        }
    } else if(pIntf && pIntf->rdSSID.pData && pIntf->rdSSID.dwDataLen){
        vwx_connect(pIntf->rdSSID.pData, (int)pIntf->rdSSID.dwDataLen);
        vwx_refresh();
    } else if(pIntf && pIntf->rdStSSIDList.pData){
        PWZC_802_11_CONFIG_LIST L=(PWZC_802_11_CONFIG_LIST)pIntf->rdStSSIDList.pData;
        if(L->NumberOfItems){
            int sl2=(int)L->Config[0].Ssid.SsidLength; if(sl2>32) sl2=32;
            vwx_connect(L->Config[0].Ssid.Ssid, sl2);
            vwx_refresh();
        }
    }
    if(outFlags) *outFlags = inFlags;
    return 0;
}

/* ---- WzxConnectSSID: the watcher (synthetic service) tells us which network
 * the UI is connecting to, read from the connecting dialog. ----------------- */
void WINAPI WzxConnectSSID(const char* s){
    int n=0;
    if(!s) return;
    while(s[n]) n++;
    set_target_ssid((const unsigned char*)s, n);
    vwx_connect((const BYTE*)s, n);   /* real association on vwifi */
    vwx_refresh();
}
void WINAPI WzxDisconnect(void){ vwx_disconnect(); g_connected=0; g_connIdx=-1; g_targetSsidLen=0; }

/* ---- WZCDeleteIntfObj: free the blobs WZCQueryInterface allocated -------- */
DWORD WINAPI WZCDeleteIntfObj(PINTF_ENTRY pIntf){
    if(!pIntf) return 0;
    if(pIntf->wszGuid)           MIDL_user_free(pIntf->wszGuid);
    if(pIntf->wszDescr)          MIDL_user_free(pIntf->wszDescr);
    if(pIntf->rdSSID.pData)      MIDL_user_free(pIntf->rdSSID.pData);
    if(pIntf->rdBSSID.pData)     MIDL_user_free(pIntf->rdBSSID.pData);
    if(pIntf->rdBSSIDList.pData) MIDL_user_free(pIntf->rdBSSIDList.pData);
    if(pIntf->rdStSSIDList.pData)MIDL_user_free(pIntf->rdStSSIDList.pData);
    if(pIntf->rdCtrlData.pData)  MIDL_user_free(pIntf->rdCtrlData.pData);
    if(pIntf->rdNdisScan.pData)  MIDL_user_free(pIntf->rdNdisScan.pData);
    zero(pIntf, sizeof(*pIntf));
    return 0;
}

/* ---- resource modules + XP-only helpers (unchanged) ---------------------- */
HANDLE WINAPI WZCGetSPResModule(void* which){
    static HANDLE h=0; static const WCHAR nm[]={'x','p','s','p','2','r','e','s','.','d','l','l',0};
    (void)which; if(!h) h=LoadLibraryW(nm); return h;
}
HANDLE WINAPI WZCGetDlgResModule(void* which){ return WZCGetSPResModule(which); }

HRESULT WINAPI WZCPassword2Key(void* a,void* b){ (void)a;(void)b; return S_OK; }
HRESULT WINAPI WZCProviderDeleteWirelessProfile(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return E_FAIL; }

/* per-adapter helpers used by the connection-status UI (best-effort synthetic) */
DWORD WINAPI GetSSIDForAdapter(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return 1; }
DWORD WINAPI GetEncryptionForAdapter(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return 1; }
DWORD WINAPI GetSignalStrengthForAdapter(void* a,void* b,void* c,void* d,void* e,void* f){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; return 1; }
DWORD WINAPI GetModeForAdapter(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return 1; }
HRESULT WINAPI WZCProviderCreateConnectionProperties(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return E_FAIL; }
HRESULT WINAPI WZCProviderCreateUserProperties(void* a,void* b,void* c,void* d,void* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return E_FAIL; }

/* ---- EAPOL / EAP-config stubs ------------------------------------------------
 * These were FORWARDED to Windows 2000's own wzcsapi.dll, but W2K's EAPOL ABI
 * differs from XP's: e.g. XP's WZCEapolSetInterfaceParams takes 5 args (purges 20
 * bytes) while W2K's takes 3 (purges 12) -> the stdcall callee-cleanup mismatch
 * corrupts wzcdlg's stack and crashes the VAN the first time the WPA2 connect path
 * runs. We don't use W2K's WZC EAPOL supplicant (the Ralink adapter runs the WPA2
 * 4-way handshake itself), so these are benign no-ops. Each takes EXACTLY the XP
 * arg count (verified against XP wzcsapi.dll with Ghidra's recovered stack purge)
 * so the stack stays balanced; returning success lets wzcdlg proceed to our own
 * connect-state machine (WZCQueryInterface), which reports the honest result. */
typedef struct { BYTE _v[656]; } EAPOL_INTF_PARAMS_V;   /* XP EAPOL_INTF_PARAMS, passed by value */
DWORD WINAPI WZCEapolSetInterfaceParams(void*a,void*b,void*c,void*d,void*e){ (void)a;(void)b;(void)c;(void)d;(void)e; return 0; }   /* purge 20 */
DWORD WINAPI WZCEapolGetInterfaceParams(void*a,void*b,void*c,void*d,void*e){ (void)a;(void)b;(void)c;(void)d;(void)e; return 0; }   /* purge 20 */
DWORD WINAPI WZCEapolQueryState(void*a,void*b,void*c){ (void)a;(void)b;(void)c; return 0; }                                        /* purge 12 */
DWORD WINAPI WZCEapolFreeState(void*a){ (void)a; return 0; }                                                                       /* purge 4  */
DWORD WINAPI WZCEapolGetCustomAuthData(void*a,void*b,void*c,void*d,void*e,void*f,void*g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return 0; } /* purge 28 */
DWORD WINAPI WZCEapolSetCustomAuthData(void*a,void*b,void*c,void*d,void*e,void*f,void*g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return 0; } /* purge 28 */
DWORD WINAPI WZCGetEapUserInfo(void*a,void*b,void*c,void*d,void*e,void*f,void*g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return 0; }        /* purge 28 */
DWORD WINAPI WZCEapolUIResponse(void*a, EAPOL_INTF_PARAMS_V b, void*c){ (void)a;(void)b;(void)c; return 0; }                       /* purge 664 */
PVOID WINAPI EapcfgNodeFromKey(void*a,void*b){ (void)a;(void)b; return 0; }                                                        /* purge 8  */
DWORD WINAPI DestroyEapcfgNode(void*a){ (void)a; return 0; }                                                                       /* purge 4  */
DWORD WINAPI DtlDestroyList(void*a,void*b){ (void)a;(void)b; return 0; }                                                           /* purge 8  */

/* ============================================================================
 *  LEFT-PANEL TASK DIALOGS   (XP "Change the order of preferred networks" and
 *                             "Change advanced settings")
 *
 *  Reverse-engineered from XP (see README u37): the VAN dialog (CWZCQuickCfg in
 *  wzcdlg.dll) closes with EndDialog(hwnd, 0x1b63) for "preferred networks" and
 *  EndDialog(hwnd, 0x1b69) for "advanced settings". On XP the host then opens
 *  netshell's CWZeroConfPage property sheet (the preferred-network list with
 *  Move Up/Down) and its AdvancedDialogProc (the "networks to access" radios +
 *  "automatically connect to non-preferred networks" checkbox). That property
 *  sheet is wired to XP's connection-manager COM, which Windows 2000 does not
 *  have -- which is why these two links used to pop a "not available" message.
 *
 *  We present faithful equivalents, built as in-memory dialog templates and
 *  driven straight against our own data: the preferred list IS g_keys[] (saved
 *  profiles, their order = the preference), and the advanced settings persist to
 *  C:\van\advanced.dat, which the WiFiWizard service reads to decide what to
 *  auto-connect to. vanq calls these two exports when the VAN returns the codes.
 * ==========================================================================*/
APIimp HWND    WINAPI GetDlgItem(HWND,int);
APIimp int     WINAPI EndDialog(HWND,long);
APIimp int     WINAPI DialogBoxIndirectParamW(HINSTANCE,const void*,HWND,PVOID,long);
APIimp long    WINAPI SendDlgItemMessageW(HWND,int,UINT,UINT,long);
APIimp BOOL    WINAPI CheckRadioButton(HWND,int,int,int);
APIimp BOOL    WINAPI CheckDlgButton(HWND,int,UINT);
APIimp UINT    WINAPI IsDlgButtonChecked(HWND,int);
APIimp HWND    WINAPI SetFocus(HWND);

typedef unsigned int  WPARAM_;    /* UINT_PTR on win32 */
typedef long          LPARAM_;    /* LONG_PTR  on win32 */

#define WM_INITDIALOG   0x0110
#define WM_COMMAND      0x0111
#define WM_CLOSE        0x0010
#define LB_ADDSTRING    0x0180
#define LB_RESETCONTENT 0x0184
#define LB_GETCURSEL    0x0188
#define LB_SETCURSEL    0x0186
#define LB_GETCOUNT     0x018B
/* dialog + control styles */
#define WS_CHILD_       0x40000000u
#define WS_VISIBLE_     0x10000000u
#define WS_TABSTOP_     0x00010000u
#define WS_GROUP_       0x00020000u
#define WS_BORDER_      0x00800000u
#define WS_VSCROLL_     0x00200000u
#define WS_POPUP_       0x80000000u
#define WS_CAPTION_     0x00C00000u
#define WS_SYSMENU_     0x00080000u
#define DS_SETFONT_     0x00000040u
#define DS_MODALFRAME_  0x00000080u
#define DS_CENTER_      0x00000800u
#define LBS_NOTIFY_     0x00000001u
#define LBS_HASSTRINGS_ 0x00000040u
#define BS_DEFPUSH_     0x00000001u
#define BS_AUTORADIO_   0x00000009u
#define BS_AUTOCHECK_   0x00000003u
#define BS_GROUPBOX_    0x00000007u
#define AT_BUTTON   0x0080
#define AT_STATIC   0x0082
#define AT_LISTBOX  0x0083
/* control IDs */
#define IDOK_ 1
#define IDCANCEL_ 2
#define IDC_PLIST 1000
#define IDC_PUP   1001
#define IDC_PDOWN 1002
#define IDC_PDEL  1003
#define IDC_RANY   1010
#define IDC_RINFRA 1011
#define IDC_RADHOC 1012
#define IDC_CNONPREF 1013

static HINSTANCE g_hinst;   /* captured in DllMain; passed to DialogBoxIndirectParamW */

/* Bytes (UTF-8 or ACP) -> UTF-16LE into caller buffer */
static void a2w(const char* a, unsigned short* w, int wcap){
    wf_bytes_to_wide(a, -1, (WCHAR*)w, wcap);
}

/* ---- in-memory DLGTEMPLATE builder (verified layout; USER32 walks it exactly) ---- */
typedef struct { unsigned char* p; int len; } DTB;
static void dtb_w16(DTB* b, unsigned short v){ b->p[b->len++]=(unsigned char)(v&0xff); b->p[b->len++]=(unsigned char)((v>>8)&0xff); }
static void dtb_w32(DTB* b, unsigned int v){ dtb_w16(b,(unsigned short)(v&0xffff)); dtb_w16(b,(unsigned short)((v>>16)&0xffff)); }
static void dtb_align(DTB* b){ while(b->len & 3) b->p[b->len++]=0; }
static void dtb_wstr(DTB* b, const char* s){
    unsigned short tmp[256]; int i = 0;
    wf_bytes_to_wide(s ? s : "", -1, (WCHAR*)tmp, 256);
    while(tmp[i]) dtb_w16(b, tmp[i++]);
    dtb_w16(b, 0);
}
static void dtb_hdr(DTB* b, unsigned int style, int cdit, int cx, int cy, const char* title){
    b->len=0; dtb_w32(b,style); dtb_w32(b,0);
    dtb_w16(b,(unsigned short)cdit); dtb_w16(b,0); dtb_w16(b,0); dtb_w16(b,(unsigned short)cx); dtb_w16(b,(unsigned short)cy);
    dtb_w16(b,0); dtb_w16(b,0);           /* no menu, default class */
    dtb_wstr(b,title);
    dtb_w16(b,8); dtb_wstr(b,"MS Shell Dlg");   /* DS_SETFONT: 8pt MS Shell Dlg */
}
static void dtb_item(DTB* b, unsigned int style, int x,int y,int cx,int cy, int id, unsigned short atom, const char* text){
    dtb_align(b); dtb_w32(b,style); dtb_w32(b,0);
    dtb_w16(b,(unsigned short)x); dtb_w16(b,(unsigned short)y); dtb_w16(b,(unsigned short)cx); dtb_w16(b,(unsigned short)cy);
    dtb_w16(b,(unsigned short)id); dtb_w16(b,0xffff); dtb_w16(b,atom);
    dtb_wstr(b, text?text:""); dtb_w16(b,0);    /* no creation data */
}
#define DLG_STYLE (DS_SETFONT_|DS_MODALFRAME_|DS_CENTER_|WS_POPUP_|WS_CAPTION_|WS_SYSMENU_)

/* ========================= advanced settings file ========================= */
/* <DataDir>\advanced.dat: byte0 'A', byte1 nettype(0=any,1=infra,2=adhoc), byte2
 * autoConnectNonPreferred(0/1). Read by the WiFiWizard service's auto-reconnect. */
static int g_advNetType = 0;      /* default: any available network */
static int g_advNonPref = 0;      /* default (XP): do NOT auto-connect to non-preferred */
static void adv_load(void){
    WCHAR ap[MAX_PATH+40]; HANDLE f;
    wf_make_data_path(ap, MAX_PATH+40, L"advanced.dat");
    f=CreateFileW(ap,0x80000000u,3,0,3,0,0);
    if(f!=(HANDLE)-1){ unsigned char b[4]={0,0,0,0}; DWORD br=0;
        if(ReadFile(f,b,4,&br,0) && br>=3 && b[0]=='A'){ g_advNetType=b[1]; g_advNonPref=b[2]?1:0; }
        CloseHandle(f); }
}
static void adv_save(void){
    WCHAR ap[MAX_PATH+40]; HANDLE f;
    wf_make_data_path(ap, MAX_PATH+40, L"advanced.dat");
    f=CreateFileW(ap,0x40000000u,3,0,2,0,0);
    if(f!=(HANDLE)-1){ unsigned char b[3]; DWORD w; b[0]='A'; b[1]=(unsigned char)g_advNetType; b[2]=(unsigned char)(g_advNonPref?1:0);
        WriteFile(f,b,3,&w,0); CloseHandle(f); }
}

/* ===================== "preferred networks" dialog ======================== */
/* working order over g_keys[]: ord[] holds indices still present; the user can
 * reorder (Move up/down) and remove, applied to g_keys[] only on OK. */
static int  g_ord[8];
static int  g_nord;
static void pref_fill_list(HWND dlg){
    int i; unsigned short w[40];
    SendDlgItemMessageW(dlg, IDC_PLIST, LB_RESETCONTENT, 0, 0);
    for(i=0;i<g_nord;i++){ a2w(g_keys[g_ord[i]].ssid, w, 40);
        SendDlgItemMessageW(dlg, IDC_PLIST, LB_ADDSTRING, 0, (long)(LPARAM_)(unsigned short*)w); }
    SendDlgItemMessageW(dlg, IDC_PLIST, LB_SETCURSEL, 0, 0);
}
static int CALLBACK PrefDlgProc(HWND dlg, UINT msg, WPARAM_ wp, LPARAM_ lp){
    (void)lp;
    if(msg==WM_INITDIALOG){
        int i; g_nord = (g_nkeys>8)?8:g_nkeys;
        for(i=0;i<g_nord;i++) g_ord[i]=i;
        /* Never show an empty list while we're actually connected: if the joined
         * network isn't already a saved profile (e.g. its key reached the card
         * through a channel that didn't populate g_keys, or it's an open net), add
         * it so the user always sees what they're connected to. A key we DO hold is
         * preserved; otherwise it's listed with no saved key (klen=0). */
        if(g_connected && g_connIdx>=0 && g_nkeys<8){
            const char* cs=g_nets[g_connIdx].ssid; int sl=slen(cs), k, found=0;
            for(k=0;k<g_nkeys;k++){ int n=slen(g_keys[k].ssid);
                if(n==sl){ int eq=1,q; for(q=0;q<sl;q++) if(g_keys[k].ssid[q]!=cs[q]){eq=0;break;} if(eq){found=1;break;} } }
            if(!found && sl>0){ unsigned char kb[64]; DWORD kl=lookup_key((const unsigned char*)cs,sl,kb);
                int idx=g_nkeys++; for(k=0;k<sl;k++) g_keys[idx].ssid[k]=cs[k]; g_keys[idx].ssid[sl]=0;
                g_keys[idx].klen=kl; for(k=0;k<(int)kl && k<64;k++) g_keys[idx].key[k]=kb[k];
                g_ord[g_nord++]=idx; }
        }
        pref_fill_list(dlg);
        SetFocus(GetDlgItem(dlg, IDC_PLIST));
        return 1;
    }
    if(msg==WM_COMMAND){
        int id = (int)(wp & 0xffff);
        int sel = (int)SendDlgItemMessageW(dlg, IDC_PLIST, LB_GETCURSEL, 0, 0);
        if(id==IDC_PUP && sel>0){ int t=g_ord[sel-1]; g_ord[sel-1]=g_ord[sel]; g_ord[sel]=t;
            pref_fill_list(dlg); SendDlgItemMessageW(dlg,IDC_PLIST,LB_SETCURSEL,(UINT)(sel-1),0); return 1; }
        if(id==IDC_PDOWN && sel>=0 && sel<g_nord-1){ int t=g_ord[sel+1]; g_ord[sel+1]=g_ord[sel]; g_ord[sel]=t;
            pref_fill_list(dlg); SendDlgItemMessageW(dlg,IDC_PLIST,LB_SETCURSEL,(UINT)(sel+1),0); return 1; }
        if(id==IDC_PDEL && sel>=0 && sel<g_nord){ int k; for(k=sel;k<g_nord-1;k++) g_ord[k]=g_ord[k+1]; g_nord--;
            pref_fill_list(dlg); SendDlgItemMessageW(dlg,IDC_PLIST,LB_SETCURSEL,(UINT)((sel<g_nord)?sel:g_nord-1),0); return 1; }
        if(id==IDOK_){
            /* rebuild g_keys[] in the chosen order, dropping removed ones */
            static struct { char ssid[33]; DWORD klen; unsigned char key[64]; } tmp[8];
            int i,j; for(i=0;i<g_nord;i++){ int s=g_ord[i];
                for(j=0;j<33;j++) tmp[i].ssid[j]=g_keys[s].ssid[j];
                tmp[i].klen=g_keys[s].klen; for(j=0;j<64;j++) tmp[i].key[j]=g_keys[s].key[j]; }
            for(i=0;i<g_nord;i++){ int j2; for(j2=0;j2<33;j2++) g_keys[i].ssid[j2]=tmp[i].ssid[j2];
                g_keys[i].klen=tmp[i].klen; for(j2=0;j2<64;j2++) g_keys[i].key[j2]=tmp[i].key[j2]; }
            g_nkeys=g_nord; pstore_save();
            dlog("\r\nWzxShowPreferred: saved new order, nkeys="); dhex((DWORD)g_nkeys);
            EndDialog(dlg, 1); return 1;
        }
        if(id==IDCANCEL_){ EndDialog(dlg, 0); return 1; }
    }
    if(msg==WM_CLOSE){ EndDialog(dlg, 0); return 1; }
    return 0;
}
void WINAPI WzxShowPreferred(HWND parent){
    static unsigned char tb[2048]; DTB b={tb,0};
    dtb_hdr(&b, DLG_STYLE, 7, 266, 196, "Wireless Network Properties");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_, 7,7,252,16, -1, AT_STATIC,
             "Preferred networks (the service auto-connects in the order listed):");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_BORDER_|WS_VSCROLL_|WS_TABSTOP_|WS_GROUP_|LBS_NOTIFY_|LBS_HASSTRINGS_,
             7,27,186,140, IDC_PLIST, AT_LISTBOX, 0);
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_, 201,27,58,14, IDC_PUP,  AT_BUTTON, "Move &up");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_, 201,45,58,14, IDC_PDOWN,AT_BUTTON, "Move &down");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_, 201,67,58,14, IDC_PDEL, AT_BUTTON, "&Remove");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_|BS_DEFPUSH_, 151,176,52,14, IDOK_, AT_BUTTON, "OK");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_, 207,176,52,14, IDCANCEL_, AT_BUTTON, "Cancel");
    DialogBoxIndirectParamW(g_hinst, tb, parent, (PVOID)PrefDlgProc, 0);
}

/* ========================= "advanced" dialog ============================== */
static int CALLBACK AdvDlgProc(HWND dlg, UINT msg, WPARAM_ wp, LPARAM_ lp){
    (void)lp;
    if(msg==WM_INITDIALOG){
        adv_load();
        CheckRadioButton(dlg, IDC_RANY, IDC_RADHOC,
                         g_advNetType==1?IDC_RINFRA:(g_advNetType==2?IDC_RADHOC:IDC_RANY));
        CheckDlgButton(dlg, IDC_CNONPREF, g_advNonPref?1:0);
        return 1;
    }
    if(msg==WM_COMMAND){
        int id=(int)(wp & 0xffff);
        if(id==IDOK_){
            g_advNetType = IsDlgButtonChecked(dlg,IDC_RINFRA)?1:(IsDlgButtonChecked(dlg,IDC_RADHOC)?2:0);
            g_advNonPref = IsDlgButtonChecked(dlg,IDC_CNONPREF)?1:0;
            adv_save();
            dlog("\r\nWzxShowAdvanced: nettype="); dhex((DWORD)g_advNetType); dlog(" nonPref="); dhex((DWORD)g_advNonPref);
            EndDialog(dlg, 1); return 1;
        }
        if(id==IDCANCEL_){ EndDialog(dlg, 0); return 1; }
    }
    if(msg==WM_CLOSE){ EndDialog(dlg, 0); return 1; }
    return 0;
}
void WINAPI WzxShowAdvanced(HWND parent){
    static unsigned char tb[2048]; DTB b={tb,0};
    dtb_hdr(&b, DLG_STYLE, 7, 236, 150, "Advanced");
    /* group box "Networks to access" */
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_GROUP_|BS_GROUPBOX_, 7,7,222,74, -1, AT_BUTTON, "Networks to access");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_|WS_GROUP_|BS_AUTORADIO_, 14,20,208,12, IDC_RANY,   AT_BUTTON, "Any available network (access point preferred)");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|BS_AUTORADIO_, 14,36,208,12, IDC_RINFRA, AT_BUTTON, "Access point (infrastructure) networks only");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|BS_AUTORADIO_, 14,52,208,12, IDC_RADHOC, AT_BUTTON, "Computer-to-computer (ad hoc) networks only");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_|WS_GROUP_|BS_AUTOCHECK_, 7,88,222,12, IDC_CNONPREF, AT_BUTTON, "Automatically connect to non-preferred networks");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_|BS_DEFPUSH_, 121,128,52,14, IDOK_, AT_BUTTON, "OK");
    dtb_item(&b, WS_CHILD_|WS_VISIBLE_|WS_TABSTOP_, 177,128,52,14, IDCANCEL_, AT_BUTTON, "Cancel");
    DialogBoxIndirectParamW(g_hinst, tb, parent, (PVOID)AdvDlgProc, 0);
}

BOOL WINAPI DllMain(HANDLE h,DWORD r,PVOID x){(void)r;(void)x; if(!g_hinst) g_hinst=(HINSTANCE)h; return TRUE;}
