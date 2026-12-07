/*
 * vwifi.sys - software NDIS 5.0 test miniport emulating an 802.11 adapter.
 *
 * Purpose: let the Windows 2000 WZC service (and therefore wlanapi-compat and
 * the UI above it) exercise the real wireless code path with no radio. The
 * miniport registers as NdisMedium802_3 but answers the 802.11 OIDs WZC issues
 * through ndisuio, serving a controllable in-memory BSS table. Scan / connect /
 * disconnect / auth state are deterministic, so tests are reproducible.
 *
 * SIMULATED: this proves the software stack, not over-the-air behaviour.
 *
 * BUILD: with the Windows 2000 DDK (`build -cZ` in this dir; see sources/README).
 * It is written to DDK/NDIS 5.0 conventions. It was NOT compiled or run in the
 * cloud build environment (no DDK/kernel there); validate on the QEMU guest with
 * the kernel debugger attached (qemu/kernel-debug.md) before trusting it.
 *
 * Controllable via HKLM\SYSTEM\CurrentControlSet\Services\vwifi\Parameters:
 *   Ssid0,Ssid1,...  (REG_SZ)   SSIDs to advertise in scans
 *   Privacy0,...     (REG_DWORD) 1 = WEP/secured, 0 = open
 *   Rssi0,...        (REG_DWORD) signal in -dBm (e.g. 55 => -55 dBm)
 */
#include <ndis.h>
#include "vwifi.h"
#include "vwioctl.h"
#include "wpasupp.h"   /* validated WPA2 crypto + EAPOL-Key layout (AP side here) */

/* The documented, exported channel a miniport uses to pass media data UP to
 * bound protocols. vwifi (the "access point") hands each EAPOL handshake frame
 * to wlset through this; wlset's ProtocolStatus handler picks it off. */
#define VWIFI_STATUS_EAPOL  NDIS_STATUS_MEDIA_SPECIFIC_INDICATION

#define VWIFI_MAX_BSS 16
#define VWIFI_LINK_SPEED 110000      /* 11 Mbps in 100bps units */
#define VWIFI_FRAME_SIZE 1500

typedef struct _VWIFI_ADAPTER {
    NDIS_HANDLE          MiniportHandle;
    NDIS_SPIN_LOCK       Lock;
    UCHAR                MacAddress[6];
    ULONG                InfrastructureMode;  /* Ndis802_11Infrastructure/IBSS */
    ULONG                AuthMode;            /* Ndis802_11AuthModeOpen ... */
    ULONG                WepStatus;
    NDIS_802_11_SSID     DesiredSsid;         /* set by WZC on connect */
    BOOLEAN              Connected;
    ULONG                BssCount;
    ULONG                DiagNotSup;           /* bounded count of logged NOT_SUPPORTED reqs */
    VWIFI_BSS            Bss[VWIFI_MAX_BSS];   /* advertised networks */
    /* --- simulated WPA2 access point (the "air" side of the 4-way handshake) --- */
    int                  ApActive;             /* a handshake is in progress        */
    int                  ApState;              /* 1 sent msg1, 2 sent msg3, 3 done, 9 failed */
    u8                   ApPmk[32];            /* PBKDF2(demo passphrase, SSID)     */
    u8                   ApAnonce[32];
    u8                   ApReplay[8];
    u8                   ApAa[6];              /* AP BSSID (our address to the STA) */
    u8                   ApPtk[48];            /* derived from the STA's msg2 SNonce */
    u8                   ApGtk[16];
    u8                   ApTx[320];            /* the Ethernet/EAPOL frame we push up */
} VWIFI_ADAPTER, *PVWIFI_ADAPTER;

/* Diagnostic breadcrumb codes (read back from the System event log, source
 * "vwifi", after a failed start). Localises WHERE init/the post-init OID
 * handshake dies, since the Code 10 has no runtime visibility otherwise. */
#define VWDIAG_INIT_SETATTR   0xE0000002UL   /* MiniportInitialize reached NdisMSetAttributesEx */
#define VWDIAG_INIT_RETURN    0xE0000003UL   /* MiniportInitialize about to return SUCCESS */
#define VWDIAG_QUERY_NOTSUP   0xE0010000UL   /* | (oid&0xFFFF): a QueryInformation OID we rejected */
#define VWDIAG_SET_NOTSUP     0xE0020000UL   /* | (oid&0xFFFF): a SetInformation OID we rejected */

/* ---- driver-wide globals for the IOCTL control device (\\.\VWIFI) ---- */
static NDIS_HANDLE      g_Wrapper;    /* handle from NdisMInitializeWrapper */
static PVWIFI_ADAPTER   g_Adapter;    /* the (single) adapter, set at init   */
static NDIS_HANDLE      g_DevHandle;  /* NdisMRegisterDevice handle          */
static PDEVICE_OBJECT   g_DevObject;
static PDRIVER_DISPATCH g_MajorFns[IRP_MJ_MAXIMUM_FUNCTION + 1];

/* OIDs this miniport supports (reported via OID_GEN_SUPPORTED_LIST). */
/* Mandatory NDIS statistics OIDs, absent from the freestanding ndis5.h. XP's NDIS 5.1
 * validates the mandatory OID set against OID_GEN_SUPPORTED_LIST during the post-init
 * handshake and fails the miniport with Code 10 when any are missing; W2K's NDIS 5.0
 * does not enforce this, which is why the same driver starts on W2K but not on XP. */
