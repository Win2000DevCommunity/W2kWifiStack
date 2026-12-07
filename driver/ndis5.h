/* ndis5.h - freestanding NDIS 5.0 miniport ABI subset for building vwifi.sys
 * without the Windows 2000 DDK. Layouts/values follow the public DDK
 * ndis.h / ntddndis.h (NDIS 5.0). Only what vwifi.c needs is declared.
 *
 * Runtime correctness depends on these matching the on-target ABI; the critical
 * one (NDIS_MINIPORT_CHARACTERISTICS field order) is pinned below with offsets.
 */
#ifndef NDIS5_H
#define NDIS5_H

/* ---- freestanding base types ---- */
typedef unsigned char      UCHAR,  *PUCHAR,  BOOLEAN, *PBOOLEAN;
typedef unsigned short     USHORT, *PUSHORT, WCHAR;
typedef unsigned int       UINT,   *PUINT,   ULONG, *PULONG, DWORD, BOOL;
typedef int                INT, LONG, *PLONG, NTSTATUS;
typedef void               VOID, *PVOID, **PPVOID;
typedef char               CHAR, *PCHAR, *PSTR;
typedef const char         *PCSTR;
typedef unsigned long long ULONGLONG;

#ifndef NULL
#define NULL ((void*)0)
#endif
#ifndef TRUE
#define TRUE  1
#define FALSE 0
#endif
#define IN
#define OUT
#define FAR
#define WINAPI  __stdcall
#define NTAPI   __stdcall
#define DDKAPI  __stdcall
#define VOIDCALL __stdcall

#define FIELD_OFFSET(t,f)  ((ULONG)(ULONG_PTR)&(((t*)0)->f))
typedef unsigned long      ULONG_PTR;

/* ---- NDIS scalar types ---- */
typedef int    NDIS_STATUS, *PNDIS_STATUS;
typedef PVOID  NDIS_HANDLE,  *PNDIS_HANDLE;
typedef ULONG  NDIS_OID,     *PNDIS_OID;

/* opaque OS objects (only passed through by pointer) */
typedef struct _DRIVER_OBJECT   DRIVER_OBJECT,   *PDRIVER_OBJECT;
typedef struct _UNICODE_STRING  UNICODE_STRING,  *PUNICODE_STRING;
typedef struct _NDIS_PACKET     NDIS_PACKET,     *PNDIS_PACKET, **PPNDIS_PACKET;

/* NDIS_SPIN_LOCK: {KSPIN_LOCK (ULONG_PTR); KIRQL OldIrql} -> >= 8 bytes on x86 */
typedef struct _NDIS_SPIN_LOCK { ULONG_PTR SpinLock; ULONG OldIrql; } NDIS_SPIN_LOCK, *PNDIS_SPIN_LOCK;

/* ---- NDIS enums / constants ---- */
typedef enum _NDIS_MEDIUM {
    NdisMedium802_3 = 0, NdisMedium802_5, NdisMediumFddi, NdisMediumWan,
    NdisMediumLocalTalk, NdisMediumDix, NdisMediumArcnetRaw, NdisMediumArcnet878_2,
    NdisMediumAtm, NdisMediumWirelessWan, NdisMediumIrda, NdisMediumBpc,
    NdisMediumCoWan, NdisMedium1394, NdisMediumMax
} NDIS_MEDIUM, *PNDIS_MEDIUM;

typedef enum _NDIS_HARDWARE_STATUS {
    NdisHardwareStatusReady, NdisHardwareStatusInitializing,
    NdisHardwareStatusReset, NdisHardwareStatusClosing, NdisHardwareStatusNotReady
} NDIS_HARDWARE_STATUS;

typedef enum _NDIS_MEDIA_STATE {
    NdisMediaStateConnected, NdisMediaStateDisconnected
} NDIS_MEDIA_STATE;

typedef enum _NDIS_INTERFACE_TYPE {
    NdisInterfaceInternal, NdisInterfaceIsa, NdisInterfaceEisa, NdisInterfaceMca,
    NdisInterfaceTurboChannel, NdisInterfacePci, NdisInterfacePcMcia
} NDIS_INTERFACE_TYPE;

