/* wlset.sys - minimal NDIS 5.0 PROTOCOL driver: the "wireless set" helper.
 *
 * Windows 2000 has no user-mode way to SET NDIS OIDs (IOCTL_NDIS_QUERY_GLOBAL_STATS
 * is query-only; NDISUIO is XP+). This driver binds to the wireless adapter and does
 * NdisRequest(Set/Query), exposing a \\.\WLSET control device so wzx can drive the
 * association OIDs (SSID / auth mode / encryption / add-key) and make the card connect.
 *
 * Built freestanding (no DDK) with the same clang/lld-link toolchain as vwifi.sys.
 */
#include "ndis5.h"
#include "wpacrypt.h"
#include "wpasupp.h"

/* ---------- types not in ndis5.h (protocol / request / event / unicode) ---------- */
typedef struct _UNISTR { USHORT Length; USHORT MaximumLength; PVOID Buffer; } UNISTR;

typedef enum _NDIS_REQUEST_TYPE { NdisRequestQueryInformation = 0, NdisRequestSetInformation = 1 } NDIS_REQUEST_TYPE;

typedef struct _NDIS_REQUEST {
    UCHAR MacReserved[16];
    NDIS_REQUEST_TYPE RequestType;
    union {
        struct { NDIS_OID Oid; PVOID Buf; UINT BufLen; UINT BytesWritten; UINT BytesNeeded; } QUERY;
        struct { NDIS_OID Oid; PVOID Buf; UINT BufLen; UINT BytesRead;    UINT BytesNeeded; } SET;
    } DATA;
} NDIS_REQUEST, *PNDIS_REQUEST;

typedef UCHAR NDIS_EVENT[0x18];   /* wraps a KEVENT; opaque to us, big enough */

/* NDIS40_PROTOCOL_CHARACTERISTICS - the exact field order NdisRegisterProtocol expects */
typedef struct _PROT_CHARS {
    UCHAR  MajorNdisVersion;      /* 5 */
    UCHAR  MinorNdisVersion;      /* 0 */
    USHORT Filler;
    UINT   Reserved;
    PVOID  OpenAdapterComplete;
    PVOID  CloseAdapterComplete;
    PVOID  SendComplete;
    PVOID  TransferDataComplete;
    PVOID  ResetComplete;
    PVOID  RequestComplete;
    PVOID  Receive;
    PVOID  ReceiveComplete;
    PVOID  Status;
    PVOID  StatusComplete;
    UNISTR Name;
    PVOID  ReceivePacket;
    PVOID  BindAdapter;
    PVOID  UnbindAdapter;
    PVOID  PnPEvent;
    PVOID  Unload;
    /* NDIS50 additions (connection-oriented handlers, unused -> NULL). Declaring
     * 5.0 to match the 5.0 deserialized miniport avoids NDIS 4->5 request thunking. */
    PVOID  CoSendComplete;
    PVOID  CoStatus;
    PVOID  CoReceivePacket;
    PVOID  CoAfRegisterNotify;
} PROT_CHARS;

/* ---------- imports (ndis.sys + ntoskrnl.exe) ---------- */
NDIS_STATUS WINAPI NdisRegisterProtocol(PNDIS_STATUS, PNDIS_HANDLE, PROT_CHARS*, UINT);
VOID        WINAPI NdisDeregisterProtocol(PNDIS_STATUS, NDIS_HANDLE);
VOID        WINAPI NdisOpenAdapter(PNDIS_STATUS, PNDIS_STATUS, PNDIS_HANDLE, PUINT, PVOID, UINT, NDIS_HANDLE, NDIS_HANDLE, PVOID, UINT, PVOID);
VOID        WINAPI NdisCloseAdapter(PNDIS_STATUS, NDIS_HANDLE);
VOID        WINAPI NdisCompleteBindAdapter(NDIS_HANDLE, NDIS_STATUS, NDIS_STATUS);
/* W2K's EXPORTED NdisRequest is 3-arg: (OUT PNDIS_STATUS, IN NDIS_HANDLE binding,
 * IN PNDIS_REQUEST). The familiar 2-arg NdisRequest(binding, req) in the DDK is a
 * header macro that wraps this with a local status. Verified by live kernel trace:
 * the export dispatches via [[arg2]+0]+0x34, so arg2 must be the binding. */
VOID WINAPI NdisRequest(PNDIS_STATUS, NDIS_HANDLE, PNDIS_REQUEST);
VOID        WINAPI NdisMSleep(ULONG);          /* PASSIVE-level sleep, microseconds (NDIS 5.0) */
/* KMUTEX to serialize card access (ntoskrnl, __stdcall). Every OID request must be the
 * only one in flight: do_oid keeps its NDIS_REQUEST on the stack while NDIS holds a
 * pointer to it, so two overlapping callers (the service AND the wizard the tray opens)
 * let one return while its request is still pending -> its stack is reused -> NDIS writes
 * back into freed stack -> NULL/garbage call -> bugcheck 0x1E. One mutex ends that. */
VOID        WINAPI KeInitializeMutex(PVOID, ULONG);
LONG        WINAPI KeWaitForSingleObject(PVOID, ULONG, ULONG, UCHAR, PVOID);
LONG        WINAPI KeReleaseMutex(PVOID, UCHAR);
VOID        WINAPI NdisInitializeEvent(NDIS_EVENT*);
VOID        WINAPI NdisSetEvent(NDIS_EVENT*);
VOID        WINAPI NdisResetEvent(NDIS_EVENT*);
BOOLEAN     WINAPI NdisWaitEvent(NDIS_EVENT*, UINT);
/* --- send/receive for the EAPOL (4-way handshake) frames --- */
VOID    WINAPI NdisAllocatePacketPool(PNDIS_STATUS, PNDIS_HANDLE, UINT, UINT);
VOID    WINAPI NdisFreePacketPool(NDIS_HANDLE);
VOID    WINAPI NdisAllocateBufferPool(PNDIS_STATUS, PNDIS_HANDLE, UINT);
VOID    WINAPI NdisFreeBufferPool(NDIS_HANDLE);
VOID    WINAPI NdisAllocatePacket(PNDIS_STATUS, PVOID*, NDIS_HANDLE);
VOID    WINAPI NdisFreePacket(PVOID);
VOID    WINAPI NdisAllocateBuffer(PNDIS_STATUS, PVOID*, NDIS_HANDLE, PVOID, UINT);
VOID    WINAPI NdisFreeBuffer(PVOID);
VOID    WINAPI NdisSend(PNDIS_STATUS, NDIS_HANDLE, PVOID);
VOID    WINAPI NdisUnchainBufferAtFront(PVOID, PVOID*);
NDIS_STATUS WINAPI NdisAllocateMemoryWithTag(PVOID*, UINT, ULONG);
VOID    WINAPI NdisFreeMemory(PVOID, UINT, UINT);
/* NDIS_PACKET macro helpers we need by hand (offsets on W2K x86):
 * Packet->Private.Head (first buffer) @ 0x04; we chain via NdisAllocateBuffer+
 * our own link. We use the documented NdisChainBufferAtFront via field writes. */
VOID    WINAPI NdisGetFirstBufferFromPacket(PVOID, PVOID*, PVOID*, PUINT, PUINT);
/* --- receive side: query a buffer's VA/len, pull the rest of a frame --- */
VOID    WINAPI NdisQueryBuffer(PVOID, PVOID*, PUINT);
VOID    WINAPI NdisTransferData(PNDIS_STATUS, NDIS_HANDLE, NDIS_HANDLE, UINT, UINT, PVOID, PUINT);

NTSTATUS WINAPI IoCreateDevice(PVOID, ULONG, UNISTR*, ULONG, ULONG, BOOLEAN, PDEVICE_OBJECT*);
NTSTATUS WINAPI IoCreateSymbolicLink(UNISTR*, UNISTR*);
VOID     WINAPI IoDeleteDevice(PDEVICE_OBJECT);
NTSTATUS WINAPI IoDeleteSymbolicLink(UNISTR*);
VOID     WINAPI RtlInitUnicodeString(UNISTR*, const WCHAR*);
/* work-item API: defer received-frame processing from DISPATCH to PASSIVE so the
 * blocking OID key-install (NdisRequest+wait) is legal. W2K exports all three. */
