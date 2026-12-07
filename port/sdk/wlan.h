/* wlan.h - public Windows "Native Wifi" API surface (XP SP2/SP3 wlanapi.dll).
 * Clean-room declarations of the documented types/prototypes this compat DLL
 * re-implements on top of Windows 2000 WZC. Public layouts, stable since XP SP2.
 */
#ifndef WLAN_H
#define WLAN_H
#include "wlbase.h"

typedef struct _GUID { DWORD Data1; WORD Data2; WORD Data3; BYTE Data4[8]; } GUID;

#define WLAN_MAX_NAME_LENGTH        256
#define DOT11_SSID_MAX_LENGTH       32
#define WLAN_MAX_PHY_TYPE_NUMBER    8
#define WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES 0x00000001
#define WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_MANUAL_HIDDEN_PROFILES 0x00000002
#define WLAN_AVAILABLE_NETWORK_CONNECTED            0x00000001
#define WLAN_AVAILABLE_NETWORK_HAS_PROFILE          0x00000002

typedef DWORD WLAN_REASON_CODE;
typedef ULONG WLAN_SIGNAL_QUALITY; /* 0..100 */

typedef struct _DOT11_SSID { ULONG uSSIDLength; UCHAR ucSSID[DOT11_SSID_MAX_LENGTH]; } DOT11_SSID, *PDOT11_SSID;
typedef UCHAR DOT11_MAC_ADDRESS[6];

typedef enum _DOT11_BSS_TYPE { dot11_BSS_type_infrastructure=1, dot11_BSS_type_independent=2, dot11_BSS_type_any=3 } DOT11_BSS_TYPE;
typedef enum _DOT11_PHY_TYPE { dot11_phy_type_unknown=0, dot11_phy_type_any=0, dot11_phy_type_fhss=1, dot11_phy_type_dsss=2, dot11_phy_type_irbaseband=3, dot11_phy_type_ofdm=4, dot11_phy_type_hrdsss=5, dot11_phy_type_erp=6 } DOT11_PHY_TYPE;
typedef enum _DOT11_AUTH_ALGORITHM { DOT11_AUTH_ALGO_80211_OPEN=1, DOT11_AUTH_ALGO_80211_SHARED_KEY=2, DOT11_AUTH_ALGO_WPA=3, DOT11_AUTH_ALGO_WPA_PSK=4, DOT11_AUTH_ALGO_WPA_NONE=5, DOT11_AUTH_ALGO_RSNA=6, DOT11_AUTH_ALGO_RSNA_PSK=7 } DOT11_AUTH_ALGORITHM;
typedef enum _DOT11_CIPHER_ALGORITHM { DOT11_CIPHER_ALGO_NONE=0, DOT11_CIPHER_ALGO_WEP40=1, DOT11_CIPHER_ALGO_TKIP=2, DOT11_CIPHER_ALGO_CCMP=4, DOT11_CIPHER_ALGO_WEP104=5, DOT11_CIPHER_ALGO_WEP=0x101 } DOT11_CIPHER_ALGORITHM;

typedef enum _WLAN_INTERFACE_STATE {
    wlan_interface_state_not_ready=0, wlan_interface_state_connected=1,
    wlan_interface_state_ad_hoc_network_formed=2, wlan_interface_state_disconnecting=3,
    wlan_interface_state_disconnected=4, wlan_interface_state_associating=5,
    wlan_interface_state_discovering=6, wlan_interface_state_authenticating=7
} WLAN_INTERFACE_STATE;

typedef struct _WLAN_INTERFACE_INFO {
    GUID                 InterfaceGuid;
    WCHAR                strInterfaceDescription[WLAN_MAX_NAME_LENGTH];
    WLAN_INTERFACE_STATE isState;
} WLAN_INTERFACE_INFO, *PWLAN_INTERFACE_INFO;

typedef struct _WLAN_INTERFACE_INFO_LIST {
    DWORD               dwNumberOfItems;
    DWORD               dwIndex;
    WLAN_INTERFACE_INFO InterfaceInfo[1];
} WLAN_INTERFACE_INFO_LIST, *PWLAN_INTERFACE_INFO_LIST;