#ifndef OID_GEN_XMIT_OK
#define OID_GEN_XMIT_OK                 0x00020101
#define OID_GEN_RCV_OK                  0x00020102
#define OID_GEN_XMIT_ERROR              0x00020103
#define OID_GEN_RCV_ERROR               0x00020104
#define OID_GEN_RCV_NO_BUFFER           0x00020105
#endif
#ifndef OID_802_3_RCV_ERROR_ALIGNMENT
#define OID_802_3_RCV_ERROR_ALIGNMENT   0x01020101
#define OID_802_3_XMIT_ONE_COLLISION    0x01020102
#define OID_802_3_XMIT_MORE_COLLISIONS  0x01020103
#endif
#ifndef OID_802_11_ADD_KEY
#define OID_802_11_ADD_KEY              0x0D01011D   /* WPA/WPA2 pairwise+group key set */
#endif

/* count of EAPOL (0x888E) frames a bound protocol handed us via NdisSend; the VM
 * test reads this back to confirm wlset's send path really reached the miniport. */
static ULONG g_eapolSent;

static const NDIS_OID g_SupportedOids[] = {
    OID_GEN_SUPPORTED_LIST, OID_GEN_HARDWARE_STATUS, OID_GEN_MEDIA_SUPPORTED,
    OID_GEN_MEDIA_IN_USE, OID_GEN_MAXIMUM_LOOKAHEAD,
    OID_GEN_MAXIMUM_FRAME_SIZE, OID_GEN_LINK_SPEED,
    OID_GEN_TRANSMIT_BUFFER_SPACE, OID_GEN_RECEIVE_BUFFER_SPACE,
    OID_GEN_TRANSMIT_BLOCK_SIZE, OID_GEN_RECEIVE_BLOCK_SIZE,
    OID_GEN_VENDOR_ID, OID_GEN_VENDOR_DESCRIPTION, OID_GEN_VENDOR_DRIVER_VERSION,
    OID_GEN_CURRENT_PACKET_FILTER, OID_GEN_CURRENT_LOOKAHEAD,
    OID_GEN_DRIVER_VERSION, OID_GEN_MAXIMUM_TOTAL_SIZE, OID_GEN_MAC_OPTIONS,
    OID_GEN_MEDIA_CONNECT_STATUS, OID_GEN_MAXIMUM_SEND_PACKETS,
    OID_GEN_PHYSICAL_MEDIUM,
    OID_802_3_PERMANENT_ADDRESS, OID_802_3_CURRENT_ADDRESS,
    OID_802_3_MULTICAST_LIST, OID_802_3_MAXIMUM_LIST_SIZE,
    /* the 802.11 set WZC drives */
    OID_802_11_BSSID, OID_802_11_SSID, OID_802_11_NETWORK_TYPE_IN_USE,
    OID_802_11_RSSI, OID_802_11_INFRASTRUCTURE_MODE, OID_802_11_BSSID_LIST,
    OID_802_11_BSSID_LIST_SCAN, OID_802_11_CONFIGURATION,
    OID_802_11_SUPPORTED_RATES, OID_802_11_AUTHENTICATION_MODE,
    OID_802_11_WEP_STATUS, OID_802_11_ADD_WEP, OID_802_11_REMOVE_WEP,
    OID_802_11_ADD_KEY,
    OID_802_11_DISASSOCIATE, OID_802_11_POWER_MODE, OID_802_11_NETWORK_TYPES_SUPPORTED,
    /* mandatory statistics set (XP init-time validation) */
    OID_GEN_XMIT_OK, OID_GEN_RCV_OK, OID_GEN_XMIT_ERROR, OID_GEN_RCV_ERROR,
    OID_GEN_RCV_NO_BUFFER, OID_802_3_RCV_ERROR_ALIGNMENT,
    OID_802_3_XMIT_ONE_COLLISION, OID_802_3_XMIT_MORE_COLLISIONS
};

/* ---- seed the advertised BSS table (from registry, else defaults) ---- */
static void VwifiLoadBss(PVWIFI_ADAPTER a, NDIS_HANDLE cfg)
{
    /* Default simulated networks if no registry parameters present. These are
     * the SINGLE SOURCE OF TRUTH for the wireless UI: the user-mode WZC shim
     * (wzx.dll) reads this table through the IOCTL control device, so the list
     * the "View Available Networks" dialog shows IS the driver's list.
     *   enc  = Ndis802_11*EncryptionStatus (1=open 0=WEP 4=TKIP/WPA 6=AES/WPA2)
     *   auth = Ndis802_11AuthenticationMode (0=Open 1=Shared 4=WPA-PSK 6=WPA2 7=WPA2-PSK) */
    static const struct { const char *ssid; ULONG enc; LONG rssi; ULONG auth; } def[] = {
        { "Cafe-Guest",  1, -52, 0 },   /* open                      */
        { "HOME-5A2C",   6, -61, 7 },   /* WPA2-PSK (AES), strong    */
        { "eduroam",     6, -74, 6 },   /* WPA2-Enterprise           */
        { "linksys",     0, -68, 1 },   /* WEP (shared key)          */
        { "netgear-7",   4, -80, 4 },   /* WPA-PSK (TKIP), weak      */
    };
    ULONG i;
    a->BssCount = 0;
    for (i = 0; i < sizeof(def)/sizeof(def[0]) && i < VWIFI_MAX_BSS; i++) {
        VWIFI_BSS *b = &a->Bss[a->BssCount++];
        ULONG n = 0; while (def[i].ssid[n]) n++;
        NdisZeroMemory(b, sizeof(*b));
        b->Ssid.SsidLength = n;
        NdisMoveMemory(b->Ssid.Ssid, def[i].ssid, n);
        b->EncStatus = def[i].enc;
        b->AuthMode = def[i].auth;
        b->Privacy = (def[i].enc != Ndis802_11WEPDisabled) ? 1 : 0;  /* 0/1 for OID path */
        b->Rssi = def[i].rssi;
        b->InfrastructureMode = Ndis802_11Infrastructure;
        /* synthetic BSSID 02:00:00:00:00:i */
        b->Bssid[0] = 0x02; b->Bssid[5] = (UCHAR)i;
        b->Channel = 2412000 + i * 5000;  /* kHz */
    }
    (void)cfg; /* registry override hook: read Ssid<i>/Privacy<i>/Rssi<i> here */
}