PVOID    WINAPI IoAllocateWorkItem(PDEVICE_OBJECT);
VOID     WINAPI IoQueueWorkItem(PVOID, PVOID, UINT, PVOID);
VOID     WINAPI IoFreeWorkItem(PVOID);

/* ---------- constants ---------- */
#define FILE_DEVICE_UNKNOWN 0x22
#define NDIS_MEDIUM_802_3   0            /* protocols bind 802.11 as 802.3 */
#ifndef STATUS_INVALID_DEVICE_REQUEST
#define STATUS_INVALID_DEVICE_REQUEST 0xC0000010
#endif
#ifndef CTL_CODE
#define CTL_CODE(dt,fn,m,acc) (((dt)<<16)|((acc)<<14)|((fn)<<2)|(m))
#endif
/* DRIVER_OBJECT field offsets (W2K x86): +0x34 DriverUnload, +0x38 MajorFunction[] */
#define DRVOBJ_UNLOAD(d)      (*(PVOID*)((PUCHAR)(d)+0x34))
#define DRVOBJ_MAJORFN(d,i)   (((PVOID*)((PUCHAR)(d)+0x38))[i])

/* \\.\WLSET IOCTLs: in/out buffer = { ULONG oid; ULONG len; UCHAR data[len]; }
 * For BIND, data[] is the adapter's NDIS name as WCHARs ("\Device\{GUID}"). */
#define WLSET_DEVTYPE 0x8010
#define IOCTL_WLSET_SET_OID    CTL_CODE(WLSET_DEVTYPE, 0x900, 0, 0)
#define IOCTL_WLSET_QUERY_OID  CTL_CODE(WLSET_DEVTYPE, 0x901, 0, 0)
#define IOCTL_WLSET_BIND       CTL_CODE(WLSET_DEVTYPE, 0x902, 0, 0)
#define IOCTL_WLSET_WPA_START  CTL_CODE(WLSET_DEVTYPE, 0x903, 0, 0)  /* data = 32B PMK + 6B AP MAC */
#define IOCTL_WLSET_WPA_STATUS CTL_CODE(WLSET_DEVTYPE, 0x904, 0, 0)  /* out = {active,done,fail,state} */
#define IOCTL_WLSET_RX_INJECT  CTL_CODE(WLSET_DEVTYPE, 0x905, 0, 0)  /* in=full eth frame; out=EAPOL reply */
#define IOCTL_WLSET_GETLOG     CTL_CODE(WLSET_DEVTYPE, 0x906, 0, 0)  /* out = the kernel trace text (ring) */

/* ---------- globals ---------- */
static NDIS_HANDLE    g_Protocol;
static NDIS_HANDLE    g_Binding;
static int            g_Bound;
static PDEVICE_OBJECT g_DevObject;
static NDIS_EVENT     g_OpenEvent, g_ReqEvent, g_CloseEvent, g_RxDone;
static NDIS_STATUS    g_OpenStatus, g_ReqStatus;
static unsigned long  g_oidLock[8];   /* KMUTEX storage (32 bytes, non-paged global); serializes do_oid */
/* --- WPA2 4-way handshake supplicant state --- */
static NDIS_HANDLE    g_PktPool, g_BufPool;
static WPA_SUPP       g_supp;
static int            g_wpa_active, g_wpa_done, g_wpa_fail;
static int            g_pairwise_installed, g_gtk_installed;
static u8             g_sta_mac[6], g_ap_mac[6];
static PVOID          g_sendPkt, g_sendBuf, g_sendMem;   /* one pending EAPOL send (sequential) */
static int            g_sendTotal;
/* one pending NdisTransferData (lookahead receive path), freed in PrTransferComplete */
static PVOID          g_xferPkt, g_xferBuf, g_xferMem;
static int            g_xferLen;
static u8             g_xferHdr[14];
/* last EAPOL payload we transmitted (so the VM test harness can read msg2/msg4 back) */
static u8             g_lastTx[256]; static int g_lastTxLen;

#define OID_802_11_ADD_KEY 0x0D01011Du
#define OID_802_11_ASSOCIATION_INFORMATION 0x0D01011Eu
#define ETHERTYPE_EAPOL 0x888E
static int g_assoc_tried;   /* queried the card's assoc-request IE yet this connection? */
static u8  g_capt_ie[128]; static int g_capt_len;   /* the card's captured assoc-request RSN/WPA IE (0 = none) */
static int g_hs_round;      /* msg1 counter this connection; selects the round-robin msg2 IE */
/* Candidate msg2 RSN IEs, tried round-robin until the AP accepts one. msg2's key data
 * must byte-match the IE the STA associated with; the only field that realistically
 * differs between routers is the GROUP cipher: WPA2-only advertises CCMP (00-0f-ac-04),
 * a mixed WPA/WPA2 router (Orange/Livebox) advertises TKIP (00-0f-ac-02). Pairwise is
 * CCMP and AKM is PSK in both. */
static const u8 RSN_CCMP_GRP[]={0x30,0x14,0x01,0x00, 0x00,0x0f,0xac,0x04, 0x01,0x00, 0x00,0x0f,0xac,0x04, 0x01,0x00, 0x00,0x0f,0xac,0x02, 0x00,0x00};
static const u8 RSN_TKIP_GRP[]={0x30,0x14,0x01,0x00, 0x00,0x0f,0xac,0x02, 0x01,0x00, 0x00,0x0f,0xac,0x04, 0x01,0x00, 0x00,0x0f,0xac,0x02, 0x00,0x00};

/* forward decls */
static NDIS_STATUS do_oid(NDIS_HANDLE,NDIS_REQUEST_TYPE,NDIS_OID,PVOID,UINT,UINT*);
static void queue_rx_frame(const u8* frame, int len);   /* defer a received EAPOL frame to PASSIVE */

/* ---- kernel serial log to COM1 (0x3F8) -> captured in the host serial.log.
 * Direct UART port I/O so we can trace the bind path across a bugcheck. ---- */
/* ring buffer copy of the whole trace, so the log can be read back from user mode
 * (\\.\WLSET IOCTL_WLSET_GETLOG) on a real machine that has no serial capture. */
static char     g_log[16384];
static unsigned g_logpos;
static int      g_logwrap;
static void sbyte(unsigned char c){
    int i; unsigned char s;
    g_log[g_logpos++] = (char)c;                       /* capture first, always */
    if(g_logpos >= sizeof(g_log)){ g_logpos = 0; g_logwrap = 1; }
    for(i=0;i<200000;i++){ __asm__ volatile("inb %1,%0":"=a"(s):"Nd"((unsigned short)0x3FD)); if(s&0x20) break; }
    __asm__ volatile("outb %0,%1"::"a"(c),"Nd"((unsigned short)0x3F8));
}
static void sstr(const char* s){ while(*s){ if(*s=='\n') sbyte('\r'); sbyte((unsigned char)*s++); } }
static void shex(unsigned int v){ int i; char b[11]; b[0]='0';b[1]='x'; for(i=9;i>=2;i--){ b[i]="0123456789abcdef"[v&0xF]; v>>=4; } b[10]=0; sstr(b); }
/* dump a 6-byte MAC as aa:bb:cc:dd:ee:ff -- for pinning the handshake MIC inputs */
static void smac(const unsigned char* m){ int i; char b[18]; for(i=0;i<6;i++){ b[i*3]="0123456789abcdef"[m[i]>>4]; b[i*3+1]="0123456789abcdef"[m[i]&0xF]; if(i<5) b[i*3+2]=':'; } b[17]=0; sstr(b); }

static void zero(PVOID p, int n){ PUCHAR b=(PUCHAR)p; int i; for(i=0;i<n;i++) b[i]=0; }

/* ---- debug trace points ----
 * QEMU's gdb stub does NOT trap a guest-embedded int3 to the debugger (it
 * delivers it to the guest, which bugchecks without a kernel debugger). So
 * DBGBRK just logs the tag+value to the serial trace, which is the reliable
 * channel here. (Kernel breakpoints are set from w2kdbg.py at addresses.) */
#ifdef WLSET_DEBUG
#define DBGBRK(tag,val) do{ sstr("[wlset] @"); shex((unsigned)(tag)); sstr("="); shex((unsigned)(val)); sstr("\n"); }while(0)
#else
#define DBGBRK(tag,val) ((void)0)
#endif

