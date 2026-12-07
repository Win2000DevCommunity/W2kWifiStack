/* test_handshake.c - native end-to-end validation of the WPA supplicant state
 * machine (wpasupp.h) against a reference authenticator (AP), for both
 * WPA2/CCMP (key descriptor version 2) and WPA/TKIP (version 1).
 *
 * Builds msg1/msg3/group-msg1 exactly as a real AP would, feeds them to
 * wpa_supp_rx(), and verifies the supplicant's msg2/msg4/group-response:
 *   - the frame MICs verify under the shared KCK,
 *   - the PTK the supplicant derived matches the AP's,
 *   - the GTK the supplicant extracted matches the AP's GTK.
 *
 * Pure byte logic; compiled natively. No NDIS, no I/O.
 */
#include <stdio.h>
#include <string.h>
#include "wpasupp.h"

/* ---- reference AP state ---- */
typedef struct {
    u8 pmk[32], aa[6], spa[6], anonce[32], snonce[32];
    u8 ptk[64];
    u8 gtk[32]; int gtk_len, gtk_id;
    u8 replay[8];
    int ver;
} AP;

static int fails = 0;
static void check(const char* what, int ok){
    printf("   %-52s %s\n", what, ok ? "OK" : "*** FAIL ***");
    if(!ok) fails++;
}

static void put_be16(u8* p, u32 v){ p[0]=(u8)(v>>8); p[1]=(u8)v; }
static u32  get_be16(const u8* p){ return (p[0]<<8)|p[1]; }

/* write the 16-byte EAPOL-Key MIC (frame's MIC field must already be zero).
 * NB: the digest is 20 bytes for SHA1 - compute into a temp, copy only 16,
 * exactly as the production eapol_mic() does, so we never clobber keydata. */
static void ap_set_mic(AP* ap, u8* fr, int len){
    u8 h[20]; int i;
    if(ap->ver==1) hmac_md5(ap->ptk,16,fr,len,h); else hmac_sha1(ap->ptk,16,fr,len,h);
    for(i=0;i<16;i++) fr[EK_MIC+i]=h[i];
}

#define DESC_TYPE(ap) ((ap)->ver==1 ? 254 : 2)   /* 254=WPA, 2=RSN */

/* AP builds msg1: ANonce, no MIC */
static int ap_msg1(AP* ap, u8* out){
    int i;
    memset(out,0,256);
    out[0]=(u8)ap->ver; out[1]=3; out[EK_DESC]=(u8)DESC_TYPE(ap);
    put_be16(out+EK_KEYINFO, (u32)ap->ver|KI_PAIRWISE|KI_ACK);
    put_be16(out+EK_KEYLEN, ap->ver==1?32:16);
    for(i=0;i<8;i++) out[EK_REPLAY+i]=ap->replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=ap->anonce[i];
    put_be16(out+EK_KDLEN, 0);
    put_be16(out+2, EK_KDATA-4);
    return EK_KDATA;
}

/* AP verifies msg2, derives PTK, grabs SNonce */
static int ap_rx_msg2(AP* ap, const u8* in, int len){
    u8 tmp[256], mic[20]; int i; u32 ki = get_be16(in+EK_KEYINFO); int ver = ki&7;
    if(in[EK_DESC] != DESC_TYPE(ap)) return 0;   /* strict AP: wrong descriptor type -> drop */
    for(i=0;i<32;i++) ap->snonce[i]=in[EK_NONCE+i];
    wpa_ptk(ap->pmk, ap->aa, ap->spa, ap->anonce, ap->snonce, ap->ptk, 64);
    memcpy(tmp, in, len); memset(tmp+EK_MIC,0,16);
    if(ver==1) hmac_md5(ap->ptk,16,tmp,len,mic); else hmac_sha1(ap->ptk,16,tmp,len,mic);
    return memcmp_(mic, in+EK_MIC, 16)==0;
}

