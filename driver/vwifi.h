/* vwifi.h - types for the software 802.11 test miniport.
 * NDIS / NDIS_802_11_* types come from the DDK (ndis.h/ntddndis.h). */
#ifndef VWIFI_H
#define VWIFI_H

typedef struct _VWIFI_BSS {
    NDIS_802_11_SSID Ssid;
    UCHAR            Bssid[6];
    ULONG            Privacy;            /* NDIS_WLAN_BSSID.Privacy: 0=open 1=secured */
    ULONG            EncStatus;          /* Ndis802_11*EncryptionStatus: 1=open 0=WEP 4=WPA 6=WPA2 */
    ULONG            AuthMode;           /* Ndis802_11AuthenticationMode */
    LONG             Rssi;               /* dBm */
    ULONG            InfrastructureMode; /* Ndis802_11Infrastructure / IBSS */
    ULONG            Channel;            /* DSConfig, kHz */
} VWIFI_BSS;

#endif