/* ---------- synchronous OID request over a binding ---------- */
static NDIS_STATUS do_oid(NDIS_HANDLE bind, NDIS_REQUEST_TYPE type, NDIS_OID oid,
                          PVOID buf, UINT len, UINT* outBytes){
    NDIS_REQUEST req; NDIS_STATUS st;
    if(!bind){ if(outBytes) *outBytes=0; return NDIS_STATUS_FAILURE; }  /* adapter gone */
    KeWaitForSingleObject((PVOID)g_oidLock, 0, 0, 0, 0);   /* one OID request in flight at a time */
    zero(&req, sizeof(req));
    req.RequestType = type;
    req.DATA.SET.Oid = oid;                 /* QUERY/SET overlap on Oid/Buf/BufLen */
    req.DATA.SET.Buf = buf;
    req.DATA.SET.BufLen = len;
    NdisResetEvent(&g_ReqEvent);
    sstr("\n[wlset] do_oid type="); shex((unsigned int)type); sstr(" oid="); shex((unsigned int)oid); sstr(" len="); shex(len); sstr(" NdisRequest\n");
    DBGBRK(3, bind);           /* eax=binding handle; step NdisRequest from here to find the fault */
    st = NDIS_STATUS_PENDING;
    NdisRequest(&st, bind, &req);   /* 3-arg export: (Status, Binding, Request) */
    sstr("[wlset] NdisRequest ret="); shex((unsigned int)st); sstr("\n");
    if(st == NDIS_STATUS_PENDING){ NdisWaitEvent(&g_ReqEvent, 8000); st = g_ReqStatus; sstr("[wlset] req done="); shex((unsigned int)st); sstr("\n"); }
    if(outBytes) *outBytes = (type==NdisRequestQueryInformation)
                             ? req.DATA.QUERY.BytesWritten : req.DATA.SET.BytesRead;
    KeReleaseMutex((PVOID)g_oidLock, 0);
    return st;
}

/* ========================= EAPOL frame I/O + WPA2 =========================
 * The 4-way handshake needs the helper to send/receive raw EAPOL-Key frames
 * (ethertype 0x888E) on the bound adapter. The handshake crypto/state machine
 * lives in wpasupp.h (validated against RFC vectors + a reference AP); here we
 * only move the frames and install the derived keys via OID_802_11_ADD_KEY. */
static void km_copy(PVOID d,const void* s,int n){ PUCHAR a=d; const unsigned char* b=(const unsigned char*)s; int i; for(i=0;i<n;i++)a[i]=b[i]; }

/* chain a single NDIS_BUFFER onto an NDIS_PACKET (W2K x86 Private layout) */
static void chain_buffer(PVOID pkt, PVOID buf){
    *(PVOID*)buf = 0;                           /* MDL->Next = NULL */
    *(PVOID*)((PUCHAR)pkt+0x08) = buf;          /* Private.Head = buf */
    *(PVOID*)((PUCHAR)pkt+0x0c) = buf;          /* Private.Tail = buf */
    *(PUCHAR)((PUCHAR)pkt+0x1c) = 0;            /* Private.ValidCounts = FALSE */
}
static void free_send(void){
    if(g_sendBuf) NdisFreeBuffer(g_sendBuf);
    if(g_sendMem) NdisFreeMemory(g_sendMem,(UINT)g_sendTotal,0);
    if(g_sendPkt) NdisFreePacket(g_sendPkt);
    g_sendPkt=g_sendBuf=g_sendMem=0; g_sendTotal=0;
}
/* send one EAPOL payload to the AP (prepends dst=AP, src=STA, ethertype=EAPOL) */
static void send_eapol(const u8* eapol, int len){
    NDIS_STATUS st; PVOID pkt=0,buf=0,mem=0; int total=14+len,i;
    if(len<=0 || len>512 || !g_Bound || !g_Binding) return;
    if(len<=(int)sizeof(g_lastTx)){ km_copy(g_lastTx,eapol,len); g_lastTxLen=len; }  /* for the VM test */
    if(NdisAllocateMemoryWithTag(&mem,(UINT)total,'tslw')!=NDIS_STATUS_SUCCESS || !mem) return;
    for(i=0;i<6;i++){ ((PUCHAR)mem)[i]=g_ap_mac[i]; ((PUCHAR)mem)[6+i]=g_sta_mac[i]; }
    ((PUCHAR)mem)[12]=0x88; ((PUCHAR)mem)[13]=0x8E;
    km_copy((PUCHAR)mem+14, eapol, len);
    NdisAllocatePacket(&st,&pkt,g_PktPool); if(st!=NDIS_STATUS_SUCCESS||!pkt){ NdisFreeMemory(mem,(UINT)total,0); return; }
    NdisAllocateBuffer(&st,&buf,g_BufPool,mem,(UINT)total); if(st!=NDIS_STATUS_SUCCESS||!buf){ NdisFreePacket(pkt); NdisFreeMemory(mem,(UINT)total,0); return; }
    chain_buffer(pkt,buf);
    g_sendPkt=pkt; g_sendBuf=buf; g_sendMem=mem; g_sendTotal=total;
    sstr("[wlset] send_eapol len="); shex((unsigned)len); sstr("\n");
    NdisSend(&st,g_Binding,pkt);
    sstr("[wlset] NdisSend st="); shex((unsigned)st); sstr("\n");  /* SUCCESS/PENDING = on the wire; anything else = msg2 never left */
    if(st!=NDIS_STATUS_PENDING) free_send();   /* else PrSendComplete frees */
}

/* ---- pools for the EAPOL packet/buffer descriptors (one-time) ----
 * NOTE: on W2K, NdisAllocateBufferPool returns a NULL handle BY DESIGN (verified
 * by disassembly: it just zeroes *Status and *PoolHandle). Buffer pools aren't
 * real objects there -- NdisAllocateBuffer ignores the handle and calls
 * IoAllocateMdl. So we require only the packet pool; a NULL buffer pool is normal
 * and is passed straight through to NdisAllocateBuffer. */
static int init_pools(void){
    NDIS_STATUS st=NDIS_STATUS_SUCCESS;
    if(g_PktPool) return 1;
    NdisAllocatePacketPool(&st,&g_PktPool,16,0);
    NdisAllocateBufferPool(&st,&g_BufPool,16);   /* g_BufPool legitimately stays NULL on W2K */
    sstr("[wlset] pools pkt="); shex((unsigned)g_PktPool); sstr(" buf="); shex((unsigned)g_BufPool); sstr("\n");
    return g_PktPool ? 1 : 0;
}

/* ---- generate a 32-byte SNonce (RDTSC-mixed; uniqueness is what matters) ---- */
static void gen_nonce(u8* n){
    unsigned lo,hi,acc=0x9E3779B9u; int i; volatile int k;
    for(i=0;i<32;i++){
        __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
        acc = (acc*1103515245u+12345u) ^ lo ^ (hi<<7);
        for(k=0;k<17;k++){}
        n[i]=(u8)(acc >> ((i&3)*8));
    }
}
/* install a key via OID_802_11_ADD_KEY (pairwise TK, or group GTK) */
static void install_key(int pairwise,const u8* bssid,int keyid,const u8* key,int keylen){
    u8 b[72]; int i; UINT br;
    for(i=0;i<72;i++) b[i]=0;
    *(ULONG*)(b+0)=(ULONG)(32+keylen);                       /* Length */
    *(ULONG*)(b+4)= pairwise ? 0xC0000000u : (ULONG)(keyid & 0x3); /* KeyIndex */
    *(ULONG*)(b+8)=(ULONG)keylen;                            /* KeyLength */
    for(i=0;i<6;i++) b[12+i]=bssid[i];                       /* BSSID @0x0C */
    for(i=0;i<keylen && i<32;i++) b[32+i]=key[i];            /* KeyMaterial @0x20 */
    do_oid(g_Binding,NdisRequestSetInformation,OID_802_11_ADD_KEY,b,(UINT)(32+keylen),&br);
    sstr("[wlset] install_key pw="); shex((unsigned)pairwise); sstr(" len="); shex((unsigned)keylen); sstr("\n");
}
/* Capture the card's OWN association-request RSN/WPA IE so msg2 can echo it exactly.
 * The 4-way handshake requires msg2's key data to equal the IE the STA associated
 * with; a mixed WPA/WPA2 AP (e.g. an Orange Livebox, whose group cipher is TKIP)
 * rejects a hardcoded CCMP-group IE and restarts the handshake forever. We read
 * OID_802_11_ASSOCIATION_INFORMATION, find the request IEs and copy out the first
 * RSN (0x30) or WPA (dd 00:50:f2:01) element. If the card can't supply it we leave
 * assoc_ie_len=0 and the supplicant keeps its built-in IE (no change on cards that
 * already work). Runs at PASSIVE (rx_worker), where this blocking OID is legal. */
