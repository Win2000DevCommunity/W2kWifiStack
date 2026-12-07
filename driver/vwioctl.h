/* vwioctl.h - shared user/kernel ABI for the vwifi control device (\\.\VWIFI).
 *
 * This is the REAL pipe between the ported XP wireless UI (user mode, via the
 * wzcsapi shim wzx.dll) and the vwifi NDIS miniport (kernel). The UI asks the
 * driver for its live scan list / association state and drives connect/
 * disconnect through here - no synthetic network list in the UI layer.
 *
 * Both vwifi.c (kernel, built with ndis5.h base types) and wzx.c (user, Win32)
 * include this. Only fixed-size plain-integer fields so the layout is identical
 * on both sides (32-bit MSVC ABI). All structs are 4-byte aligned by design.
 */
#ifndef VWIOCTL_H
#define VWIOCTL_H

#ifndef CTL_CODE
#define CTL_CODE(dt,fn,m,acc) (((dt)<<16)|((acc)<<14)|((fn)<<2)|(m))
#endif

#define VWIFI_IOCTL_DEVTYPE 0x8000

/* METHOD_BUFFERED, FILE_ANY_ACCESS: in/out share Irp->AssociatedIrp.SystemBuffer */
#define IOCTL_VWIFI_SCAN       CTL_CODE(VWIFI_IOCTL_DEVTYPE, 0x800, 0, 0)  /* out: VWIFI_IOCTL_SCAN  */
#define IOCTL_VWIFI_STATE      CTL_CODE(VWIFI_IOCTL_DEVTYPE, 0x801, 0, 0)  /* out: VWIFI_IOCTL_STATE */
#define IOCTL_VWIFI_CONNECT    CTL_CODE(VWIFI_IOCTL_DEVTYPE, 0x802, 0, 0)  /* in:  VWIFI_IOCTL_CONNECT */
#define IOCTL_VWIFI_DISCONNECT CTL_CODE(VWIFI_IOCTL_DEVTYPE, 0x803, 0, 0)  /* in/out: none */
#define IOCTL_VWIFI_EAPOL_CNT  CTL_CODE(VWIFI_IOCTL_DEVTYPE, 0x804, 0, 0)  /* out: ULONG EAPOL frames sent by protocols */

#define VWIFI_IOCTL_MAXNET 16

/* one scanned BSS, as the driver sees it. EncStatus/AuthMode use the NDIS
 * 802.11 enum values the UI already classifies:
 *   EncStatus (Ndis802_11*EncryptionStatus): 1=disabled(open) 0=WEP 4=TKIP(WPA) 6=AES(WPA2)
 *   AuthMode  (Ndis802_11AuthenticationMode): 0=Open 1=Shared 3=WPA 4=WPA-PSK 6=WPA2 7=WPA2-PSK */
typedef struct _VWIFI_IOCTL_NET {
    unsigned char  Bssid[6];
    unsigned char  Pad[2];
    unsigned long  SsidLen;
    unsigned char  Ssid[32];
    long           Rssi;        /* dBm (negative) */
    unsigned long  EncStatus;
    unsigned long  AuthMode;
    unsigned long  Channel;     /* DSConfig centre frequency, kHz */
} VWIFI_IOCTL_NET;              /* 6+2+4+32+4+4+4+4 = 60 bytes */

typedef struct _VWIFI_IOCTL_SCAN {
    unsigned long   Count;
    VWIFI_IOCTL_NET Net[VWIFI_IOCTL_MAXNET];
} VWIFI_IOCTL_SCAN;

typedef struct _VWIFI_IOCTL_STATE {
    unsigned long Connected;    /* 0/1 */
    unsigned long SsidLen;
    unsigned char Ssid[32];     /* current (desired) SSID */
    long          Rssi;
    unsigned long EncStatus;
    unsigned long AuthMode;
} VWIFI_IOCTL_STATE;

typedef struct _VWIFI_IOCTL_CONNECT {
    unsigned long SsidLen;
    unsigned char Ssid[32];
} VWIFI_IOCTL_CONNECT;

#endif /* VWIOCTL_H */