/* Build the beacon information elements for a BSS, exactly as a real AP would,
 * so the wireless UI classifies security correctly (RSN IE => WPA2, vendor WPA
 * IE => WPA, Privacy capability bit => WEP, nothing => open). Returns IE length. */
static int build_ies(VWIFI_BSS* b, UCHAR* ie)
{
    int n = 0, i; USHORT caps;
    for (i = 0; i < 8; i++) ie[n++] = 0;          /* Timestamp */
    ie[n++] = 0x64; ie[n++] = 0x00;               /* Beacon interval = 100 */
    caps = 0x0001;                                 /* ESS */
    if (b->Privacy) caps |= 0x0010;                /* Privacy */
    ie[n++] = (UCHAR)(caps & 0xff); ie[n++] = (UCHAR)(caps >> 8);
    if (b->EncStatus == 6) {                       /* WPA2 -> RSN IE (id 48) */
        /* AKM 00-0f-ac-02 = PSK, 00-0f-ac-01 = 802.1X; CCMP group+pairwise */
        static const UCHAR rsn[22] = {0x30,0x14,0x01,0x00, 0x00,0x0f,0xac,0x04,
            0x01,0x00, 0x00,0x0f,0xac,0x04, 0x01,0x00, 0x00,0x0f,0xac,0x02, 0x00,0x00};
        for (i = 0; i < 22; i++) ie[n++] = rsn[i];
        if (b->AuthMode != Ndis802_11AuthModeWPA2PSK) ie[n-3] = 0x01;  /* 802.1X AKM */
    } else if (b->EncStatus == 4) {                /* WPA -> vendor IE (id 221) */
        static const UCHAR wpa[24] = {0xdd,0x16,0x00,0x50,0xf2,0x01, 0x01,0x00,
            0x00,0x50,0xf2,0x02, 0x01,0x00, 0x00,0x50,0xf2,0x02, 0x01,0x00, 0x00,0x50,0xf2,0x02};
        for (i = 0; i < 24; i++) ie[n++] = wpa[i];
    }
    return n;                                       /* WEP/open: fixed IEs only */
}

/* ---- build NDIS_802_11_BSSID_LIST (EX entries, with IEs) into caller buffer ---- */
static NDIS_STATUS VwifiQueryBssidList(PVWIFI_ADAPTER a, PVOID buf, ULONG inlen,
                                       PULONG written, PULONG needed)
{
    ULONG i, need, off; UCHAR ieb[64];
    PNDIS_802_11_BSSID_LIST list = (PNDIS_802_11_BSSID_LIST)buf;
    need = 4;                                        /* NumberOfItems */
    for (i = 0; i < a->BssCount; i++) {
        ULONG es = 116 + (ULONG)build_ies(&a->Bss[i], ieb); es = (es + 3) & ~3u; need += es;
    }
    *needed = need;
    if (inlen < need) { *written = 0; return NDIS_STATUS_INVALID_LENGTH; }
    list->NumberOfItems = a->BssCount;
    off = 4;
    for (i = 0; i < a->BssCount; i++) {
        VWIFI_BSS *b = &a->Bss[i];
        UCHAR *e = (PUCHAR)buf + off;
        int il = build_ies(b, ieb);
        ULONG es = 116 + (ULONG)il; es = (es + 3) & ~3u;
        NdisZeroMemory(e, es);
        *(ULONG*)(e + 0)  = es;                      /* Length (to next entry)   */
        NdisMoveMemory(e + 4, b->Bssid, 6);          /* MacAddress               */
        *(ULONG*)(e + 12) = b->Ssid.SsidLength;      /* Ssid.SsidLength          */
        NdisMoveMemory(e + 16, b->Ssid.Ssid, b->Ssid.SsidLength);
        *(ULONG*)(e + 48) = b->Privacy;              /* Privacy                  */
        *(LONG *)(e + 52) = b->Rssi;                 /* Rssi                     */
        *(ULONG*)(e + 56) = Ndis802_11OFDM24;        /* NetworkTypeInUse         */
        *(ULONG*)(e + 60) = 32;                      /* Configuration.Length     */
        *(ULONG*)(e + 72) = b->Channel;              /* DSConfig (channel)       */
        *(ULONG*)(e + 92) = b->InfrastructureMode;   /* InfrastructureMode       */
        e[96] = 0x82; e[97] = 0x84; e[98] = 0x8b; e[99] = 0x96;   /* rates (EX)  */
        *(ULONG*)(e + 112) = (ULONG)il;              /* IELength                 */
        NdisMoveMemory(e + 116, ieb, il);            /* IEs                      */
        off += es;
    }
    *written = need;
    return NDIS_STATUS_SUCCESS;
}

/* ================= simulated WPA2 access point (the "air") =================
 * When the station (wlset) associates to a WPA2 network, vwifi plays the AP:
 * it pushes EAPOL msg1 UP to wlset via a media-specific status indication, wlset
 * answers msg2 DOWN via NdisSend (our SendPackets), we push msg3 up, wlset sends
 * msg4 down. Real crypto both sides (wpacrypt.h), real NDIS both directions.
 * The AP's PSK is fixed (VWIFI_AP_PASSPHRASE): enter it as the network key and
 * the handshake authenticates; enter anything else and msg2's MIC fails, exactly
 * like a real wrong password. */
#define VWIFI_AP_PASSPHRASE "wifiwizard"