static void capture_assoc_ie(void){
    u8 ai[512]; UINT br=0; NDIS_STATUS st; ULONG rlen=0, roff=0; int i, lo, hi;
    g_capt_len=0;
    st = do_oid(g_Binding, NdisRequestQueryInformation, OID_802_11_ASSOCIATION_INFORMATION, ai, sizeof(ai), &br);
    sstr("[wlset] assoc-info qs="); shex((unsigned)st); sstr(" br="); shex((unsigned)br); sstr("\n");
    if(st!=NDIS_STATUS_SUCCESS || br < 28) return;
    rlen = *(ULONG*)(ai+20);   /* RequestIELength  */
    roff = *(ULONG*)(ai+24);   /* OffsetRequestIEs */
    lo=0; hi=(int)br;          /* bound the scan to the request region when sane, else scan all */
    if(roff>=28 && roff<br && rlen>0 && (roff+rlen)<=br){ lo=(int)roff; hi=(int)(roff+rlen); }
    for(i=lo; i+2<=hi; ){
        int id=ai[i], len=ai[i+1], k, n;
        if(i+2+len>hi) break;
        if(id==0x30 || (id==0xdd && len>=4 && ai[i+2]==0x00 && ai[i+3]==0x50 && ai[i+4]==0xf2 && ai[i+5]==0x01)){
            n=len+2; if(n>128) n=128;
            for(k=0;k<n;k++) g_capt_ie[k]=ai[i+k];
            g_capt_len=n;
            break;
        }
        i += 2+len;
    }
    sstr("[wlset] assoc-IE len="); shex((unsigned)g_capt_len);
    if(g_capt_len>=8 && g_capt_ie[0]==0x30){ sstr(" rsn-group="); shex((unsigned)g_capt_ie[7]); } /* 04=CCMP 02=TKIP */
    sstr("\n");
}
/* Load this round's candidate msg2 RSN IE into the supplicant. Round-robin over the
 * card's captured IE (when we have it) and the two standard group-cipher variants, so
 * that whichever the router expects is tried within a few of its own retransmits. */
static void pick_msg2_ie(int round){
    int sel=round%3, n, k; const u8* ie;
    if(sel==0 && g_capt_len>0){ ie=g_capt_ie; n=g_capt_len; sstr("[wlset] msg2 IE = captured assoc IE\n"); }
    else if(sel==2){ ie=RSN_TKIP_GRP; n=(int)sizeof(RSN_TKIP_GRP); sstr("[wlset] msg2 IE = TKIP-group (mixed WPA/WPA2)\n"); }
    else           { ie=RSN_CCMP_GRP; n=(int)sizeof(RSN_CCMP_GRP); sstr("[wlset] msg2 IE = CCMP-group (WPA2-only)\n"); }
    if(n>128) n=128;
    for(k=0;k<n;k++) g_supp.assoc_ie[k]=ie[k];
    g_supp.assoc_ie_len=n;
}
/* process one received EAPOL payload (drives the handshake) */
static void eapol_rx(const u8* eapol, int len){
    u8 resp[256]; int rl, ki; static const u8 bcast[6]={0xff,0xff,0xff,0xff,0xff,0xff};
    /* keep processing after g_wpa_done: TKIP delivers the GTK in a separate
     * group-key handshake that arrives AFTER the pairwise 4-way completes. */
    if(!g_wpa_active || len<99) return;
    ki=(eapol[5]<<8)|eapol[6];
    sstr("[wlset] eapol_rx len="); shex((unsigned)len); sstr(" ki="); shex((unsigned)ki); sstr("\n");
    if(!g_assoc_tried){ g_assoc_tried=1; capture_assoc_ie(); }   /* learn the card's real assoc IE once per connection */
    /* msg1 = ACK set, MIC clear. The router rejects msg2 and restarts (fresh ANonce,
     * fresh "media connect") whenever msg2's RSN IE doesn't byte-match what the card
     * associated with. We don't always know that IE for certain, so cycle the candidate
     * IE each msg1 until one is accepted. Give up after a bounded number of attempts so a
     * genuinely wrong network can't loop forever (and the trace stays readable). */
    if((ki&0x0080) && !(ki&0x0100) && !g_wpa_done){
        if(g_hs_round>=12){
            if(!g_wpa_fail){
                ULONG dz=0; UINT br2=0;
                sstr("[wlset] *** handshake FAILED (bad key?) -> DISASSOCIATE so the card reports not-connected ***\n");
                /* The AP keeps rejecting msg2: almost always the pre-shared key is wrong
                 * (a partial/old passphrase saved for this SSID). If we just stop here, the
                 * card stays L2-associated (media=up) with no real link -- and that fake
                 * "connected" is what makes the UI adopt it instead of letting the user type
                 * the real password, and makes the tray flap connected/disconnected. Drop
                 * the association so the state is honest: not connected. The user's own
                 * connect (full passphrase) then runs for real and, on success, saves the
                 * correct key so auto-reconnect works from then on. */
                do_oid(g_Binding, NdisRequestSetInformation, 0x0D010114u /*OID_802_11_DISASSOCIATE*/, &dz, 4, &br2);
            }
            g_wpa_fail=1; return;                 /* stop answering -> ends the re-assoc storm */
        }
        pick_msg2_ie(g_hs_round); g_hs_round++;
    }
    rl = wpa_supp_rx(&g_supp, eapol, len, resp);
    if(g_supp.state==-1){
        if(g_wpa_done){ g_supp.state=4; return; }  /* already connected: ignore a stray bad-MIC frame */
        g_wpa_fail=1; sstr("[wlset] handshake MIC FAIL\n"); return;
    }
    if(rl>0){
        sstr("[wlset] diag resp anonce0="); shex((unsigned)g_supp.anonce[0]);
        sstr(" snonce0="); shex((unsigned)g_supp.snonce[0]);
        sstr(" mic0="); shex((unsigned)resp[81]); sstr(" mic1="); shex((unsigned)resp[82]); sstr("\n");
        send_eapol(resp, rl);
    }
    /* Install the pairwise key ONCE per connection.  We must NOT re-issue ADD_KEY
     * on the rapid re-key loop a mixed-mode AP produces: this card's driver faults
     * when its crypto engine is reprogrammed repeatedly (that was the boot crash).
     * A mixed-mode AP therefore can't be made to work on this card - use a
     * single-cipher (WPA2-only) network instead. */
    if(g_supp.state==4 && !g_pairwise_installed){
        /* settle before programming the card's crypto engine: some USB cards fault
         * if hit with ADD_KEY too soon after the handshake.  The logged pause also
         * lets the live-log mirror capture exactly how far we got. */
        sstr("[wlset] >>> settling, then PAIRWISE key-install <<<\n");
        NdisMSleep(300000);                       /* 300 ms at PASSIVE */
        sstr("[wlset] >>> installing PAIRWISE key now <<<\n");
        if(g_supp.ver==1){
            /* TKIP: NDIS wants TK(16) || Tx-MIC(8) || Rx-MIC(8); the STA's Tx MIC
             * is PTK[56:64] (STA->AP) and Rx MIC is PTK[48:56] (AP->STA), i.e. the
             * two Michael keys are swapped relative to the PTK layout. */
            u8 tk[32]; int i;
            for(i=0;i<16;i++) tk[i]    = g_supp.ptk[32+i];  /* TEK   */
            for(i=0;i<8;i++)  tk[16+i] = g_supp.ptk[56+i];  /* Tx MIC (STA->AP) */
            for(i=0;i<8;i++)  tk[24+i] = g_supp.ptk[48+i];  /* Rx MIC (AP->STA) */
            install_key(1, g_ap_mac, 0, tk, 32);
        } else {
            install_key(1, g_ap_mac, 0, g_supp.ptk+32, 16); /* CCMP: 128-bit TK */
        }
        g_pairwise_installed=1;
        g_wpa_done=1; sstr("[wlset] *** 4-WAY HANDSHAKE COMPLETE ***\n");
    }
    if(g_supp.gtk_len>0 && !g_gtk_installed){
        sstr("[wlset] >>> settling, then GROUP key-install <<<\n");
        NdisMSleep(300000);                       /* 300 ms at PASSIVE */
        sstr("[wlset] >>> installing GROUP key now <<<\n");
        if(g_supp.ver==1 && g_supp.gtk_len==32){
            /* TKIP group key: swap the two Michael MIC keys, same as the pairwise key */
            u8 gk[32]; int i;
            for(i=0;i<16;i++) gk[i]    = g_supp.gtk[i];
            for(i=0;i<8;i++)  gk[16+i] = g_supp.gtk[24+i];
            for(i=0;i<8;i++)  gk[24+i] = g_supp.gtk[16+i];
            install_key(0, bcast, g_supp.gtk_id, gk, 32);
        } else {
            install_key(0, bcast, g_supp.gtk_id, g_supp.gtk, g_supp.gtk_len);
        }
        g_gtk_installed=1; sstr("[wlset] group key installed\n");
    }
}
/* pull a received frame's bytes out and dispatch EAPOL (ethertype 0x888E) */
static void handle_rx_frame(const u8* eth, int ethlen){
    int i, changed=0;
    if(ethlen<14+99) return;
    if(!(eth[12]==0x88 && eth[13]==0x8E)) return;       /* not EAPOL */
    /* Pin the handshake's MIC inputs to the addresses the AP ACTUALLY uses, taken
     * straight from the frame it just sent us: eth[0..5] = our STA MAC as the AP
     * addresses us (the true SPA), eth[6..11] = the AP's real transmitter MAC (the
     * true AA). We armed the supplicant with the *scan* BSSID, but an Orange box
     * advertises several BSSIDs and band-steers, so the AP we actually associate to
     * can differ from the scanned one. If so, every msg2 is addressed to -- and keyed
     * for -- the wrong AP, the real AP never accepts it, and it resends msg1 forever
     * (exactly the loop we saw). Adopt the live addresses (dst only when unicast) so
     * SPA/AA and the msg2 destination always match the AP on the other end. This is a
     * no-op once they already agree (e.g. the single-BSSID Ralink test box). */
    if(g_wpa_active){
        if(!(eth[0]&0x01)){
            for(i=0;i<6;i++) if(g_sta_mac[i]!=eth[i]){ g_sta_mac[i]=eth[i]; g_supp.spa[i]=eth[i]; changed=1; }
        }
        for(i=0;i<6;i++) if(g_ap_mac[i]!=eth[6+i]){ g_ap_mac[i]=eth[6+i]; g_supp.aa[i]=eth[6+i]; changed=1; }
        if(changed){ sstr("[wlset] MAC adopt from rx: sta="); smac(g_sta_mac); sstr(" ap="); smac(g_ap_mac); sstr("\n"); }
    }
    eapol_rx(eth+14, ethlen-14);
}

