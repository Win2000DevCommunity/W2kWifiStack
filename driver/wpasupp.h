/* wpasupp.h - WPA2-PSK (RSN/CCMP) 4-way handshake supplicant, freestanding.
 * Pure logic over byte buffers: parse EAPOL-Key msg1/msg3, build msg2/msg4,
 * verify/compute the MIC, unwrap the GTK. No I/O, no allocation. Used by
 * wlset.sys (driver) and validated natively against a reference AP.
 *
 * EAPOL-Key payload layout (offsets from the 802.1X payload start):
 *  0 ver, 1 type(=3), 2..3 len, 4 desc(=2 RSN), 5..6 keyinfo, 7..8 keylen,
 *  9..16 replay, 17..48 nonce, 49..64 iv, 65..72 rsc, 73..80 keyid,
 *  81..96 MIC, 97..98 keydatalen, 99.. keydata
 */
#ifndef WPASUPP_H
#define WPASUPP_H
#include "wpacrypt.h"

#define EK_VER 0
#define EK_DESC 4     /* key descriptor type: 254 (0xFE)=WPA, 2=RSN - must be echoed */
#define EK_KEYINFO 5
#define EK_KEYLEN 7
#define EK_REPLAY 9
#define EK_NONCE 17
#define EK_IV  49
#define EK_MIC 81
#define EK_KDLEN 97
#define EK_KDATA 99

/* key info bits */
#define KI_PAIRWISE 0x0008
#define KI_INSTALL  0x0040
#define KI_ACK      0x0080
#define KI_MIC      0x0100
#define KI_SECURE   0x0200
#define KI_ENCRYPTED 0x1000

typedef struct {
    u8 pmk[32];
    u8 aa[6], spa[6];           /* AP addr, STA addr */
    u8 anonce[32], snonce[32];
    u8 ptk[64];                 /* KCK 0..15, KEK 16..31, TK 32..(47 CCMP / 63 TKIP) */
    u8 gtk[32]; int gtk_len, gtk_id;
    u8 replay[8];
    int state;                  /* 0 idle, 2 got msg1/sent msg2, 4 done */
    int ver;                    /* key descriptor version: 1=WPA/TKIP (MD5+RC4), 2=WPA2/CCMP (SHA1+AES) */
    u8 assoc_ie[128]; int assoc_ie_len;  /* the card's OWN assoc-request RSN/WPA IE; msg2 must echo it verbatim (0 = use the built-in IE) */
} WPA_SUPP;

static u32 be16_(const u8* p){ return (p[0]<<8)|p[1]; }
static void put_be16_(u8* p,u32 v){ p[0]=(u8)(v>>8); p[1]=(u8)v; }

static void wpa_supp_init(WPA_SUPP* s,const u8* pmk,const u8* aa,const u8* spa,const u8* snonce){
    int i; for(i=0;i<32;i++) s->pmk[i]=pmk[i];
    for(i=0;i<6;i++){ s->aa[i]=aa[i]; s->spa[i]=spa[i]; }
    for(i=0;i<32;i++) s->snonce[i]=snonce[i];
    s->state=0; s->gtk_len=0; s->assoc_ie_len=0;
}

/* standard WPA2-PSK/CCMP RSN IE the STA puts in msg2 (key descriptor version 2) */
static int wpa_rsn_ie(u8* o){
    static const u8 ie[]={0x30,0x14,0x01,0x00, 0x00,0x0f,0xac,0x04,
        0x01,0x00, 0x00,0x0f,0xac,0x04, 0x01,0x00, 0x00,0x0f,0xac,0x02, 0x00,0x00};
    int i; for(i=0;i<(int)sizeof(ie);i++) o[i]=ie[i]; return (int)sizeof(ie);
}
/* standard WPA-PSK/TKIP vendor IE the STA puts in msg2 (key descriptor version 1) */
static int wpa_wpa_ie(u8* o){
    static const u8 ie[]={0xdd,0x16,0x00,0x50,0xf2,0x01,0x01,0x00,
        0x00,0x50,0xf2,0x02, 0x01,0x00, 0x00,0x50,0xf2,0x02, 0x01,0x00, 0x00,0x50,0xf2,0x02};
    int i; for(i=0;i<(int)sizeof(ie);i++) o[i]=ie[i]; return (int)sizeof(ie);
}

/* compute the EAPOL-Key MIC (128-bit), whose MIC field must already be zeroed.
 * Key descriptor version 1 (WPA/TKIP) uses HMAC-MD5; version 2 (WPA2/CCMP) HMAC-SHA1. */