static int vwifi_bytesequal(const UCHAR *x, const UCHAR *y, ULONG n);   /* defined below */

/* serial trace to COM1 (shared with wlset; "[vwifi]" prefix distinguishes it) */
static void vsb(unsigned char ch){
    unsigned char s; int g=0;
    do { __asm__ __volatile__("inb %1,%0":"=a"(s):"Nd"((unsigned short)0x3FD)); } while(!(s&0x20) && ++g<200000);
    __asm__ __volatile__("outb %0,%1"::"a"(ch),"Nd"((unsigned short)0x3F8));
}
static void vss(const char* s){ while(*s) vsb((unsigned char)*s++); }
static void vsx(unsigned v){ const char* h="0123456789abcdef"; int i; vsb('0');vsb('x'); for(i=28;i>=0;i-=4) vsb(h[(v>>i)&0xF]); }

static void vap_nonce(u8* n){
    unsigned lo,hi,acc=0x1234567u; int i; volatile int k;
    for(i=0;i<32;i++){ __asm__ __volatile__("rdtsc":"=a"(lo),"=d"(hi));
        acc=(acc*1103515245u+12345u)^lo^(hi<<5); for(k=0;k<19;k++){} n[i]=(u8)(acc>>((i&3)*8)); }
}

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

/* push one EAPOL payload UP to the station as an Ethernet frame via NDIS status */
static void ap_indicate(PVWIFI_ADAPTER a, const u8* eapol, int len){
    int i,j=0;
    for(i=0;i<6;i++) a->ApTx[j++]=a->MacAddress[i];   /* dst = STA */
    for(i=0;i<6;i++) a->ApTx[j++]=a->ApAa[i];         /* src = AP  */
    a->ApTx[j++]=0x88; a->ApTx[j++]=0x8E;             /* ethertype EAPOL */
    for(i=0;i<len && j<(int)sizeof(a->ApTx);i++) a->ApTx[j++]=eapol[i];
    vss("[vwifi] AP -> STA EAPOL len="); vsx((unsigned)len); vss("\n");
    NdisMIndicateStatus(a->MiniportHandle, VWIFI_STATUS_EAPOL, a->ApTx, (UINT)j);
    NdisMIndicateStatusComplete(a->MiniportHandle);
}

/* begin the 4-way handshake: derive the PMK, pick an ANonce, send msg1 up */
static void ap_start(PVWIFI_ADAPTER a){
    u8 m1[256]; int l1,i; ULONG k;
    for(i=0;i<6;i++) a->ApAa[i]=0; a->ApAa[0]=0x02; a->ApAa[5]=0x00;  /* default */
    for(k=0;k<a->BssCount;k++){                                       /* AA = this SSID's BSSID */
        VWIFI_BSS* b=&a->Bss[k];
        if(b->Ssid.SsidLength==a->DesiredSsid.SsidLength &&
           vwifi_bytesequal(b->Ssid.Ssid, a->DesiredSsid.Ssid, b->Ssid.SsidLength)){
            for(i=0;i<6;i++) a->ApAa[i]=b->Bssid[i]; break; }
    }
    pbkdf2_sha1((const u8*)VWIFI_AP_PASSPHRASE, (int)(sizeof(VWIFI_AP_PASSPHRASE)-1),
                a->DesiredSsid.Ssid, (int)a->DesiredSsid.SsidLength, 4096, a->ApPmk, 32);
    vap_nonce(a->ApAnonce);
    for(i=0;i<8;i++) a->ApReplay[i]=0; a->ApReplay[7]=1;
    l1=ap_msg1(a->ApReplay, a->ApAnonce, m1);
    a->ApActive=1; a->ApState=1;
    vss("[vwifi] *** AP: starting WPA2 4-way handshake ***\n");
    ap_indicate(a, m1, l1);
}

/* the station sent us an EAPOL frame (msg2 or msg4): advance the AP side */
static void ap_rx(PVWIFI_ADAPTER a, const u8* eapol, int len){
    int i;
    if(!a->ApActive || len<EK_KDATA) return;
    if(a->ApState==1){                                   /* expect msg2 */
        u8 m3[256]; int l3;
        wpa_ptk(a->ApPmk, a->ApAa, a->MacAddress, a->ApAnonce, eapol+EK_NONCE, a->ApPtk, 48);
        if(!ap_verify_mic(a->ApPtk, eapol, len)){
            vss("[vwifi] msg2 MIC BAD - wrong network key\n"); a->ApState=9; return; }
        vss("[vwifi] msg2 ok (STA authenticated) -> sending msg3\n");
        for(i=0;i<16;i++) a->ApGtk[i]=(u8)(0xE0+i);
        { u8 r2[8]; for(i=0;i<8;i++) r2[i]=a->ApReplay[i]; r2[7]=2;
          l3=ap_msg3(r2, a->ApAnonce, a->ApPtk, a->ApPtk+16, a->ApGtk, 16, 1, m3); }
        a->ApState=2;
        ap_indicate(a, m3, l3);
    } else if(a->ApState==2){                             /* expect msg4 */
        if(!ap_verify_mic(a->ApPtk, eapol, len)){
            vss("[vwifi] msg4 MIC BAD\n"); a->ApState=9; return; }
        vss("[vwifi] *** AP: 4-WAY HANDSHAKE COMPLETE - link authenticated ***\n");
        a->ApState=3;
    }
}

/* ================= NDIS miniport handlers ================= */