/* ---------- protocol completion / required handlers ---------- */
static VOID WINAPI PrOpenComplete(NDIS_HANDLE ctx, NDIS_STATUS st, NDIS_STATUS oe){
    (void)ctx;(void)oe; g_OpenStatus = st; NdisSetEvent(&g_OpenEvent); }
static VOID WINAPI PrCloseComplete(NDIS_HANDLE ctx, NDIS_STATUS st){
    (void)ctx;(void)st; NdisSetEvent(&g_CloseEvent); }
static VOID WINAPI PrRequestComplete(NDIS_HANDLE ctx, PNDIS_REQUEST req, NDIS_STATUS st){
    (void)ctx;(void)req; sstr("[wlset] PrRequestComplete st="); shex((unsigned int)st); sstr("\n");
    g_ReqStatus = st; NdisSetEvent(&g_ReqEvent); }
static VOID WINAPI PrSendComplete(NDIS_HANDLE a, PVOID b, NDIS_STATUS c){
    (void)a;(void)b; sstr("[wlset] PrSendComplete st="); shex((unsigned int)c); sstr("\n");
    free_send(); }   /* release the EAPOL send we queued */

/* NdisTransferData completed asynchronously: finish the frame we started in PrReceive */
static VOID WINAPI PrTransferComplete(NDIS_HANDLE a, PVOID b, NDIS_STATUS c, UINT d){
    (void)a;(void)b;
    if(c==NDIS_STATUS_SUCCESS && g_xferMem && d>0){
        static u8 fr[768]; int n=(int)d; if(n>(int)sizeof(fr)-14) n=(int)sizeof(fr)-14;
        km_copy(fr, g_xferHdr, 14); km_copy(fr+14, g_xferMem, n);
        queue_rx_frame(fr, 14+n);
    }
    if(g_xferBuf) NdisFreeBuffer(g_xferBuf);
    if(g_xferMem) NdisFreeMemory(g_xferMem,(UINT)g_xferLen,0);
    if(g_xferPkt) NdisFreePacket(g_xferPkt);
    g_xferPkt=g_xferBuf=g_xferMem=0; g_xferLen=0;
}
static VOID WINAPI PrResetComplete(NDIS_HANDLE a, NDIS_STATUS b){ (void)a;(void)b; }

/* Legacy/serialized receive: header + lookahead. If the whole frame is present
 * we process it directly; otherwise pull the rest with NdisTransferData. */
static NDIS_STATUS WINAPI PrReceive(NDIS_HANDLE ctx, NDIS_HANDLE macCtx, PVOID hdr, UINT hdrlen,
                                    PVOID look, UINT looklen, UINT pktlen){
    static u8 fr[768]; PUCHAR h=(PUCHAR)hdr;
    (void)ctx;
    if(hdrlen!=14 || !hdr) return NDIS_STATUS_SUCCESS;
    if(!(h[12]==0x88 && h[13]==0x8E)) return NDIS_STATUS_SUCCESS;   /* only EAPOL */
    sstr("[wlset] PrReceive EAPOL look="); shex((unsigned)looklen); sstr(" pkt="); shex((unsigned)pktlen); sstr("\n");
    if(looklen>=pktlen){                                            /* whole frame in lookahead */
        int n=(int)pktlen; if(n>(int)sizeof(fr)-14) n=(int)sizeof(fr)-14;
        km_copy(fr, h, 14); km_copy(fr+14, look, n);
        queue_rx_frame(fr, 14+n);
        return NDIS_STATUS_SUCCESS;
    }
    /* need the remainder: set up a receive packet and transfer into it */
    if(g_xferMem || !g_PktPool) return NDIS_STATUS_SUCCESS;  /* one at a time (buf pool NULL on W2K) */
    { NDIS_STATUS st; UINT xfer=0; PVOID p=0,b=0,mem=0; int total=(int)pktlen;
      if(total<=0 || total>700) return NDIS_STATUS_SUCCESS;
      if(NdisAllocateMemoryWithTag(&mem,(UINT)total,'xslw')!=NDIS_STATUS_SUCCESS || !mem) return NDIS_STATUS_SUCCESS;
      NdisAllocatePacket(&st,&p,g_PktPool); if(st!=NDIS_STATUS_SUCCESS||!p){ NdisFreeMemory(mem,(UINT)total,0); return NDIS_STATUS_SUCCESS; }
      NdisAllocateBuffer(&st,&b,g_BufPool,mem,(UINT)total); if(st!=NDIS_STATUS_SUCCESS||!b){ NdisFreePacket(p); NdisFreeMemory(mem,(UINT)total,0); return NDIS_STATUS_SUCCESS; }
      chain_buffer(p,b);
      km_copy(g_xferHdr,h,14);
      g_xferPkt=p; g_xferBuf=b; g_xferMem=mem; g_xferLen=total;
      NdisTransferData(&st,g_Binding,macCtx,0,(UINT)pktlen,p,&xfer);
      if(st!=NDIS_STATUS_PENDING){          /* synchronous: finish now */
          PrTransferComplete(ctx,p,st,xfer);
      }
    }
    return NDIS_STATUS_SUCCESS;
}
static VOID WINAPI PrReceiveComplete(NDIS_HANDLE a){ (void)a; }

/* A received EAPOL frame copied out for PASSIVE-level processing. */
typedef struct _RXW { PVOID wi; int len; u8 frame[768]; } RXW;