/* NDIS_STATUS codes */
#define NDIS_STATUS_SUCCESS            ((NDIS_STATUS)0x00000000L)
#define NDIS_STATUS_PENDING           ((NDIS_STATUS)0x00000103L)
#define NDIS_STATUS_NOT_SUPPORTED     ((NDIS_STATUS)0xC00000BBL)
#define NDIS_STATUS_INVALID_LENGTH    ((NDIS_STATUS)0xC0010014L)
#define NDIS_STATUS_INVALID_DATA      ((NDIS_STATUS)0xC0010015L)
#define NDIS_STATUS_BUFFER_TOO_SHORT  ((NDIS_STATUS)0xC0010016L)
#define NDIS_STATUS_UNSUPPORTED_MEDIA ((NDIS_STATUS)0xC0010019L)
#define NDIS_STATUS_RESOURCES         ((NDIS_STATUS)0xC000009AL)
#define NDIS_STATUS_FAILURE           ((NDIS_STATUS)0xC0000001L)
#define NDIS_STATUS_MEDIA_CONNECT     ((NDIS_STATUS)0x4001000BL)
#define NDIS_STATUS_MEDIA_SPECIFIC_INDICATION ((NDIS_STATUS)0x40010012L)
#define NDIS_STATUS_MEDIA_DISCONNECT  ((NDIS_STATUS)0x4001000CL)

/* MiniportSetAttributesEx attribute flags */
#define NDIS_ATTRIBUTE_IGNORE_PACKET_TIMEOUT    0x00000001
#define NDIS_ATTRIBUTE_IGNORE_REQUEST_TIMEOUT   0x00000002
#define NDIS_ATTRIBUTE_IGNORE_TOKEN_RING_ERRORS 0x00000004
#define NDIS_ATTRIBUTE_BUS_MASTER               0x00000008
#define NDIS_ATTRIBUTE_DESERIALIZE              0x00000010
#define NDIS_ATTRIBUTE_NO_HALT_ON_SUSPEND       0x00000020

/* MAC options */
#define NDIS_MAC_OPTION_NO_LOOPBACK             0x00000008
#define NDIS_MAC_OPTION_TRANSFERS_NOT_PEND      0x00000080

/* ---- generic OIDs (ntddndis.h) ---- */
#define OID_GEN_SUPPORTED_LIST          0x00010101
#define OID_GEN_HARDWARE_STATUS         0x00010102
#define OID_GEN_MEDIA_SUPPORTED         0x00010103
#define OID_GEN_MEDIA_IN_USE            0x00010104
#define OID_GEN_MAXIMUM_LOOKAHEAD       0x00010105
#define OID_GEN_MAXIMUM_FRAME_SIZE      0x00010106
#define OID_GEN_LINK_SPEED              0x00010107
#define OID_GEN_TRANSMIT_BUFFER_SPACE   0x00010108
#define OID_GEN_RECEIVE_BUFFER_SPACE    0x00010109
#define OID_GEN_TRANSMIT_BLOCK_SIZE     0x0001010A
#define OID_GEN_RECEIVE_BLOCK_SIZE      0x0001010B
#define OID_GEN_VENDOR_ID               0x0001010C
#define OID_GEN_VENDOR_DESCRIPTION      0x0001010D
#define OID_GEN_CURRENT_PACKET_FILTER   0x0001010E
#define OID_GEN_CURRENT_LOOKAHEAD       0x0001010F
#define OID_GEN_DRIVER_VERSION          0x00010110
#define OID_GEN_MAXIMUM_TOTAL_SIZE      0x00010111
#define OID_GEN_MAC_OPTIONS             0x00010113
#define OID_GEN_MEDIA_CONNECT_STATUS    0x00010114
#define OID_GEN_MAXIMUM_SEND_PACKETS    0x00010115
#define OID_GEN_VENDOR_DRIVER_VERSION   0x00010116
#define OID_GEN_PHYSICAL_MEDIUM         0x00010202

/* NDIS_PHYSICAL_MEDIUM: WZC queries this to tell wireless from wired adapters */
typedef enum _NDIS_PHYSICAL_MEDIUM {
    NdisPhysicalMediumUnspecified, NdisPhysicalMediumWirelessLan,
    NdisPhysicalMediumCableModem, NdisPhysicalMediumPhoneLine,
    NdisPhysicalMediumPowerLine, NdisPhysicalMediumDSL, NdisPhysicalMediumFibreChannel,
    NdisPhysicalMedium1394, NdisPhysicalMediumWirelessWan, NdisPhysicalMediumMax
} NDIS_PHYSICAL_MEDIUM;

/* 802.3 OIDs */
#define OID_802_3_PERMANENT_ADDRESS     0x01010101
#define OID_802_3_CURRENT_ADDRESS       0x01010102
#define OID_802_3_MULTICAST_LIST        0x01010103
#define OID_802_3_MAXIMUM_LIST_SIZE     0x01010104