static NDIS_STATUS VwifiInitialize(PNDIS_STATUS openErr, PUINT selMedium,
    PNDIS_MEDIUM mediumArray, UINT mediumCount, NDIS_HANDLE adapterCtx,
    NDIS_HANDLE wrapperCfg)
{
    PVWIFI_ADAPTER a; UINT i; NDIS_STATUS st; NDIS_HANDLE cfg;
    static const UCHAR mac[6] = { 0x02,0x00,0x5A,0x11,0x22,0x33 };

    for (i = 0; i < mediumCount; i++)
        if (mediumArray[i] == NdisMedium802_3) break;
    if (i == mediumCount) { *openErr = NDIS_STATUS_UNSUPPORTED_MEDIA; return NDIS_STATUS_UNSUPPORTED_MEDIA; }
    *selMedium = i;

    st = NdisAllocateMemoryWithTag((PVOID*)&a, sizeof(*a), 'FIWV');
    if (st != NDIS_STATUS_SUCCESS) return st;
    NdisZeroMemory(a, sizeof(*a));
    NdisAllocateSpinLock(&a->Lock);
    NdisMoveMemory(a->MacAddress, mac, 6);
    a->InfrastructureMode = Ndis802_11Infrastructure;
    a->AuthMode = Ndis802_11AuthModeOpen;
    a->WepStatus = Ndis802_11WEPDisabled;
    a->Connected = FALSE;

    NdisOpenConfiguration(&st, &cfg, wrapperCfg);
    VwifiLoadBss(a, (st == NDIS_STATUS_SUCCESS) ? cfg : NULL);
    if (st == NDIS_STATUS_SUCCESS) NdisCloseConfiguration(cfg);

    NdisMSetAttributesEx((NDIS_HANDLE)adapterCtx, (NDIS_HANDLE)a, 0,
        NDIS_ATTRIBUTE_DESERIALIZE | NDIS_ATTRIBUTE_NO_HALT_ON_SUSPEND,
        NdisInterfaceInternal);
    a->MiniportHandle = adapterCtx;
    g_Adapter = a;             /* publish to the IOCTL control device */
    /* breadcrumb: init reached SetAttributes (handle now valid for logging) */
    NdisWriteErrorLogEntry(adapterCtx, VWDIAG_INIT_SETATTR, 0);

    /* NOTE: do NOT call NdisMIndicateStatus here.  Indicating status from inside
     * MiniportInitialize (before it returns) is illegal and makes NDIS fail the
     * device start (Code 10).  Media state is reported via
     * OID_GEN_MEDIA_CONNECT_STATUS = NdisMediaStateConnected, which WZC reads on
     * query; a MEDIA_CONNECT indication can be raised later off a timer. */
    /* breadcrumb: init completed successfully (if Code 10 persists past here, the
     * fault is in NDIS's post-init OID handshake, not in MiniportInitialize) */
    NdisWriteErrorLogEntry(adapterCtx, VWDIAG_INIT_RETURN, 0);
    *openErr = NDIS_STATUS_SUCCESS;
    return NDIS_STATUS_SUCCESS;
}

static void VwifiHalt(NDIS_HANDLE ctx)
{
    PVWIFI_ADAPTER a = (PVWIFI_ADAPTER)ctx;
    g_Adapter = NULL;          /* stop serving IOCTLs against freed state */
    NdisFreeSpinLock(&a->Lock);
    NdisFreeMemory(a, sizeof(*a), 0);
}

static NDIS_STATUS VwifiReset(PBOOLEAN addrReset, NDIS_HANDLE ctx)
{ (void)ctx; *addrReset = FALSE; return NDIS_STATUS_SUCCESS; }

static void VwifiSendPackets(NDIS_HANDLE ctx, PPNDIS_PACKET packets, UINT count)
{
    PVWIFI_ADAPTER a = (PVWIFI_ADAPTER)ctx; UINT i;
    /* virtual adapter: accept and complete immediately (no wire). Peek each frame's
     * ethertype (first buffer VA@0x0c, ByteCount@0x14 in the NDIS_BUFFER/MDL) and
     * tally EAPOL frames so the test can prove the protocol's NdisSend arrived. */
    for (i = 0; i < count; i++) {
        PVOID head = *(PVOID*)((PUCHAR)packets[i] + 0x08);   /* Private.Head */
        if (head) {
            PUCHAR va = *(PUCHAR*)((PUCHAR)head + 0x0c);     /* MappedSystemVa */
            ULONG  bc = *(ULONG*)((PUCHAR)head + 0x14);      /* ByteCount */
            if (va && bc >= 14 && va[12] == 0x88 && va[13] == 0x8E) {
                g_eapolSent++;
                ap_rx(a, (const u8*)va + 14, (int)bc - 14);   /* AP side: msg2 / msg4 */
            }
        }
        NdisMSendComplete(a->MiniportHandle, packets[i], NDIS_STATUS_SUCCESS);
    }
}