/* Work routine: runs at PASSIVE_LEVEL, where the handshake's blocking OID
 * key-install (NdisRequest + NdisWaitEvent) is legal. */
static VOID WINAPI rx_worker(PDEVICE_OBJECT dev, PVOID context){
    RXW* w=(RXW*)context; PVOID wi=w->wi; (void)dev;
    handle_rx_frame(w->frame, w->len);
    NdisSetEvent(&g_RxDone);                      /* lets the VM test wait for us */
    NdisFreeMemory(w, sizeof(RXW), 0);
    IoFreeWorkItem(wi);
}

/* Copy a received EAPOL Ethernet frame and defer it to a PASSIVE work item,
 * where the handshake's blocking OID key-install is legal. Safe to call from any
 * receive path (packet indication, media-specific status, lookahead) and any IRQL. */
static void queue_rx_frame(const u8* frame, int len){
    RXW* w; PVOID wi;
    /* Drop everything once the adapter is gone (user disabled it): a deferred worker
     * that ran after unbind would send/OID on a closed binding and bugcheck. */
    if(len<14 || len>768 || !g_DevObject || !g_Bound || !g_Binding) return;
    if(NdisAllocateMemoryWithTag((PVOID*)&w, sizeof(RXW), 'wxrw')!=NDIS_STATUS_SUCCESS || !w) return;
    wi=IoAllocateWorkItem(g_DevObject);
    if(!wi){ NdisFreeMemory(w,sizeof(RXW),0); return; }
    km_copy(w->frame, frame, len); w->len=len; w->wi=wi;
    IoQueueWorkItem(wi, (PVOID)rx_worker, 1 /*DelayedWorkQueue*/, w);
}

/* Deserialized receive (NdisMIndicateReceivePacket path). NDIS calls this at
 * DISPATCH_LEVEL; pull the frame's bytes and defer. Return 0 so NDIS keeps the packet. */
static INT WINAPI PrReceivePacket(NDIS_HANDLE ctx, PVOID pkt){
    static u8 fb2[768]; PVOID buf, va; UINT len; int tot=0;
    (void)ctx;
    if(!pkt) return 0;
    /* Gather the WHOLE frame across the NDIS_BUFFER (MDL) chain, not just the first
     * buffer. msg3 carries the encrypted GTK and is noticeably larger than msg1, and
     * some miniports split a larger receive across several buffers -- reading only the
     * first one truncated msg3 so the supplicant never saw it, the AP timed out and
     * restarted, which is one way to get the msg1<->msg2 loop. */
    buf = *(PVOID*)((PUCHAR)pkt+0x08);           /* Private.Head = first NDIS_BUFFER */
    while(buf && tot < (int)sizeof(fb2)){
        va=0; len=0; NdisQueryBuffer(buf, &va, &len);
        if(va && len){ int n=(int)len; if(n>(int)sizeof(fb2)-tot) n=(int)sizeof(fb2)-tot; km_copy(fb2+tot, va, n); tot+=n; }
        buf = *(PVOID*)buf;                      /* MDL->Next */
    }
    if(tot>=14 && fb2[12]==0x88 && fb2[13]==0x8E){   /* EAPOL */
        sstr("[wlset] PrReceivePacket EAPOL len="); shex((unsigned)tot); sstr("\n");
        queue_rx_frame((const u8*)fb2, tot);
    }
    return 0;
}
/* vwifi (the simulated AP) delivers EAPOL handshake frames via a media-specific
 * status indication; feed them into the supplicant like any received frame. */
static VOID WINAPI PrStatus(NDIS_HANDLE a, NDIS_STATUS b, PVOID c, UINT d){
    PUCHAR f=(PUCHAR)c; (void)a;
    sstr("[wlset] PrStatus st="); shex((unsigned int)b); sstr("\n");
    if(b==NDIS_STATUS_MEDIA_SPECIFIC_INDICATION && c && d>=14 && f[12]==0x88 && f[13]==0x8E){
        sstr("[wlset] PrStatus EAPOL(media-specific) len="); shex((unsigned)d); sstr("\n");
        queue_rx_frame((const u8*)c, (int)d);
    }
}
static VOID WINAPI PrStatusComplete(NDIS_HANDLE a){ (void)a; }
static NDIS_STATUS WINAPI PrPnPEvent(NDIS_HANDLE a, PVOID b){ (void)a;(void)b; return NDIS_STATUS_SUCCESS; }
static VOID WINAPI PrUnload(VOID){ }

/* ---------- open a named adapter + keep it iff wireless ----------
 * Shared by the NDIS bind callback AND the explicit IOCTL_WLSET_BIND: a
 * hand-created protocol service gets no registry bind list, so NDIS never
 * calls PrBindAdapter.  wzc (which already located the wireless adapter for
 * its scan) hands us the adapter's "\Device\{GUID}" name and we open it. */
static NDIS_STATUS do_open_bind(PVOID NdisName, NDIS_HANDLE BindContext){
    NDIS_STATUS st, oe; UINT medIdx; ULONG medium = NDIS_MEDIUM_802_3; NDIS_HANDLE hBind=0;
    if(g_Bound) return NDIS_STATUS_SUCCESS;
    /* The caller (user mode) has ALREADY confirmed this is the wireless adapter,
     * so we just open it as an 802.3 binding. */
    sstr("\n[wlset] do_open_bind: proto="); shex((unsigned int)g_Protocol);
    { UNISTR* u=(UNISTR*)NdisName; sstr(" nameLen="); shex(u?u->Length:0xDEAD); }
    sstr(" calling NdisOpenAdapter\n");
    NdisResetEvent(&g_OpenEvent);
    NdisOpenAdapter(&st, &oe, &hBind, &medIdx, &medium, 1, g_Protocol, BindContext, NdisName, 0, 0);
    sstr("[wlset] NdisOpenAdapter returned st="); shex((unsigned int)st); sstr(" hBind="); shex((unsigned int)hBind); sstr("\n");
    DBGBRK(4, hBind);          /* inspect the open status (eax=hBind, [esp] area has st/oe) */
    if(st == NDIS_STATUS_PENDING){ sstr("[wlset] waiting open event\n"); NdisWaitEvent(&g_OpenEvent, 8000); st = g_OpenStatus; sstr("[wlset] open completed st="); shex((unsigned int)st); sstr("\n"); }
    if(st != NDIS_STATUS_SUCCESS) return st;
    g_Binding = hBind; g_Bound = 1;
    init_pools();                       /* for the EAPOL send/receive descriptors */
    sstr("[wlset] BOUND ok\n");
    /* CRITICAL on real hardware: a freshly-opened NDIS protocol binding receives
     * NO frames until it requests a packet filter.  Without this a real card never
     * indicates the AP's EAPOL handshake frames up to us, so the 4-way handshake
     * can never start (the card associates, then nothing).  The VM's virtual AP
     * pushed EAPOL up via a status indication - which is NOT filter-gated - so
     * this was invisible in the VM.  Request DIRECTED|MULTICAST|ALL_MULTICAST|
     * BROADCAST (0x0F) so unicast EAPOL (msg1/msg3) and the broadcast/multicast
     * group-key frames both reach PrReceivePacket. */
    {
        ULONG pf = 0x0000000Fu; UINT brf = 0; NDIS_STATUS pst;
        pst = do_oid(g_Binding, NdisRequestSetInformation, OID_GEN_CURRENT_PACKET_FILTER, &pf, 4, &brf);
        sstr("[wlset] set packet filter (0x0F) st="); shex((unsigned)pst); sstr("\n");
    }
    return NDIS_STATUS_SUCCESS;
}

/* ---------- bind / unbind ----------
 * NDIS calls this (because wlset's Linkage\Bind names the wireless adapter)
 * with the real DeviceName + BindContext. We open synchronously and report the
 * result in *Status (no NdisCompleteBindAdapter for a synchronous bind). */