/* 802.11 OIDs */
#define OID_802_11_BSSID                0x0D010101
#define OID_802_11_SSID                 0x0D010102
#define OID_802_11_NETWORK_TYPES_SUPPORTED 0x0D010203
#define OID_802_11_NETWORK_TYPE_IN_USE  0x0D010204
#define OID_802_11_RSSI                 0x0D010206
#define OID_802_11_INFRASTRUCTURE_MODE  0x0D010108
#define OID_802_11_ADD_WEP              0x0D010113
#define OID_802_11_REMOVE_WEP           0x0D010114
#define OID_802_11_DISASSOCIATE         0x0D010115
#define OID_802_11_AUTHENTICATION_MODE  0x0D010118
#define OID_802_11_BSSID_LIST_SCAN      0x0D01011A
#define OID_802_11_WEP_STATUS           0x0D01011B
#define OID_802_11_SUPPORTED_RATES      0x0D01020D
#define OID_802_11_CONFIGURATION        0x0D010211
#define OID_802_11_POWER_MODE           0x0D010216
#define OID_802_11_BSSID_LIST           0x0D010217

/* ---- 802.11 data types (ntddndis.h) ---- */
typedef UCHAR  NDIS_802_11_MAC_ADDRESS[6];
typedef LONG   NDIS_802_11_RSSI;              /* dBm */

typedef enum _NDIS_802_11_NETWORK_TYPE {
    Ndis802_11FH, Ndis802_11DS, Ndis802_11OFDM5, Ndis802_11OFDM24,
    Ndis802_11NetworkTypeMax
} NDIS_802_11_NETWORK_TYPE;

typedef enum _NDIS_802_11_NETWORK_INFRASTRUCTURE {
    Ndis802_11IBSS, Ndis802_11Infrastructure, Ndis802_11AutoUnknown,
    Ndis802_11InfrastructureMax
} NDIS_802_11_NETWORK_INFRASTRUCTURE;

typedef enum _NDIS_802_11_AUTHENTICATION_MODE {
    Ndis802_11AuthModeOpen, Ndis802_11AuthModeShared, Ndis802_11AuthModeAutoSwitch,
    Ndis802_11AuthModeWPA, Ndis802_11AuthModeWPAPSK, Ndis802_11AuthModeWPANone,
    Ndis802_11AuthModeMax
} NDIS_802_11_AUTHENTICATION_MODE;
#define Ndis802_11AuthModeWPA2    6
#define Ndis802_11AuthModeWPA2PSK 7

typedef enum _NDIS_802_11_WEP_STATUS {
    Ndis802_11WEPEnabled, Ndis802_11Encryption1Enabled = Ndis802_11WEPEnabled,
    Ndis802_11WEPDisabled, Ndis802_11EncryptionDisabled = Ndis802_11WEPDisabled,
    Ndis802_11WEPKeyAbsent, Ndis802_11Encryption1KeyAbsent = Ndis802_11WEPKeyAbsent,
    Ndis802_11WEPNotSupported, Ndis802_11EncryptionNotSupported = Ndis802_11WEPNotSupported
} NDIS_802_11_WEP_STATUS;

typedef struct _NDIS_802_11_SSID {
    ULONG SsidLength;
    UCHAR Ssid[32];
} NDIS_802_11_SSID, *PNDIS_802_11_SSID;

typedef struct _NDIS_802_11_CONFIGURATION_FH {
    ULONG Length; ULONG HopPattern; ULONG HopSet; ULONG DwellTime;
} NDIS_802_11_CONFIGURATION_FH;

typedef struct _NDIS_802_11_CONFIGURATION {
    ULONG Length;
    ULONG BeaconPeriod;
    ULONG ATIMWindow;
    ULONG DSConfig;                        /* frequency, kHz */
    NDIS_802_11_CONFIGURATION_FH FHConfig;
} NDIS_802_11_CONFIGURATION, *PNDIS_802_11_CONFIGURATION;

typedef UCHAR NDIS_802_11_RATES[8];        /* basic rate set */

typedef struct _NDIS_WLAN_BSSID {
    ULONG                              Length;
    NDIS_802_11_MAC_ADDRESS            MacAddress;
    UCHAR                              Reserved[2];
    NDIS_802_11_SSID                   Ssid;
    ULONG                              Privacy;
    NDIS_802_11_RSSI                   Rssi;
    NDIS_802_11_NETWORK_TYPE           NetworkTypeInUse;
    NDIS_802_11_CONFIGURATION          Configuration;
    NDIS_802_11_NETWORK_INFRASTRUCTURE InfrastructureMode;
    NDIS_802_11_RATES                  SupportedRates;
} NDIS_WLAN_BSSID, *PNDIS_WLAN_BSSID;

