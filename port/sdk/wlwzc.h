/* wlwzc.h - Windows 2000 (NT 5.0) Wireless Zero Configuration client ABI.
 *
 * The compat layer drives the WZC service that Windows 2000 SP4 already ships
 * (wzcsvc.dll / wzcsapi.dll, 5.0.2195.x) instead of opening \Device\Ndisuio
 * directly. WZCSVC already owns the NDISUIO binding and performs scanning, so
 * going through it avoids the ERROR_BUSY (170) binding conflict that a direct
 * NDISUIO client hits while the service is running.
 *
 * INTF_ENTRY pointer-field offsets below were recovered from the supplied
 * Windows 2000 wzcsapi.dll (5.0.2195.6604) by disassembling WZCDeleteIntfObj,
 * which MIDL_user_free()s every embedded pointer:
 *     +0x00 wszGuid   +0x04 wszDescr
 *     +0x28 +0x30 +0x38 +0x40 +0x48  -> pData of five RAW_DATA blocks whose
 *     length words sit at +0x24 +0x2C +0x34 +0x3C +0x44.
 * The NDIS 802.11 types are the public, W2K/XP-stable DDK layouts.
 */
#ifndef WLWZC_H
#define WLWZC_H
#include "wlbase.h"

/* ---- RAW_DATA ---- */
typedef struct _RAW_DATA { DWORD dwDataLen; LPBYTE pData; } RAW_DATA, *PRAW_DATA;

/* ---- interface key table (WZCEnumInterfaces output) ---- */
typedef struct _INTF_KEY_ENTRY { LPWSTR wszGuid; } INTF_KEY_ENTRY, *PINTF_KEY_ENTRY;
typedef struct _INTFS_KEY_TABLE {
    DWORD           dwNumIntfs;
    PINTF_KEY_ENTRY pIntfs;
} INTFS_KEY_TABLE, *PINTFS_KEY_TABLE;

/* ---- INTF_ENTRY (offsets pinned from the W2K binary; tail padded) ---- */
#pragma pack(push,1)
typedef struct _INTF_ENTRY {
    LPWSTR   wszGuid;             /* 0x00 */
    LPWSTR   wszDescr;            /* 0x04 */
    ULONG    ulMediaState;        /* 0x08 */
    ULONG    ulMediaType;         /* 0x0C */
    ULONG    ulPhysicalMediaType; /* 0x10 */
    LONG     nInfraMode;          /* 0x14 */
    LONG     nAuthMode;           /* 0x18 */
    LONG     nWepStatus;          /* 0x1C */
    DWORD    dwCtlFlags;          /* 0x20 */
    DWORD    dwCapabilities;      /* 0x24  <-- was missing: shifted every rd* below */
    RAW_DATA rdSSID;              /* 0x28 len / 0x2C pData  - current SSID */
    RAW_DATA rdBSSID;             /* 0x30 len / 0x34 pData  - current BSSID */
    RAW_DATA rdBSSIDList;         /* 0x38 len / 0x3C pData  - visible list (scan) */
    RAW_DATA rdStSSIDList;        /* 0x40 len / 0x44 pData  - preferred list */
    RAW_DATA rdCtrlData;          /* 0x48 len / 0x4C pData  - control blob */
    RAW_DATA rdNdisScan;          /* 0x50 len / 0x54 pData  - raw scan blob (freed by INTF 0x40000) */
    DWORD    bInitialized;        /* 0x58 */
    DWORD    nValid;              /* 0x5C */
    BYTE     _reserved_tail[24];  /* 0x60 - safety pad for 5.0 variants */
} INTF_ENTRY, *PINTF_ENTRY;
#pragma pack(pop)

/* dwInFlags / dwOutFlags selector bits for WZCQueryInterface/WZCSetInterface */
#define INTF_ALL            0xFFFFFFFF
#define INTF_ALL_FLAGS      0x0000FFFF
#define INTF_CM_MASK        0x00000070
#define INTF_ENUM_ALL       0x00000006
#define INTF_DESCR          0x00000001
#define INTF_NDISMEDIA      0x00000002
#define INTF_PREFLIST       0x00000800   /* rdStSSIDList (preferred SSIDs) */
#define INTF_ALL_OIDS       0x00008000
#define INTF_BSSIDLIST      0x00002000   /* rdBSSIDList  (visible networks) */
#define INTF_SSID           0x00010000
#define INTF_INFRAMODE      0x00040000
#define INTF_AUTHMODE       0x00080000
#define INTF_WEPSTATUS      0x00100000
#define INTF_ADD            0x20000000
#define INTF_DEL            0x40000000

/* ulMediaState */
#define WZC_MEDIA_STATE_CONNECTED    0
#define WZC_MEDIA_STATE_DISCONNECTED 1

/* nInfraMode (NDIS_802_11_NETWORK_INFRASTRUCTURE) */
#define Ndis802_11IBSS           0
#define Ndis802_11Infrastructure 1
#define Ndis802_11AutoUnknown    2

/* nAuthMode (NDIS_802_11_AUTHENTICATION_MODE) */
#define Ndis802_11AuthModeOpen       0
#define Ndis802_11AuthModeShared     1
#define Ndis802_11AuthModeAutoSwitch 2
#define Ndis802_11AuthModeWPA        3
#define Ndis802_11AuthModeWPAPSK     4
#define Ndis802_11AuthModeWPANone    5