static NDIS_STATUS VwifiQueryInformation(NDIS_HANDLE ctx, NDIS_OID oid,
    PVOID buf, ULONG inlen, PULONG written, PULONG needed)
{
    PVWIFI_ADAPTER a = (PVWIFI_ADAPTER)ctx;
    NDIS_STATUS st = NDIS_STATUS_SUCCESS;
    ULONG v = 0; PVOID src = &v; ULONG len = sizeof(ULONG);
    *written = 0; *needed = 0;

    switch (oid) {
    case OID_GEN_SUPPORTED_LIST: src = (PVOID)g_SupportedOids; len = sizeof(g_SupportedOids); break;
    case OID_GEN_HARDWARE_STATUS: v = NdisHardwareStatusReady; break;
    case OID_GEN_MEDIA_SUPPORTED:
    case OID_GEN_MEDIA_IN_USE: v = NdisMedium802_3; break;
    case OID_GEN_MAXIMUM_FRAME_SIZE: v = VWIFI_FRAME_SIZE; break;
    /* mandatory: NDIS queries this post-init to size its lookahead buffer; a
     * miniport that rejects it fails to start (Code 10). */
    case OID_GEN_MAXIMUM_LOOKAHEAD: v = VWIFI_FRAME_SIZE; break;
    case OID_GEN_MAXIMUM_TOTAL_SIZE:
    case OID_GEN_TRANSMIT_BLOCK_SIZE:
    case OID_GEN_RECEIVE_BLOCK_SIZE: v = VWIFI_FRAME_SIZE + 14; break;
    case OID_GEN_LINK_SPEED: v = VWIFI_LINK_SPEED; break;
    case OID_GEN_TRANSMIT_BUFFER_SPACE:
    case OID_GEN_RECEIVE_BUFFER_SPACE: v = VWIFI_FRAME_SIZE * 16; break;
    case OID_GEN_VENDOR_ID: v = 0x00005A00; break;
    case OID_GEN_VENDOR_DESCRIPTION: src = (PVOID)"VWIFI Test 802.11 Adapter"; len = 26; break;
    case OID_GEN_VENDOR_DRIVER_VERSION: v = 0x00010000; break;
    case OID_GEN_DRIVER_VERSION: v = 0x0500; len = sizeof(USHORT); break;
    case OID_GEN_MAC_OPTIONS:
        v = NDIS_MAC_OPTION_NO_LOOPBACK | NDIS_MAC_OPTION_TRANSFERS_NOT_PEND; break;
    case OID_GEN_MEDIA_CONNECT_STATUS: v = NdisMediaStateConnected; break;
    case OID_GEN_MAXIMUM_SEND_PACKETS: v = 16; break;
    /* mandatory statistics counters: a virtual adapter has none, report zero. Their
     * presence (and support) is what XP's post-init OID validation requires to start. */
    case OID_GEN_XMIT_OK: case OID_GEN_RCV_OK:
    case OID_GEN_XMIT_ERROR: case OID_GEN_RCV_ERROR: case OID_GEN_RCV_NO_BUFFER:
    case OID_802_3_RCV_ERROR_ALIGNMENT:
    case OID_802_3_XMIT_ONE_COLLISION: case OID_802_3_XMIT_MORE_COLLISIONS:
        v = 0; break;
    /* WZC reads this to classify the adapter as 802.11 wireless (not wired) */
    case OID_GEN_PHYSICAL_MEDIUM: v = NdisPhysicalMediumWirelessLan; break;
    case OID_GEN_CURRENT_PACKET_FILTER:
    case OID_GEN_CURRENT_LOOKAHEAD: v = VWIFI_FRAME_SIZE; break;
    case OID_802_3_PERMANENT_ADDRESS:
    case OID_802_3_CURRENT_ADDRESS: src = a->MacAddress; len = 6; break;
    case OID_802_3_MAXIMUM_LIST_SIZE: v = 32; break;
    /* no multicast addresses programmed: report an empty list (0 bytes) */
    case OID_802_3_MULTICAST_LIST: *written = 0; *needed = 0; return NDIS_STATUS_SUCCESS;

    /* ---- 802.11 ---- */
    case OID_802_11_BSSID_LIST:
        return VwifiQueryBssidList(a, buf, inlen, written, needed);
    case OID_802_11_INFRASTRUCTURE_MODE: v = a->InfrastructureMode; break;
    case OID_802_11_AUTHENTICATION_MODE: v = a->AuthMode; break;
    case OID_802_11_WEP_STATUS: v = a->WepStatus; break;
    case OID_802_11_RSSI: v = (ULONG)(LONG)(a->Connected ? -55 : -100); break;
    case OID_802_11_NETWORK_TYPE_IN_USE: v = Ndis802_11OFDM24; break;
    case OID_802_11_SSID: {
        PNDIS_802_11_SSID s = (PNDIS_802_11_SSID)buf;
        *needed = FIELD_OFFSET(NDIS_802_11_SSID, Ssid) + a->DesiredSsid.SsidLength;
        if (inlen < *needed) return NDIS_STATUS_INVALID_LENGTH;
        s->SsidLength = a->DesiredSsid.SsidLength;
        NdisMoveMemory(s->Ssid, a->DesiredSsid.Ssid, s->SsidLength);
        *written = *needed; return NDIS_STATUS_SUCCESS;
    }
    default:
        /* breadcrumb (bounded): record OIDs we reject, so a missing mandatory
         * query OID that fails the start shows up in the event log. */
        if (a->DiagNotSup < 24) { a->DiagNotSup++;
            NdisWriteErrorLogEntry(a->MiniportHandle, VWDIAG_QUERY_NOTSUP | (oid & 0xFFFF), 0); }
        return NDIS_STATUS_NOT_SUPPORTED;
    }

    *needed = len;
    if (inlen < len) return NDIS_STATUS_INVALID_LENGTH;
    NdisMoveMemory(buf, src, len);
    *written = len;
    return st;
}