typedef struct _NDIS_802_11_BSSID_LIST {
    ULONG           NumberOfItems;
    NDIS_WLAN_BSSID Bssid[1];
} NDIS_802_11_BSSID_LIST, *PNDIS_802_11_BSSID_LIST;

/* ---- NDIS 5.0 miniport characteristics (field order is the ABI) ---- */
typedef struct _NDIS_MINIPORT_CHARACTERISTICS {
    UCHAR  MajorNdisVersion;   /* 0 */
    UCHAR  MinorNdisVersion;   /* 1 */
    USHORT Filler;             /* 2 */
    UINT   Reserved;           /* 4 */
    PVOID  CheckForHangHandler;       /* 8  */
    PVOID  DisableInterruptHandler;   /* 12 */
    PVOID  EnableInterruptHandler;    /* 16 */
    PVOID  HaltHandler;               /* 20 */
    PVOID  HandleInterruptHandler;    /* 24 */
    PVOID  InitializeHandler;         /* 28 */
    PVOID  ISRHandler;                /* 32 */
    PVOID  QueryInformationHandler;   /* 36 */
    PVOID  ReconfigureHandler;        /* 40 */
    PVOID  ResetHandler;              /* 44 */
    PVOID  SendHandler;               /* 48 */
    PVOID  SetInformationHandler;     /* 52 */
    PVOID  TransferDataHandler;       /* 56 */
    /* NDIS 4.0 */
    PVOID  ReturnPacketHandler;       /* 60 */
    PVOID  SendPacketsHandler;        /* 64 */
    PVOID  AllocateCompleteHandler;   /* 68 */
    /* NDIS 5.0 */
    PVOID  CoCreateVcHandler;         /* 72 */
    PVOID  CoDeleteVcHandler;         /* 76 */
    PVOID  CoActivateVcHandler;       /* 80 */
    PVOID  CoDeactivateVcHandler;     /* 84 */
    PVOID  CoSendPacketsHandler;      /* 88 */
    PVOID  CoRequestHandler;          /* 92 */
} NDIS_MINIPORT_CHARACTERISTICS, *PNDIS_MINIPORT_CHARACTERISTICS;

/* ---- NDIS library imports (from ndis.sys) ---- */
VOID        WINAPI NdisInitializeWrapper(PNDIS_HANDLE, PVOID, PVOID, PVOID);
#define     NdisMInitializeWrapper NdisInitializeWrapper
VOID        WINAPI NdisTerminateWrapper(NDIS_HANDLE, PVOID);
NDIS_STATUS WINAPI NdisMRegisterMiniport(NDIS_HANDLE, PNDIS_MINIPORT_CHARACTERISTICS, UINT);
NDIS_STATUS WINAPI NdisAllocateMemoryWithTag(PVOID*, UINT, ULONG);
VOID        WINAPI NdisFreeMemory(PVOID, UINT, UINT);
VOID        WINAPI NdisAllocateSpinLock(PNDIS_SPIN_LOCK);
VOID        WINAPI NdisFreeSpinLock(PNDIS_SPIN_LOCK);
VOID        WINAPI NdisMSetAttributesEx(NDIS_HANDLE, NDIS_HANDLE, UINT, ULONG, NDIS_INTERFACE_TYPE);
VOID        WINAPI NdisMIndicateStatus(NDIS_HANDLE, NDIS_STATUS, PVOID, UINT);
VOID        WINAPI NdisMIndicateStatusComplete(NDIS_HANDLE);
VOID        WINAPI NdisMSendComplete(NDIS_HANDLE, PNDIS_PACKET, NDIS_STATUS);
VOID        WINAPI NdisOpenConfiguration(PNDIS_STATUS, PNDIS_HANDLE, NDIS_HANDLE);
VOID        WINAPI NdisCloseConfiguration(NDIS_HANDLE);
/* Diagnostic breadcrumbs -> System event log. Variadic in the DDK (so __cdecl,
 * exported undecorated); we only ever call it with NumberOfErrorValues == 0,
 * i.e. no trailing values, so a 3-fixed-arg __cdecl prototype is ABI-correct. */
VOID        __cdecl NdisWriteErrorLogEntry(NDIS_HANDLE, ULONG, ULONG);

/* ---- memory helpers (macros; implemented locally, no DDK) ----
 * Explicit __cdecl so they stay convention-stable even when vwifi.c is built
 * with -mrtd (the DDK /Gz stdcall-default convention). */