/* AP builds msg3 (optionally carrying the GTK as a KDE for CCMP) */
static int ap_msg3(AP* ap, int carry_gtk, u8* out){
    int i, p, kd; u8 keydata[128]; int kdlen=0;
    memset(out,0,256);
    out[0]=(u8)ap->ver; out[1]=3; out[EK_DESC]=(u8)DESC_TYPE(ap);
    {
        u32 ki = (u32)ap->ver|KI_PAIRWISE|KI_MIC|KI_ACK|KI_INSTALL|KI_SECURE;
        if(carry_gtk) ki |= KI_ENCRYPTED;
        put_be16(out+EK_KEYINFO, ki);
    }
    put_be16(out+EK_KEYLEN, ap->ver==1?32:16);
    ap->replay[7]++;
    for(i=0;i<8;i++) out[EK_REPLAY+i]=ap->replay[i];
    for(i=0;i<32;i++) out[EK_NONCE+i]=ap->anonce[i];

    if(carry_gtk && ap->ver==2){
        /* WPA2: GTK KDE: dd len 00-0f-ac 01 <flags> <rsvd> <gtk...>, padded to 8n, AES-wrapped */
        keydata[0]=0xdd; keydata[1]=(u8)(6+ap->gtk_len);
        keydata[2]=0x00; keydata[3]=0x0f; keydata[4]=0xac; keydata[5]=0x01;
        keydata[6]=(u8)(ap->gtk_id&3); keydata[7]=0;
        for(i=0;i<ap->gtk_len;i++) keydata[8+i]=ap->gtk[i];
        kd = 8+ap->gtk_len;
        while((kd%8)!=0) keydata[kd++]=0xdd; /* pad */
        aes_wrap(ap->ptk+16, keydata, kd, out+EK_KDATA); /* KEK = ptk[16:32]; n8 is in bytes */
        kdlen = kd+8;
    } else if(carry_gtk && ap->ver==1){
        /* WPA/TKIP: raw GTK as key data, RC4-encrypted with KeyIV||KEK (drop 256).
         * Group key id travels in key-info bits 4-5. */
        u8 rk[32]; u32 ki2 = get_be16(out+EK_KEYINFO) | (u32)((ap->gtk_id&3)<<4);
        put_be16(out+EK_KEYINFO, ki2);
        for(i=0;i<16;i++) out[EK_IV+i]=(u8)(0x30+i);
        for(i=0;i<16;i++) rk[i]=out[EK_IV+i];
        for(i=0;i<16;i++) rk[16+i]=ap->ptk[16+i];
        rc4_crypt(rk,32, ap->gtk, out+EK_KDATA, ap->gtk_len, 256);
        kdlen = ap->gtk_len;
    }
    put_be16(out+EK_KDLEN, kdlen);
    p = EK_KDATA + kdlen;
    put_be16(out+2, p-4);
    ap_set_mic(ap, out, p);
    return p;
}

/* AP verifies msg4 MIC */
static int ap_rx_msg4(AP* ap, const u8* in, int len){
    u8 tmp[256], mic[20]; u32 ki = get_be16(in+EK_KEYINFO); int ver = ki&7;
    if(in[EK_DESC] != DESC_TYPE(ap)) return 0;   /* strict AP: wrong descriptor type -> drop */
    memcpy(tmp,in,len); memset(tmp+EK_MIC,0,16);
    if(ver==1) hmac_md5(ap->ptk,16,tmp,len,mic); else hmac_sha1(ap->ptk,16,tmp,len,mic);
    return memcmp_(mic,in+EK_MIC,16)==0;
}

/* AP builds a group-key-handshake msg1 (TKIP): RC4-encrypted raw GTK */
static int ap_group_msg1(AP* ap, u8* out){
    int i, p, kdlen; u8 rk[32];
    memset(out,0,256);
    out[0]=(u8)ap->ver; out[1]=3; out[EK_DESC]=(u8)DESC_TYPE(ap);
    /* no KI_PAIRWISE; key id in key-info bits 4-5 (supplicant reads (ki>>4)&3) */
    put_be16(out+EK_KEYINFO, (u32)ap->ver|KI_MIC|KI_ACK|KI_SECURE|KI_ENCRYPTED|(u32)((ap->gtk_id&3)<<4));
    put_be16(out+EK_KEYLEN, 0);
    ap->replay[7]++;
    for(i=0;i<8;i++) out[EK_REPLAY+i]=ap->replay[i];
    /* Key IV (used as RC4 IV) */
    for(i=0;i<16;i++) out[EK_IV+i]=(u8)(0x20+i);
    /* RC4-encrypt the raw GTK into key data: key = KeyIV || KEK, drop 256 */
    for(i=0;i<16;i++) rk[i]=out[EK_IV+i];
    for(i=0;i<16;i++) rk[16+i]=ap->ptk[16+i];
    rc4_crypt(rk,32, ap->gtk, out+EK_KDATA, ap->gtk_len, 256);
    kdlen = ap->gtk_len;
    put_be16(out+EK_KDLEN, kdlen);
    p = EK_KDATA + kdlen;
    put_be16(out+2, p-4);
    ap_set_mic(ap, out, p);
    return p;
}