static NDIS_STATUS VwifiSetInformation(NDIS_HANDLE ctx, NDIS_OID oid,
    PVOID buf, ULONG inlen, PULONG read, PULONG needed)
{
    PVWIFI_ADAPTER a = (PVWIFI_ADAPTER)ctx;
    *read = 0; *needed = 0;
    switch (oid) {
    case OID_802_11_BSSID_LIST_SCAN:
        /* WZC asks for a scan: our table is static, so just succeed. A real
         * driver would start a scan and later indicate completion. */
        *read = inlen; return NDIS_STATUS_SUCCESS;
    case OID_802_11_INFRASTRUCTURE_MODE:
        if (inlen < sizeof(ULONG)) { *needed = sizeof(ULONG); return NDIS_STATUS_INVALID_LENGTH; }
        a->InfrastructureMode = *(PULONG)buf; *read = sizeof(ULONG); return NDIS_STATUS_SUCCESS;
    case OID_802_11_AUTHENTICATION_MODE:
        if (inlen < sizeof(ULONG)) { *needed = sizeof(ULONG); return NDIS_STATUS_INVALID_LENGTH; }
        a->AuthMode = *(PULONG)buf; *read = sizeof(ULONG); return NDIS_STATUS_SUCCESS;
    case OID_802_11_WEP_STATUS:
        if (inlen < sizeof(ULONG)) { *needed = sizeof(ULONG); return NDIS_STATUS_INVALID_LENGTH; }
        a->WepStatus = *(PULONG)buf; *read = sizeof(ULONG); return NDIS_STATUS_SUCCESS;
    case OID_802_11_SSID: {
        PNDIS_802_11_SSID s = (PNDIS_802_11_SSID)buf;
        if (inlen < FIELD_OFFSET(NDIS_802_11_SSID, Ssid)) { *needed = sizeof(NDIS_802_11_SSID); return NDIS_STATUS_INVALID_LENGTH; }
        a->DesiredSsid.SsidLength = s->SsidLength;
        if (s->SsidLength > 32) return NDIS_STATUS_INVALID_DATA;
        NdisMoveMemory(a->DesiredSsid.Ssid, s->Ssid, s->SsidLength);
        a->Connected = (s->SsidLength != 0);
        /* reflect association to WZC */
        NdisMIndicateStatus(a->MiniportHandle,
            a->Connected ? NDIS_STATUS_MEDIA_CONNECT : NDIS_STATUS_MEDIA_DISCONNECT, NULL, 0);
        NdisMIndicateStatusComplete(a->MiniportHandle);
        /* If this is the WPA2-PSK network, play the access point: run the real
         * 4-way handshake over the air (status indications up, NdisSend down). */
        a->ApActive = 0; a->ApState = 0;
        if (a->Connected && (a->AuthMode == Ndis802_11AuthModeWPA2PSK ||
                             a->AuthMode == Ndis802_11AuthModeWPAPSK))
            ap_start(a);
        *read = inlen; return NDIS_STATUS_SUCCESS;
    }
    case OID_802_11_ADD_KEY:
        /* accept the pairwise TK / group GTK the supplicant derived. The virtual
         * wire isn't encrypted, but the SET must succeed so the key-install path
         * round-trips through real NDIS exactly as it will on hardware. */
        *read = inlen; return NDIS_STATUS_SUCCESS;
    case OID_802_11_ADD_WEP:
    case OID_802_11_REMOVE_WEP:
    case OID_802_11_DISASSOCIATE:
        a->Connected = FALSE; *read = inlen; return NDIS_STATUS_SUCCESS;
    case OID_GEN_CURRENT_PACKET_FILTER:
    case OID_GEN_CURRENT_LOOKAHEAD:
    case OID_802_3_MULTICAST_LIST:
        *read = inlen; return NDIS_STATUS_SUCCESS;
    default:
        if (a->DiagNotSup < 24) { a->DiagNotSup++;
            NdisWriteErrorLogEntry(a->MiniportHandle, VWDIAG_SET_NOTSUP | (oid & 0xFFFF), 0); }
        return NDIS_STATUS_NOT_SUPPORTED;
    }
}

/* ================= IOCTL control device (\\.\VWIFI) =================
 * The real pipe from the user-mode wireless UI (wzx.dll) to this driver: it
 * serves the live BSS table / association state and accepts connect/disconnect,
 * so the UI reflects the DRIVER rather than a second hard-coded network list. */

static int vwifi_bytesequal(const UCHAR *x, const UCHAR *y, ULONG n)
{ ULONG i; for (i = 0; i < n; i++) if (x[i] != y[i]) return 0; return 1; }

static NTSTATUS VwifiComplete(PIRP irp, NTSTATUS st, ULONG info)
{
    VWIRP_STATUS(irp) = st;
    VWIRP_INFORMATION(irp) = info;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return st;
}

static NTSTATUS WINAPI VwifiDispCreateClose(PDEVICE_OBJECT dev, PIRP irp)
{ (void)dev; return VwifiComplete(irp, STATUS_SUCCESS, 0); }