static void eapol_mic(const u8* kck,const u8* eapol,int len,u8* mic16,int ver){
    u8 h[20]; int i;
    if(ver==1) hmac_md5(kck,16,eapol,len,h);
    else       hmac_sha1(kck,16,eapol,len,h);
    for(i=0;i<16;i++) mic16[i]=h[i];
}
/* decrypt EAPOL-Key key data into plain[]: AES-unwrap (ver2) or RC4 (ver1).
 * Returns the plaintext length, or 0. */
static int eapol_keydata_decrypt(const WPA_SUPP* s,const u8* in,int kdlen,int ver,u8* plain){
    int i;
    if(ver==1){
        u8 rk[32]; if(kdlen>256) kdlen=256;
        for(i=0;i<16;i++) rk[i]=in[EK_IV+i];          /* RC4 key = Key IV || KEK */
        for(i=0;i<16;i++) rk[16+i]=s->ptk[16+i];
        rc4_crypt(rk,32,in+EK_KDATA,plain,kdlen,256); /* discard first 256 keystream bytes */
        return kdlen;
    }
    if(kdlen>=16 && (kdlen%8)==0 && aes_unwrap(s->ptk+16, in+EK_KDATA, kdlen-8, plain)) return kdlen-8;
    return 0;
}
/* pull a GTK out of decrypted key data: a WPA2 GTK-KDE (dd ... 00-0f-ac 01) or,
 * for WPA/TKIP, the raw group key. */
static void eapol_extract_gtk(WPA_SUPP* s,const u8* plain,int pl,u32 ki,int ver){
    int i,q=0;
    if(ver==2){
        while(q+2<=pl){
            int dl=plain[q+1];
            if(plain[q]==0xdd && dl>=6 && plain[q+2]==0x00&&plain[q+3]==0x0f&&plain[q+4]==0xac&&plain[q+5]==0x01){
                s->gtk_id=plain[q+6]&0x03; s->gtk_len=dl-6; if(s->gtk_len>32)s->gtk_len=32;
                for(i=0;i<s->gtk_len;i++) s->gtk[i]=plain[q+8+i];
            }
            if(dl==0) break; q+=2+dl;
        }
    } else {                                           /* WPA/TKIP: raw GTK */
        s->gtk_id=(ki>>4)&0x03; s->gtk_len=pl>32?32:pl;
        for(i=0;i<s->gtk_len;i++) s->gtk[i]=plain[i];
    }
}

/* Process an incoming EAPOL-Key frame (802.1X payload, not incl. Ethernet hdr).
 * Builds the response (msg2 or msg4) into out[] and returns its length, or 0. */