typedef struct _WLAN_AVAILABLE_NETWORK {
    WCHAR                  strProfileName[WLAN_MAX_NAME_LENGTH];
    DOT11_SSID             dot11Ssid;
    DOT11_BSS_TYPE         dot11BssType;
    ULONG                  uNumberOfBssids;
    BOOL                   bNetworkConnectable;
    WLAN_REASON_CODE       wlanNotConnectableReason;
    ULONG                  uNumberOfPhyTypes;
    DOT11_PHY_TYPE         dot11PhyTypes[WLAN_MAX_PHY_TYPE_NUMBER];
    BOOL                   bMorePhyTypes;
    WLAN_SIGNAL_QUALITY    wlanSignalQuality;   /* 0..100 */
    BOOL                   bSecurityEnabled;
    DOT11_AUTH_ALGORITHM   dot11DefaultAuthAlgorithm;
    DOT11_CIPHER_ALGORITHM dot11DefaultCipherAlgorithm;
    DWORD                  dwFlags;
    DWORD                  dwReserved;
} WLAN_AVAILABLE_NETWORK, *PWLAN_AVAILABLE_NETWORK;

typedef struct _WLAN_AVAILABLE_NETWORK_LIST {
    DWORD                 dwNumberOfItems;
    DWORD                 dwIndex;
    WLAN_AVAILABLE_NETWORK Network[1];
} WLAN_AVAILABLE_NETWORK_LIST, *PWLAN_AVAILABLE_NETWORK_LIST;

typedef struct _WLAN_RATE_SET { ULONG uRateSetLength; USHORT usRateSet[126]; } WLAN_RATE_SET;
typedef struct _WLAN_BSS_ENTRY {
    DOT11_SSID        dot11Ssid;
    ULONG             uPhyId;
    DOT11_MAC_ADDRESS dot11Bssid;
    DOT11_BSS_TYPE    dot11BssType;
    DOT11_PHY_TYPE    dot11BssPhyType;
    LONG              lRssi;
    ULONG             uLinkQuality;
    BOOLEAN           bInRegDomain;
    USHORT            usBeaconPeriod;
    ULONGLONG         ullTimestamp;
    ULONGLONG         ullHostTimestamp;
    USHORT            usCapabilityInformation;
    ULONG             ulChCenterFrequency;
    WLAN_RATE_SET     wlanRateSet;
    ULONG             ulIeOffset;
    ULONG             ulIeSize;
} WLAN_BSS_ENTRY, *PWLAN_BSS_ENTRY;
typedef struct _WLAN_BSS_LIST {
    DWORD          dwTotalSize;
    DWORD          dwNumberOfItems;
    WLAN_BSS_ENTRY wlanBssEntries[1];
} WLAN_BSS_LIST, *PWLAN_BSS_LIST;

typedef enum _WLAN_INTERFACE_OPCODE {
    wlan_intf_opcode_autoconf_enabled=1,
    wlan_intf_opcode_current_connection=7,
    wlan_intf_opcode_channel_number=8,
    wlan_intf_opcode_rssi=0x1000d
} WLAN_INTERFACE_OPCODE;
typedef enum _WLAN_OPCODE_VALUE_TYPE { wlan_opcode_value_type_query_only=0, wlan_opcode_value_type_set_by_group_policy=1, wlan_opcode_value_type_set_by_user=2, wlan_opcode_value_type_invalid=3 } WLAN_OPCODE_VALUE_TYPE;

typedef enum _WLAN_CONNECTION_MODE {
    wlan_connection_mode_profile=0, wlan_connection_mode_temporary_profile,
    wlan_connection_mode_discovery_secure, wlan_connection_mode_discovery_unsecure,
    wlan_connection_mode_auto, wlan_connection_mode_invalid
} WLAN_CONNECTION_MODE;
typedef struct _DOT11_BSSID_LIST DOT11_BSSID_LIST;
typedef struct _WLAN_CONNECTION_PARAMETERS {
    WLAN_CONNECTION_MODE wlanConnectionMode;
    LPCWSTR              strProfile;
    PDOT11_SSID          pDot11Ssid;
    DOT11_BSSID_LIST    *pDesiredBssidList;
    DOT11_BSS_TYPE       dot11BssType;
    DWORD                dwFlags;
} WLAN_CONNECTION_PARAMETERS, *PWLAN_CONNECTION_PARAMETERS;