static NTSTATUS WINAPI VwifiDispDeviceControl(PDEVICE_OBJECT dev, PIRP irp)
{
    PVOID sl = VWIRP_CURRENTSTACK(irp);
    ULONG code = VWSL_IOCTL(sl);
    ULONG outlen = VWSL_OUTLEN(sl);
    ULONG inlen = VWSL_INLEN(sl);
    PVOID buf = VWIRP_SYSTEMBUFFER(irp);
    PVWIFI_ADAPTER a = g_Adapter;
    (void)dev;

    if (!a) return VwifiComplete(irp, STATUS_DEVICE_NOT_READY, 0);

    switch (code) {
    case IOCTL_VWIFI_SCAN: {
        VWIFI_IOCTL_SCAN *s = (VWIFI_IOCTL_SCAN *)buf;
        ULONG i, cnt = a->BssCount;
        if (outlen < sizeof(VWIFI_IOCTL_SCAN))
            return VwifiComplete(irp, STATUS_BUFFER_TOO_SMALL, 0);
        NdisZeroMemory(s, sizeof(*s));
        if (cnt > VWIFI_IOCTL_MAXNET) cnt = VWIFI_IOCTL_MAXNET;
        s->Count = cnt;
        for (i = 0; i < cnt; i++) {
            VWIFI_BSS *b = &a->Bss[i];
            VWIFI_IOCTL_NET *n = &s->Net[i];
            NdisMoveMemory(n->Bssid, b->Bssid, 6);
            n->SsidLen = b->Ssid.SsidLength;
            NdisMoveMemory(n->Ssid, b->Ssid.Ssid, b->Ssid.SsidLength);
            n->Rssi = b->Rssi;
            n->EncStatus = b->EncStatus;
            n->AuthMode = b->AuthMode;
            n->Channel = b->Channel;
        }
        return VwifiComplete(irp, STATUS_SUCCESS, sizeof(VWIFI_IOCTL_SCAN));
    }
    case IOCTL_VWIFI_STATE: {
        VWIFI_IOCTL_STATE *st = (VWIFI_IOCTL_STATE *)buf;
        if (outlen < sizeof(VWIFI_IOCTL_STATE))
            return VwifiComplete(irp, STATUS_BUFFER_TOO_SMALL, 0);
        NdisZeroMemory(st, sizeof(*st));
        st->Connected = a->Connected ? 1 : 0;
        st->SsidLen = a->DesiredSsid.SsidLength;
        NdisMoveMemory(st->Ssid, a->DesiredSsid.Ssid, a->DesiredSsid.SsidLength);
        st->Rssi = a->Connected ? -55 : -100;
        st->EncStatus = a->WepStatus;
        st->AuthMode = a->AuthMode;
        return VwifiComplete(irp, STATUS_SUCCESS, sizeof(VWIFI_IOCTL_STATE));
    }
    case IOCTL_VWIFI_CONNECT: {
        VWIFI_IOCTL_CONNECT *cc = (VWIFI_IOCTL_CONNECT *)buf;
        ULONG i;
        if (inlen < sizeof(VWIFI_IOCTL_CONNECT) || cc->SsidLen > 32)
            return VwifiComplete(irp, STATUS_INVALID_PARAMETER, 0);
        a->DesiredSsid.SsidLength = cc->SsidLen;
        NdisMoveMemory(a->DesiredSsid.Ssid, cc->Ssid, cc->SsidLen);
        /* adopt the chosen network's security from the scan table */
        for (i = 0; i < a->BssCount; i++) {
            VWIFI_BSS *b = &a->Bss[i];
            if (b->Ssid.SsidLength == cc->SsidLen &&
                vwifi_bytesequal(b->Ssid.Ssid, cc->Ssid, cc->SsidLen)) {
                a->WepStatus = b->EncStatus;
                a->AuthMode = b->AuthMode;
                break;
            }
        }
        a->Connected = (cc->SsidLen != 0);
        NdisMIndicateStatus(a->MiniportHandle,
            a->Connected ? NDIS_STATUS_MEDIA_CONNECT : NDIS_STATUS_MEDIA_DISCONNECT, NULL, 0);
        NdisMIndicateStatusComplete(a->MiniportHandle);
        return VwifiComplete(irp, STATUS_SUCCESS, 0);
    }
    case IOCTL_VWIFI_DISCONNECT:
        a->Connected = FALSE;
        a->DesiredSsid.SsidLength = 0;
        NdisMIndicateStatus(a->MiniportHandle, NDIS_STATUS_MEDIA_DISCONNECT, NULL, 0);
        NdisMIndicateStatusComplete(a->MiniportHandle);
        return VwifiComplete(irp, STATUS_SUCCESS, 0);
    case IOCTL_VWIFI_EAPOL_CNT:
        if (outlen < sizeof(ULONG)) return VwifiComplete(irp, STATUS_BUFFER_TOO_SMALL, 0);
        *(PULONG)buf = g_eapolSent;
        return VwifiComplete(irp, STATUS_SUCCESS, sizeof(ULONG));
    default:
        return VwifiComplete(irp, STATUS_INVALID_PARAMETER, 0);
    }
}

static void VwifiRegisterControlDevice(void)
{
    static WCHAR devname[] = { '\\','D','e','v','i','c','e','\\','V','W','I','F','I',0 };
    static WCHAR symname[] = { '\\','D','o','s','D','e','v','i','c','e','s','\\','V','W','I','F','I',0 };
    NDIS_STRING ds, ss;
    ds.Buffer = devname; ds.Length = (USHORT)(sizeof(devname) - 2); ds.MaximumLength = (USHORT)sizeof(devname);
    ss.Buffer = symname; ss.Length = (USHORT)(sizeof(symname) - 2); ss.MaximumLength = (USHORT)sizeof(symname);
    g_MajorFns[IRP_MJ_CREATE]         = VwifiDispCreateClose;
    g_MajorFns[IRP_MJ_CLOSE]          = VwifiDispCreateClose;
    g_MajorFns[IRP_MJ_DEVICE_CONTROL] = VwifiDispDeviceControl;
    NdisMRegisterDevice(g_Wrapper, &ds, &ss, g_MajorFns, &g_DevObject, &g_DevHandle);
}

NDIS_STATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    NDIS_HANDLE wrapper;
    NDIS_MINIPORT_CHARACTERISTICS c;
    NDIS_STATUS st;

    NdisMInitializeWrapper(&wrapper, drv, reg, NULL);
    g_Wrapper = wrapper;
    NdisZeroMemory(&c, sizeof(c));
    c.MajorNdisVersion = 5;
    c.MinorNdisVersion = 0;
    c.InitializeHandler = VwifiInitialize;
    c.HaltHandler = VwifiHalt;
    c.ResetHandler = VwifiReset;
    c.QueryInformationHandler = VwifiQueryInformation;
    c.SetInformationHandler = VwifiSetInformation;
    c.SendPacketsHandler = VwifiSendPackets;
    st = NdisMRegisterMiniport(wrapper, &c, sizeof(c));
    if (st != NDIS_STATUS_SUCCESS) { NdisTerminateWrapper(wrapper, NULL); return st; }
    /* expose the control device so the wireless UI can reach the live driver */
    VwifiRegisterControlDevice();
    return st;
}