static int wpa_supp_rx(WPA_SUPP* s,const u8* in,int len,u8* out){
    u32 ki; int i, ver;
    if(len<EK_KDATA || in[1]!=3) return 0;            /* not EAPOL-Key */
    ki=be16_(in+EK_KEYINFO);
    ver = (int)(ki & 0x07); if(ver!=1 && ver!=2) ver=2;   /* 1=TKIP(MD5/RC4) 2=CCMP(SHA1/AES) */

    if(!(ki&KI_PAIRWISE)){                            /* ---- group-key handshake (GTK/rekey) ---- */
        u8 tmp[256],mic[16]; int kdlen;
        if(!((ki&KI_MIC)&&(ki&KI_ACK))) return 0;
        if(len>256 || s->state<2) return 0;
        for(i=0;i<len;i++) tmp[i]=in[i]; for(i=0;i<16;i++) tmp[EK_MIC+i]=0;
        eapol_mic(s->ptk,tmp,len,mic,ver);
        if(memcmp_(mic,in+EK_MIC,16)!=0) return 0;
        kdlen=be16_(in+EK_KDLEN);
        if((ki&KI_ENCRYPTED) && kdlen>0){ u8 plain[256];
            int pl=eapol_keydata_decrypt(s,in,kdlen,ver,plain);
            if(pl>0) eapol_extract_gtk(s,plain,pl,ki,ver);
        }
        for(i=0;i<8;i++) s->replay[i]=in[EK_REPLAY+i];
        for(i=0;i<256;i++) out[i]=0;
        out[0]=in[0]; out[1]=3; out[EK_DESC]=in[EK_DESC];   /* echo descriptor type (WPA/RSN) */
        put_be16_(out+EK_KEYINFO, (u32)ver|KI_MIC|KI_SECURE);
        { int klen=be16_(in+EK_KEYLEN); put_be16_(out+EK_KEYLEN,klen); }
        for(i=0;i<8;i++) out[EK_REPLAY+i]=s->replay[i];
        put_be16_(out+EK_KDLEN,0);
        put_be16_(out+2, EK_KDATA-4);
        eapol_mic(s->ptk,out,EK_KDATA,out+EK_MIC,ver);
        s->state=4;
        return EK_KDATA;
    }

    if((ki&KI_ACK) && !(ki&KI_MIC)){                  /* ---- msg1 ---- */
        int p=0,klen,ielen;
        s->ver=ver;
        for(i=0;i<32;i++) s->anonce[i]=in[EK_NONCE+i];
        for(i=0;i<8;i++)  s->replay[i]=in[EK_REPLAY+i];
        wpa_ptk(s->pmk,s->aa,s->spa,s->anonce,s->snonce,s->ptk,64);   /* 512-bit PTK (covers TKIP TK) */
        for(i=0;i<256;i++) out[i]=0;
        out[0]=in[0]; out[1]=3; out[EK_DESC]=in[EK_DESC];  /* ver, EAPOL-Key, descriptor type */
        put_be16_(out+EK_KEYINFO, (u32)ver|KI_PAIRWISE|KI_MIC);
        klen=be16_(in+EK_KEYLEN); put_be16_(out+EK_KEYLEN, klen);
        for(i=0;i<8;i++) out[EK_REPLAY+i]=s->replay[i];
        for(i=0;i<32;i++) out[EK_NONCE+i]=s->snonce[i];               /* SNonce */
        /* The msg2 key data MUST be the exact RSN/WPA IE the STA sent in its own
         * association request -- the AP compares them byte-for-byte and rejects a
         * mismatch (e.g. a mixed WPA/WPA2 AP advertises group cipher TKIP, so a
         * hardcoded CCMP-group IE is refused). Echo the card's real assoc IE when the
         * driver captured it; fall back to the built-in IE only if it couldn't. */
        if(s->assoc_ie_len>0){ for(i=0;i<s->assoc_ie_len;i++) out[EK_KDATA+i]=s->assoc_ie[i]; ielen=s->assoc_ie_len; }
        else ielen = (ver==1) ? wpa_wpa_ie(out+EK_KDATA) : wpa_rsn_ie(out+EK_KDATA);
        put_be16_(out+EK_KDLEN, ielen);
        p=EK_KDATA+ielen;
        put_be16_(out+2, p-4);
        eapol_mic(s->ptk, out, p, out+EK_MIC, ver);
        s->state=2;
        return p;
    }
    if((ki&KI_MIC) && (ki&KI_ACK) && (ki&KI_INSTALL)){ /* ---- msg3 ---- */
        u8 tmp[256],mic[16]; int kdlen,p;
        if(len>256) return 0;
        for(i=0;i<len;i++) tmp[i]=in[i];
        for(i=0;i<16;i++) tmp[EK_MIC+i]=0;
        eapol_mic(s->ptk,tmp,len,mic,ver);
        if(memcmp_(mic,in+EK_MIC,16)!=0){ s->state=-1; return 0; }    /* bad MIC */
        kdlen=be16_(in+EK_KDLEN);
        if((ki&KI_ENCRYPTED) && kdlen>0){ u8 plain[256];
            int pl=eapol_keydata_decrypt(s,in,kdlen,ver,plain);       /* WPA2: GTK KDE; WPA: may carry GTK */
            if(pl>0) eapol_extract_gtk(s,plain,pl,ki,ver);
        }
        for(i=0;i<8;i++) s->replay[i]=in[EK_REPLAY+i];
        for(i=0;i<256;i++) out[i]=0;
        out[0]=in[0]; out[1]=3; out[EK_DESC]=in[EK_DESC];   /* echo descriptor type (WPA/RSN) */
        put_be16_(out+EK_KEYINFO, (u32)ver|KI_PAIRWISE|KI_MIC|KI_SECURE);
        { int klen=be16_(in+EK_KEYLEN); put_be16_(out+EK_KEYLEN,klen); }
        for(i=0;i<8;i++) out[EK_REPLAY+i]=s->replay[i];
        put_be16_(out+EK_KDLEN,0);
        p=EK_KDATA;
        put_be16_(out+2,p-4);
        eapol_mic(s->ptk,out,p,out+EK_MIC,ver);
        s->state=4;
        return p;
    }
    return 0;
}

#endif