/* AP verifies a group-key-handshake response MIC */
static int ap_rx_group_resp(AP* ap, const u8* in, int len){
    u8 tmp[256], mic[20]; u32 ki = get_be16(in+EK_KEYINFO); int ver = ki&7;
    if(in[EK_DESC] != DESC_TYPE(ap)) return 0;   /* strict AP: wrong descriptor type -> drop */
    memcpy(tmp,in,len); memset(tmp+EK_MIC,0,16);
    if(ver==1) hmac_md5(ap->ptk,16,tmp,len,mic); else hmac_sha1(ap->ptk,16,tmp,len,mic);
    return memcmp_(mic,in+EK_MIC,16)==0;
}

static void run(int ver, int group_handshake){
    AP ap; WPA_SUPP s; u8 f[256], r[256]; int rl, i;
    static const u8 pmk[32]={
        0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,0x10,
        0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f,0x20};
    static const u8 aa[6]={0x00,0x11,0x22,0x33,0x44,0x55};
    static const u8 spa[6]={0x66,0x77,0x88,0x99,0xaa,0xbb};
    u8 anonce[32], snonce[32], gtk[32];

    printf("== %s%s ==\n", ver==1?"WPA/TKIP (ver 1)":"WPA2/CCMP (ver 2)",
           group_handshake?", GTK via group handshake":", GTK in msg3");

    for(i=0;i<32;i++){ anonce[i]=(u8)(0xA0+i); snonce[i]=(u8)(0x50+i); }
    for(i=0;i<32;i++) gtk[i]=(u8)(0xC0+i);

    /* set up AP */
    memset(&ap,0,sizeof ap);
    memcpy(ap.pmk,pmk,32); memcpy(ap.aa,aa,6); memcpy(ap.spa,spa,6);
    memcpy(ap.anonce,anonce,32); ap.ver=ver;
    ap.gtk_len = ver==1?32:16; ap.gtk_id=1;
    memcpy(ap.gtk, gtk, ap.gtk_len);
    for(i=0;i<8;i++) ap.replay[i]=0; ap.replay[7]=1;

    /* set up supplicant (STA picks SNonce) */
    wpa_supp_init(&s, pmk, aa, spa, snonce);

    /* msg1 -> supplicant -> msg2 */
    ap_msg1(&ap, f);
    rl = wpa_supp_rx(&s, f, EK_KDATA, r);
    check("msg2 produced", rl>0 && s.state==2);
    check("supplicant detected key descriptor version", s.ver==ver);
    check("AP accepts msg2 (PTK/MIC match)", ap_rx_msg2(&ap, r, rl));
    check("PTK matches on both sides", memcmp(ap.ptk, s.ptk, 64)==0);

    /* msg3 (GTK in msg3 unless we're testing the group path) -> supplicant -> msg4 */
    {
        int carry = !group_handshake;
        int l3 = ap_msg3(&ap, carry, f);
        rl = wpa_supp_rx(&s, f, l3, r);
        check("msg4 produced", rl>0 && s.state==4);
        check("AP accepts msg4 (MIC verifies)", ap_rx_msg4(&ap, r, rl));
        if(carry) check("GTK extracted from msg3 matches AP GTK",
                        s.gtk_len==ap.gtk_len && memcmp(s.gtk,ap.gtk,ap.gtk_len)==0);
    }

    /* optional separate group-key handshake (TKIP) */
    if(group_handshake){
        int lg = ap_group_msg1(&ap, f);
        rl = wpa_supp_rx(&s, f, lg, r);
        check("group response produced", rl>0);
        check("AP accepts group response (MIC verifies)", ap_rx_group_resp(&ap, r, rl));
        check("GTK from group handshake matches AP GTK",
              s.gtk_len==ap.gtk_len && memcmp(s.gtk,ap.gtk,ap.gtk_len)==0);
        check("group key id correct", s.gtk_id==ap.gtk_id);
    }
    printf("\n");
}

int main(void){
    printf("WPA 4-way handshake end-to-end (supplicant vs reference AP)\n\n");
    run(2, 0);   /* WPA2/CCMP, GTK in msg3  -- the VM path, must not regress */
    run(1, 0);   /* WPA/TKIP, GTK in msg3 */
    run(1, 1);   /* WPA/TKIP, GTK via separate group handshake -- the new path */
    printf(fails? "RESULT: %d check(s) FAILED\n" : "RESULT: all checks passed\n", fails);
    return fails?1:0;
}