static VOID WINAPI PrBindAdapter(PNDIS_STATUS Status, NDIS_HANDLE BindContext,
                                 PVOID DeviceName, PVOID SS1, PVOID SS2){
    (void)SS1;(void)SS2;
    sstr("\n[wlset] PrBindAdapter called\n");
    DBGBRK(2, DeviceName);     /* NDIS DID bind us: eax=DeviceName (UNICODE_STRING*) */
    *Status = do_open_bind(DeviceName, BindContext);
    sstr("[wlset] PrBindAdapter done st="); shex((unsigned int)*Status); sstr("\n");
}
static VOID WINAPI PrUnbindAdapter(PNDIS_STATUS Status, NDIS_HANDLE ctx, NDIS_HANDLE unbindCtx){
    NDIS_STATUS cs; (void)ctx;(void)unbindCtx;
    if(g_Bound){ g_Bound = 0;           /* stop receive/send/OID paths first (they check g_Bound) */
        g_wpa_active=0; g_wpa_done=0; g_pairwise_installed=0; g_gtk_installed=0;  /* clean slate for re-enable */
        NdisResetEvent(&g_CloseEvent);
        NdisCloseAdapter(&cs, g_Binding);
        if(cs == NDIS_STATUS_PENDING) NdisWaitEvent(&g_CloseEvent, 8000);
        g_Binding = 0; }
    *Status = NDIS_STATUS_SUCCESS;
}

/* ---------- control device (\\.\WLSET) ---------- */
static NTSTATUS WlsetComplete(PIRP irp, NTSTATUS st, ULONG info){
    VWIRP_STATUS(irp) = st; VWIRP_INFORMATION(irp) = info;
    IoCompleteRequest(irp, IO_NO_INCREMENT); return st;
}
static NTSTATUS WINAPI WlsetCreateClose(PDEVICE_OBJECT dev, PIRP irp){ (void)dev; return WlsetComplete(irp, STATUS_SUCCESS, 0); }
static NTSTATUS WINAPI WlsetDeviceControl(PDEVICE_OBJECT dev, PIRP irp){
    PVOID sl = VWIRP_CURRENTSTACK(irp);
    ULONG code = VWSL_IOCTL(sl), inlen = VWSL_INLEN(sl), outlen = VWSL_OUTLEN(sl);
    PUCHAR buf = (PUCHAR)VWIRP_SYSTEMBUFFER(irp);
    NTSTATUS nts; ULONG info = 0; NDIS_STATUS st; UINT br = 0;
    ULONG oid, dlen; PUCHAR data;
    (void)dev;
    if(code == IOCTL_WLSET_GETLOG){
        /* return the whole kernel trace (oldest..newest), no input required */
        ULONG n = g_logwrap ? (ULONG)sizeof(g_log) : g_logpos;
        if(n > outlen) n = outlen;
        if(buf && n){
            if(g_logwrap){
                ULONG first = (ULONG)sizeof(g_log) - g_logpos;
                if(first > n) first = n;
                km_copy(buf, g_log + g_logpos, first);
                if(first < n) km_copy(buf + first, g_log, n - first);
            } else {
                km_copy(buf, g_log, n);
            }
            info = n;
        }
        return WlsetComplete(irp, STATUS_SUCCESS, info);
    }
    if(inlen < 8 || !buf) return WlsetComplete(irp, STATUS_INVALID_PARAMETER, 0);
    oid = *(ULONG*)buf; dlen = *(ULONG*)(buf+4); data = buf+8;
    if(8+dlen > inlen) dlen = inlen-8;
    /* BIND is allowed before we are bound; everything else needs a live binding. */
    if(code == IOCTL_WLSET_BIND){
        /* data = adapter NDIS name as WCHARs ("\Device\{GUID}"), dlen bytes.
         * Hand-open it via NdisOpenAdapter (serial-traced through do_open_bind). */
        UNISTR nm; NDIS_STATUS bst;
        nm.Length=(USHORT)dlen; nm.MaximumLength=(USHORT)dlen; nm.Buffer=(PVOID)data;
        sstr("\n[wlset] IOCTL_WLSET_BIND dlen="); shex(dlen); sstr("\n");
        bst = do_open_bind(&nm, 0);
        *(ULONG*)(buf+4) = (ULONG)bst;
        return WlsetComplete(irp, (bst==NDIS_STATUS_SUCCESS)?STATUS_SUCCESS:STATUS_UNSUCCESSFUL, 8);
    }
    if(!g_Bound) return WlsetComplete(irp, STATUS_DEVICE_NOT_READY, 0);
    if(code == IOCTL_WLSET_WPA_START){
        /* arm the WPA2 supplicant: data = 32B PMK || 6B AP MAC (BSSID).
         * Query our own STA MAC, pick an SNonce, init the state machine. The
         * association OID SET (sent separately) then triggers the AP's msg1. */
        NDIS_STATUS qs; UINT qb=0; u8 nonce[32]; int i;
        if(dlen < 38) return WlsetComplete(irp, STATUS_INVALID_PARAMETER, 0);
        for(i=0;i<6;i++) g_sta_mac[i]=0;
        qs = do_oid(g_Binding, NdisRequestQueryInformation, OID_802_3_CURRENT_ADDRESS, g_sta_mac, 6, &qb);
        sstr("[wlset] WPA_START sta_mac qs="); shex((unsigned)qs); sstr("\n");
        for(i=0;i<6;i++) g_ap_mac[i]=data[32+i];
        gen_nonce(nonce);
        wpa_supp_init(&g_supp, data, g_ap_mac, g_sta_mac, nonce);
        g_wpa_active=1; g_wpa_done=0; g_wpa_fail=0;
        g_pairwise_installed=0; g_gtk_installed=0; g_assoc_tried=0; g_hs_round=0; g_capt_len=0;
        /* Pin the MIC inputs: the AP computes msg2's MIC using the SOURCE MAC of the
         * frame it receives. We compute it with g_sta_mac (from OID_802_3_CURRENT_ADDRESS).
         * If this card transmits EAPOL with a different MAC than it reports here, every
         * msg2 MIC mismatches and the AP retransmits msg1 forever -- compare sta= below
         * against the adapter's MAC in ipconfig /all. */
        sstr("[wlset] diag sta="); smac(g_sta_mac); sstr(" qb="); shex(qb);
        sstr(" ap="); smac(g_ap_mac); sstr(" snonce0="); shex((unsigned)nonce[0]); sstr("\n");
        sstr("[wlset] WPA supplicant armed\n");
        return WlsetComplete(irp, STATUS_SUCCESS, 0);
    }
    if(code == IOCTL_WLSET_WPA_STATUS){
        if(outlen>=4 && buf){
            buf[0]=(UCHAR)g_wpa_active; buf[1]=(UCHAR)g_wpa_done;
            buf[2]=(UCHAR)g_wpa_fail;   buf[3]=(UCHAR)(g_supp.state & 0xff);
            info=4;
        }
        return WlsetComplete(irp, STATUS_SUCCESS, info);
    }
    if(code == IOCTL_WLSET_RX_INJECT){
        /* VM test hook: data = a full Ethernet frame (dst/src/ethertype + EAPOL),
         * as the AP would send. Build a genuine NDIS_PACKET and run it through the
         * real PrReceivePacket handler exactly as NDIS would, then hand back the
         * EAPOL payload wlset transmitted in response (msg2 / msg4). This exercises
         * the receive handler, the supplicant, the real NdisSend, and the key
         * install OID path in-kernel without depending on the miniport's upward
         * packet-indication internals. */
        NDIS_STATUS st2; PVOID p=0,b=0,mem=0;
        if(dlen<14 || !g_PktPool) return WlsetComplete(irp, STATUS_INVALID_PARAMETER, 0);
        g_lastTxLen=0;
        if(NdisAllocateMemoryWithTag(&mem,dlen,'islw')==NDIS_STATUS_SUCCESS && mem){
            km_copy(mem,data,dlen);
            NdisAllocatePacket(&st2,&p,g_PktPool);
            if(st2==NDIS_STATUS_SUCCESS && p){
                NdisAllocateBuffer(&st2,&b,g_BufPool,mem,dlen);
                if(st2==NDIS_STATUS_SUCCESS && b){
                    chain_buffer(p,b);
                    NdisResetEvent(&g_RxDone);
                    PrReceivePacket(g_Protocol,p);     /* real path: extract + defer to work item */
                    NdisWaitEvent(&g_RxDone, 8000);    /* at PASSIVE: wait for the worker to finish */
                    NdisFreeBuffer(b);
                }
                NdisFreePacket(p);
            }
            NdisFreeMemory(mem,dlen,0);
        }
        if(g_lastTxLen>0 && outlen>=(ULONG)(8+g_lastTxLen)){
            *(ULONG*)(buf+4)=(ULONG)g_lastTxLen; km_copy(buf+8,g_lastTx,g_lastTxLen); info=8+(ULONG)g_lastTxLen;
        } else { *(ULONG*)(buf+4)=0; info=8; }
        return WlsetComplete(irp, STATUS_SUCCESS, info);
    }
    if(code == IOCTL_WLSET_SET_OID){
        /* PROTECT THE HANDSHAKE. A BSSID-list scan (OID 0x0D01011A) from ANY process --
         * the background scan loop, the tray, or the wizard -- makes the card leave the
         * AP's channel to go listen on others. If that happens during the 4-way handshake,
         * the AP's msg2/msg3 are lost and every attempt "fails", even though nothing is
         * wrong with the keys. (This is why a build that connected could stop connecting
         * after an unrelated change shifted the timing.) The driver owns the radio, so it
         * refuses scans while a handshake is live and reports success so the caller moves
         * on. Scans resume the moment the handshake completes or gives up. */
        if(oid==0x0D01011Au && g_wpa_active && !g_wpa_done && !g_wpa_fail){
            sstr("[wlset] scan suppressed (handshake in progress)\n");
            nts = STATUS_SUCCESS;
        } else {
            st = do_oid(g_Binding, NdisRequestSetInformation, oid, data, dlen, &br);
            nts = (st==NDIS_STATUS_SUCCESS) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        }
    } else if(code == IOCTL_WLSET_QUERY_OID){
        UINT qlen = (outlen > 8) ? (outlen-8) : 0;
        st = do_oid(g_Binding, NdisRequestQueryInformation, oid, data, qlen, &br);
        nts = (st==NDIS_STATUS_SUCCESS) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
        *(ULONG*)(buf+4) = br; info = 8 + br;
    } else {
        nts = STATUS_INVALID_DEVICE_REQUEST;
    }
    return WlsetComplete(irp, nts, info);
}