/* nWepStatus (NDIS_802_11_WEP_STATUS / encryption) */
#define Ndis802_11WEPEnabled     0
#define Ndis802_11Encryption1Enabled 0
#define Ndis802_11WEPDisabled    1
#define Ndis802_11EncryptionDisabled 1
#define Ndis802_11Encryption2Enabled 4
#define Ndis802_11Encryption3Enabled 6

/* ---- public NDIS 802.11 types (stable W2K/XP) ---- */
typedef UCHAR NDIS_802_11_MAC_ADDRESS[6];
typedef LONG  NDIS_802_11_RSSI;   /* dBm */

typedef struct _NDIS_802_11_SSID {
    ULONG SsidLength;             /* 0..32 */
    UCHAR Ssid[32];
} NDIS_802_11_SSID, *PNDIS_802_11_SSID;

typedef struct _NDIS_802_11_CONFIGURATION_FH {
    ULONG Length; ULONG HopPattern; ULONG HopSet; ULONG DwellTime;
} NDIS_802_11_CONFIGURATION_FH;

typedef struct _NDIS_802_11_CONFIGURATION {
    ULONG Length;
    ULONG BeaconPeriod;
    ULONG ATIMWindow;
    ULONG DSConfig;               /* frequency in kHz */
    NDIS_802_11_CONFIGURATION_FH FHConfig;
} NDIS_802_11_CONFIGURATION;

typedef UCHAR NDIS_802_11_RATES[8];

/* NDIS_WLAN_BSSID body as wrapped by WZC_WLAN_CONFIG. The leading
 * Length/dwCtlFlags pair is the WZC extension; the rest is NDIS_WLAN_BSSID. */
#pragma pack(push,1)
typedef struct _WZC_WLAN_CONFIG {
    ULONG   Length;                 /* 0x00 bytes in this entry (stride) */
    ULONG   dwCtlFlags;             /* 0x04 WZC flags (WZCCTL_*) */
    NDIS_802_11_MAC_ADDRESS MacAddress; /* 0x08 BSSID */
    UCHAR   Reserved[2];            /* 0x0E */
    NDIS_802_11_SSID Ssid;          /* 0x10 SsidLength + Ssid[32] (public offset) */
    ULONG   Privacy;                /* 0x34 1 = WEP/encryption required */
    NDIS_802_11_RSSI Rssi;          /* 0x38 signal, dBm */
    ULONG   NetworkTypeInUse;       /* 0x3C Ndis802_11DS etc. */
    NDIS_802_11_CONFIGURATION Configuration; /* 0x40 */
    ULONG   InfrastructureMode;     /* ...  Ndis802_11Infrastructure/IBSS */
    NDIS_802_11_RATES SupportedRates;
    ULONG   KeyIndex;
    ULONG   KeyLength;
    UCHAR   KeyMaterial[32];        /* 0x74 */
    ULONG   AuthenticationMode;     /* 0x94 */
    /* The VAN dialog strides its rdNdisScan entries by a FIXED 0x2c8 bytes and
     * uses the tail (incl. +0x98/+0x9c) as in-place linked-list pointers, so each
     * entry must be exactly 0x2c8 bytes.  Standard WZC fields live in the first
     * 0x98; the rest is zeroed scratch. */
    UCHAR   _wzcTail[0x2c8 - 0x98]; /* 0x98 .. 0x2c8 */
} WZC_WLAN_CONFIG, *PWZC_WLAN_CONFIG;
#pragma pack(pop)

#define WZCCTL_WEP_KEY_PRESENT  0x00000001
#define WZCCTL_VOLATILE         0x00000002
#define WZCCTL_POLICY           0x00000004
#define WZCCTL_ONEX_ENABLED     0x00000080

/* WZC_802_11_CONFIG_LIST: header then variable WZC_WLAN_CONFIG entries.
 * Stride by each entry's Length field, never by sizeof(WZC_WLAN_CONFIG). */
typedef struct _WZC_802_11_CONFIG_LIST {
    ULONG           NumberOfItems;
    ULONG           Index;
    WZC_WLAN_CONFIG Config[1];
} WZC_802_11_CONFIG_LIST, *PWZC_802_11_CONFIG_LIST;

/* ---- wzcsapi entry points (W2K 5.0) ---- */
#ifndef WZX_BUILD_DLL
APIimp DWORD WINAPI WZCEnumInterfaces(LPWSTR pSrvAddr, PINTFS_KEY_TABLE pIntfs);
APIimp DWORD WINAPI WZCQueryInterface(LPWSTR pSrvAddr, DWORD dwInFlags, PINTF_ENTRY pIntf, LPDWORD pdwOutFlags);
APIimp DWORD WINAPI WZCSetInterface(LPWSTR pSrvAddr, DWORD dwInFlags, PINTF_ENTRY pIntf, LPDWORD pdwOutFlags);
APIimp DWORD WINAPI WZCRefreshInterface(LPWSTR pSrvAddr, DWORD dwInFlags, PINTF_ENTRY pIntf, LPDWORD pdwOutFlags);
APIimp DWORD WINAPI WZCDeleteIntfObj(PINTF_ENTRY pIntf);
#endif

#endif /* WLWZC_H */