void * __cdecl vwifi_memset(void *d, int c, unsigned n);
void * __cdecl vwifi_memcpy(void *d, const void *s, unsigned n);
#define NdisZeroMemory(p,n)     vwifi_memset((p),0,(n))
#define NdisMoveMemory(d,s,n)   vwifi_memcpy((d),(s),(n))
#define NdisFillMemory(p,n,c)   vwifi_memset((p),(c),(n))

/* ================= kernel I/O: the IOCTL control device =================
 * vwifi registers a secondary control device (\Device\VWIFI + \DosDevices\VWIFI)
 * via NdisMRegisterDevice so a user-mode client (wzx.dll) can read the live BSS
 * list / association state and drive connect/disconnect. These declarations are
 * the minimum of the NT/NDIS device ABI vwifi.c needs, matched to the W2K x86
 * layout. */

/* complete the opaque UNICODE_STRING from above; NDIS_STRING is the same thing */
struct _UNICODE_STRING { USHORT Length; USHORT MaximumLength; WCHAR *Buffer; };
typedef UNICODE_STRING NDIS_STRING, *PNDIS_STRING;

typedef struct _DEVICE_OBJECT DEVICE_OBJECT, *PDEVICE_OBJECT;
typedef struct _IRP IRP, *PIRP;
typedef NTSTATUS (WINAPI *PDRIVER_DISPATCH)(PDEVICE_OBJECT, PIRP);

/* IRP major-function indices (ntddk.h) */
#define IRP_MJ_CREATE           0x00
#define IRP_MJ_CLOSE            0x02
#define IRP_MJ_DEVICE_CONTROL   0x0e
#define IRP_MJ_MAXIMUM_FUNCTION 0x1b

/* NTSTATUS codes used by the dispatch routines */
#define STATUS_SUCCESS            ((NTSTATUS)0x00000000L)
#define STATUS_UNSUCCESSFUL       ((NTSTATUS)0xC0000001L)
#define STATUS_INVALID_PARAMETER  ((NTSTATUS)0xC000000DL)
#define STATUS_BUFFER_TOO_SMALL   ((NTSTATUS)0xC0000023L)
#define STATUS_DEVICE_NOT_READY   ((NTSTATUS)0xC00000A3L)
#define IO_NO_INCREMENT 0

/* _IRP / _IO_STACK_LOCATION field accessors by fixed W2K x86 offset.
 * Using offsets (not full structs) keeps this ABI-exact and compact:
 *   _IRP:  +0x0C AssociatedIrp.SystemBuffer   (METHOD_BUFFERED in+out buffer)
 *          +0x18 IoStatus.Status
 *          +0x1C IoStatus.Information
 *          +0x60 Tail.Overlay.CurrentStackLocation
 *   _IO_STACK_LOCATION: +0x00 MajorFunction
 *          +0x04 Parameters.DeviceIoControl.OutputBufferLength
 *          +0x08 Parameters.DeviceIoControl.InputBufferLength
 *          +0x0C Parameters.DeviceIoControl.IoControlCode */
#define VWIRP_SYSTEMBUFFER(irp)  (*(PVOID*)    ((PUCHAR)(irp)+0x0C))
#define VWIRP_STATUS(irp)        (*(NTSTATUS*) ((PUCHAR)(irp)+0x18))
#define VWIRP_INFORMATION(irp)   (*(ULONG_PTR*)((PUCHAR)(irp)+0x1C))
#define VWIRP_CURRENTSTACK(irp)  (*(PVOID*)    ((PUCHAR)(irp)+0x60))
#define VWSL_MAJORFUNC(sl)       (*(UCHAR*)((PUCHAR)(sl)+0x00))
#define VWSL_OUTLEN(sl)          (*(ULONG*)((PUCHAR)(sl)+0x04))
#define VWSL_INLEN(sl)           (*(ULONG*)((PUCHAR)(sl)+0x08))
#define VWSL_IOCTL(sl)           (*(ULONG*)((PUCHAR)(sl)+0x0C))

/* ntoskrnl + ndis imports for the control device */
VOID        WINAPI IoCompleteRequest(PIRP, CHAR);
NDIS_STATUS WINAPI NdisMRegisterDevice(NDIS_HANDLE, PNDIS_STRING, PNDIS_STRING,
                                       PDRIVER_DISPATCH*, PDEVICE_OBJECT*, PNDIS_HANDLE);
NDIS_STATUS WINAPI NdisMDeregisterDevice(NDIS_HANDLE);

#endif /* NDIS5_H */