/* ---------- entry / unload ---------- */
static UNISTR g_DevName, g_SymName;
static VOID WINAPI WlsetUnload(PVOID DriverObject){
    NDIS_STATUS st; (void)DriverObject;
    IoDeleteSymbolicLink(&g_SymName);
    if(g_DevObject) IoDeleteDevice(g_DevObject);
    if(g_Protocol){ NdisDeregisterProtocol(&st, g_Protocol); g_Protocol = 0; }
    if(g_BufPool){ NdisFreeBufferPool(g_BufPool); g_BufPool = 0; }
    if(g_PktPool){ NdisFreePacketPool(g_PktPool); g_PktPool = 0; }
}

/* Walk PsLoadedModuleList (via DriverObject->DriverSection) and log the live
 * load bases of wlset/ndis/ntoskrnl to serial, so w2kdbg.py can set kernel
 * breakpoints at base+RVA. */
static void log_bases(PVOID DriverObject){
    PUCHAR first,e; int n;
    sstr("[wlset] wlsetbase="); shex((unsigned)*(PVOID*)((PUCHAR)DriverObject+0x0c)); sstr("\n");
    first=*(PUCHAR*)((PUCHAR)DriverObject+0x14);   /* DriverSection = LDR entry */
    e=first; n=0;
    do {
        PVOID base=*(PVOID*)(e+0x18);
        USHORT nlen=*(USHORT*)(e+0x2c);
        WCHAR* nb=*(WCHAR**)(e+0x30);
        if(nb && nlen>=8){
            WCHAR c0=nb[0]|0x20,c1=nb[1]|0x20,c2=nb[2]|0x20,c3=nb[3]|0x20;
            if(c0=='n'&&c1=='d'&&c2=='i'&&c3=='s'){ sstr("[wlset] ndisbase="); shex((unsigned)base); sstr("\n"); }
            else if(c0=='n'&&c1=='t'&&(c2=='o'||c2=='k')){ sstr("[wlset] ntosbase="); shex((unsigned)base); sstr("\n"); }
        }
        e=*(PUCHAR*)e;                              /* InLoadOrderLinks.Flink */
        n++;
    } while(e!=first && n<96);
}

NTSTATUS WINAPI DriverEntry(PVOID DriverObject, PVOID RegistryPath){
    PROT_CHARS pc; NDIS_STATUS st; NTSTATUS nts;
    (void)RegistryPath;
    sstr("\n[wlset] DriverEntry build=u55 (serialize card OID access with a mutex; fixes tray-double-click BSOD)\n");
    log_bases(DriverObject);
    DBGBRK(1, DriverObject);   /* anchor: eax=DriverObject -> module list, bases */
    NdisInitializeEvent(&g_OpenEvent); NdisInitializeEvent(&g_ReqEvent);
    NdisInitializeEvent(&g_CloseEvent); NdisInitializeEvent(&g_RxDone);
    KeInitializeMutex((PVOID)g_oidLock, 0);   /* serializes all card OID access (do_oid) */

    /* control device + dispatch */
    DRVOBJ_MAJORFN(DriverObject, IRP_MJ_CREATE)         = (PVOID)WlsetCreateClose;
    DRVOBJ_MAJORFN(DriverObject, IRP_MJ_CLOSE)          = (PVOID)WlsetCreateClose;
    DRVOBJ_MAJORFN(DriverObject, IRP_MJ_DEVICE_CONTROL) = (PVOID)WlsetDeviceControl;
    DRVOBJ_UNLOAD(DriverObject)                         = (PVOID)WlsetUnload;
    RtlInitUnicodeString(&g_DevName, L"\\Device\\WLSET");
    RtlInitUnicodeString(&g_SymName, L"\\DosDevices\\WLSET");
    nts = IoCreateDevice(DriverObject, 0, &g_DevName, FILE_DEVICE_UNKNOWN, 0, 0, &g_DevObject);
    if(nts != STATUS_SUCCESS) return nts;
    IoCreateSymbolicLink(&g_SymName, &g_DevName);

    /* register as an NDIS 4.0 protocol.  A hand-opened binding (NdisOpenAdapter
     * called directly from an IOCTL) produces an open block that NDIS cannot
     * route NdisRequest through -> bugcheck in the request dispatch, before any
     * completion callback.  So we let NDIS drive the bind: it calls
     * PrBindAdapter (below) with the real DeviceName + BindContext, we open
     * there, and the resulting open block works for NdisRequest.  NDIS calls
     * BindAdapter because wlset's Linkage\Bind lists the wireless adapter
     * (set up by the installer before the service starts).  Length = NDIS40. */
    zero(&pc, sizeof(pc));
    pc.MajorNdisVersion = 4; pc.MinorNdisVersion = 0;
    pc.OpenAdapterComplete  = (PVOID)PrOpenComplete;
    pc.CloseAdapterComplete = (PVOID)PrCloseComplete;
    pc.SendComplete         = (PVOID)PrSendComplete;
    pc.TransferDataComplete = (PVOID)PrTransferComplete;
    pc.ResetComplete        = (PVOID)PrResetComplete;
    pc.RequestComplete      = (PVOID)PrRequestComplete;
    pc.Receive              = (PVOID)PrReceive;
    pc.ReceiveComplete      = (PVOID)PrReceiveComplete;
    pc.Status               = (PVOID)PrStatus;
    pc.StatusComplete       = (PVOID)PrStatusComplete;
    pc.ReceivePacket        = (PVOID)PrReceivePacket;
    pc.BindAdapter          = (PVOID)PrBindAdapter;
    pc.UnbindAdapter        = (PVOID)PrUnbindAdapter;
    pc.PnPEvent             = (PVOID)PrPnPEvent;
    pc.Unload               = (PVOID)PrUnload;
    RtlInitUnicodeString((UNISTR*)&pc.Name, L"WLSET");
    NdisRegisterProtocol(&st, &g_Protocol, &pc, (UINT)((PUCHAR)&pc.CoSendComplete - (PUCHAR)&pc));
    sstr("[wlset] NdisRegisterProtocol st="); shex((unsigned int)st); sstr(" proto="); shex((unsigned int)g_Protocol); sstr("\n");
    if(st != NDIS_STATUS_SUCCESS){
        IoDeleteSymbolicLink(&g_SymName); IoDeleteDevice(g_DevObject); g_DevObject=0;
        return st;
    }
    return STATUS_SUCCESS;
}