typedef struct _WLAN_PROFILE_INFO { WCHAR strProfileName[WLAN_MAX_NAME_LENGTH]; DWORD dwFlags; } WLAN_PROFILE_INFO;
typedef struct _WLAN_PROFILE_INFO_LIST { DWORD dwNumberOfItems; DWORD dwIndex; WLAN_PROFILE_INFO ProfileInfo[1]; } WLAN_PROFILE_INFO_LIST, *PWLAN_PROFILE_INFO_LIST;

typedef void (WINAPI *WLAN_NOTIFICATION_CALLBACK)(void*, PVOID);

#define WLAN_API_VERSION_1_0 0x00000001
#define WLAN_API_VERSION_2_0 0x00000002

/* ---- exported surface (36) ---- */
DWORD WINAPI WlanOpenHandle(DWORD dwClientVersion, PVOID pReserved, PDWORD pdwNegotiatedVersion, PHANDLE phClientHandle);
DWORD WINAPI WlanCloseHandle(HANDLE hClientHandle, PVOID pReserved);
DWORD WINAPI WlanEnumInterfaces(HANDLE hClientHandle, PVOID pReserved, PWLAN_INTERFACE_INFO_LIST *ppInterfaceList);
DWORD WINAPI WlanScan(HANDLE hClientHandle, const GUID *pInterfaceGuid, const DOT11_SSID *pDot11Ssid, PVOID pIeData, PVOID pReserved);
DWORD WINAPI WlanGetAvailableNetworkList(HANDLE hClientHandle, const GUID *pInterfaceGuid, DWORD dwFlags, PVOID pReserved, PWLAN_AVAILABLE_NETWORK_LIST *ppAvailableNetworkList);
DWORD WINAPI WlanGetNetworkBssList(HANDLE hClientHandle, const GUID *pInterfaceGuid, const DOT11_SSID *pDot11Ssid, DOT11_BSS_TYPE dot11BssType, BOOL bSecurityEnabled, PVOID pReserved, PWLAN_BSS_LIST *ppWlanBssList);
DWORD WINAPI WlanQueryInterface(HANDLE hClientHandle, const GUID *pInterfaceGuid, WLAN_INTERFACE_OPCODE OpCode, PVOID pReserved, PDWORD pdwDataSize, PVOID *ppData, WLAN_OPCODE_VALUE_TYPE *pWlanOpcodeValueType);
DWORD WINAPI WlanSetInterface(HANDLE hClientHandle, const GUID *pInterfaceGuid, WLAN_INTERFACE_OPCODE OpCode, DWORD dwDataSize, const PVOID pData, PVOID pReserved);
DWORD WINAPI WlanConnect(HANDLE hClientHandle, const GUID *pInterfaceGuid, const WLAN_CONNECTION_PARAMETERS *pConnectionParameters, PVOID pReserved);
DWORD WINAPI WlanDisconnect(HANDLE hClientHandle, const GUID *pInterfaceGuid, PVOID pReserved);
DWORD WINAPI WlanRegisterNotification(HANDLE hClientHandle, DWORD dwNotifSource, BOOL bIgnoreDuplicate, WLAN_NOTIFICATION_CALLBACK funcCallback, PVOID pCallbackContext, PVOID pReserved, PDWORD pdwPrevNotifSource);
DWORD WINAPI WlanGetProfileList(HANDLE hClientHandle, const GUID *pInterfaceGuid, PVOID pReserved, PWLAN_PROFILE_INFO_LIST *ppProfileList);
DWORD WINAPI WlanGetProfile(HANDLE hClientHandle, const GUID *pInterfaceGuid, LPCWSTR strProfileName, PVOID pReserved, LPWSTR *pstrProfileXml, PDWORD pdwFlags, PDWORD pdwGrantedAccess);
DWORD WINAPI WlanSetProfile(HANDLE hClientHandle, const GUID *pInterfaceGuid, DWORD dwFlags, LPCWSTR strProfileXml, LPCWSTR strAllUserProfileSecurity, BOOL bOverwrite, PVOID pReserved, PDWORD pdwReasonCode);
DWORD WINAPI WlanDeleteProfile(HANDLE hClientHandle, const GUID *pInterfaceGuid, LPCWSTR strProfileName, PVOID pReserved);
PVOID WINAPI WlanAllocateMemory(DWORD dwMemorySize);
VOID  WINAPI WlanFreeMemory(PVOID pMemory);
DWORD WINAPI WlanReasonCodeToString(DWORD dwReasonCode, DWORD dwBufferSize, PWCHAR pStringBuffer, PVOID pReserved);

#endif /* WLAN_H */
