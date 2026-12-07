/* wpacrypt.h - freestanding WPA/WPA2 crypto for the 4-way handshake.
 * Usable in user mode (wzx) and the kernel (wlset.sys / vwifi.sys): no CRT,
 * no allocations, caller provides all buffers. Covers:
 *   SHA-1, HMAC-SHA1, PBKDF2 (PSK->PMK), PRF (PMK->PTK),
 *   AES-128 (enc/dec), AES Key Unwrap RFC3394 (GTK in EAPOL msg3).
 */
#ifndef WPACRYPT_H
#define WPACRYPT_H
typedef unsigned char  u8;
typedef unsigned int   u32;

static int memcmp_(const u8* a,const u8* b,int n){ int i; for(i=0;i<n;i++){ if(a[i]!=b[i]) return (int)a[i]-(int)b[i]; } return 0; }

/* ---------------- SHA-1 ---------------- */
typedef struct { u32 h[5], lenLo, lenHi; u8 buf[64]; u32 idx; } SHA1C;
static u32 rol_(u32 v,int c){ return (v<<c)|(v>>(32-c)); }
static void sha1_block(SHA1C* s,const u8* p){
    u32 w[80],a,b,c,d,e,i,f,k,t;
    for(i=0;i<16;i++) w[i]=(p[i*4]<<24)|(p[i*4+1]<<16)|(p[i*4+2]<<8)|p[i*4+3];
    for(i=16;i<80;i++) w[i]=rol_(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];
    for(i=0;i<80;i++){
        if(i<20){f=(b&c)|((~b)&d);k=0x5A827999u;}
        else if(i<40){f=b^c^d;k=0x6ED9EBA1u;}
        else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8F1BBCDCu;}
        else{f=b^c^d;k=0xCA62C1D6u;}
        t=rol_(a,5)+f+e+k+w[i]; e=d;d=c;c=rol_(b,30);b=a;a=t;
    }
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;
}
static void sha1_init(SHA1C* s){ s->h[0]=0x67452301u;s->h[1]=0xEFCDAB89u;s->h[2]=0x98BADCFEu;s->h[3]=0x10325476u;s->h[4]=0xC3D2E1F0u;s->lenLo=0;s->lenHi=0;s->idx=0; }
static void sha1_update(SHA1C* s,const u8* p,u32 n){
    u32 i; for(i=0;i<n;i++){ s->buf[s->idx++]=p[i]; if(++s->lenLo==0) s->lenHi++; if(s->idx==64){ sha1_block(s,s->buf); s->idx=0; } } }
static void sha1_final(SHA1C* s,u8* out){
    u8 pad=0x80,z=0; u8 lb[8]; u32 i;
    u32 bitsLo=s->lenLo<<3, bitsHi=(s->lenHi<<3)|(s->lenLo>>29);
    lb[0]=bitsHi>>24;lb[1]=bitsHi>>16;lb[2]=bitsHi>>8;lb[3]=bitsHi;
    lb[4]=bitsLo>>24;lb[5]=bitsLo>>16;lb[6]=bitsLo>>8;lb[7]=bitsLo;
    sha1_update(s,&pad,1); while(s->idx!=56) sha1_update(s,&z,1); sha1_update(s,lb,8);
    for(i=0;i<5;i++){ out[i*4]=s->h[i]>>24;out[i*4+1]=s->h[i]>>16;out[i*4+2]=s->h[i]>>8;out[i*4+3]=s->h[i]; }
}
static void sha1(const u8* p,u32 n,u8* out){ SHA1C s; sha1_init(&s); sha1_update(&s,p,n); sha1_final(&s,out); }

/* ---------------- HMAC-SHA1 ---------------- */
static void hmac_sha1(const u8* key,int kl,const u8* msg,int ml,u8* out){
    u8 k[64],ip[64],op[64],ih[20]; int i; SHA1C s;
    for(i=0;i<64;i++) k[i]=0;
    if(kl>64){ sha1(key,(u32)kl,k); } else { for(i=0;i<kl;i++) k[i]=key[i]; }
    for(i=0;i<64;i++){ ip[i]=k[i]^0x36; op[i]=k[i]^0x5c; }
    sha1_init(&s); sha1_update(&s,ip,64); sha1_update(&s,msg,(u32)ml); sha1_final(&s,ih);
    sha1_init(&s); sha1_update(&s,op,64); sha1_update(&s,ih,20); sha1_final(&s,out);
}
/* HMAC-SHA1 over two concatenated parts (avoids a copy for EAPOL MIC). */
static void hmac_sha1_2(const u8* key,int kl,const u8* m1,int l1,const u8* m2,int l2,u8* out){
    u8 k[64],ip[64],op[64],ih[20]; int i; SHA1C s;
    for(i=0;i<64;i++) k[i]=0;
    if(kl>64){ sha1(key,(u32)kl,k); } else { for(i=0;i<kl;i++) k[i]=key[i]; }
    for(i=0;i<64;i++){ ip[i]=k[i]^0x36; op[i]=k[i]^0x5c; }
    sha1_init(&s); sha1_update(&s,ip,64); sha1_update(&s,m1,(u32)l1); if(l2)sha1_update(&s,m2,(u32)l2); sha1_final(&s,ih);
    sha1_init(&s); sha1_update(&s,op,64); sha1_update(&s,ih,20); sha1_final(&s,out);
}

/* ---------------- PBKDF2-HMAC-SHA1 (PSK -> PMK) ---------------- */
static void pbkdf2_sha1(const u8* pw,int pl,const u8* salt,int sl,int iter,u8* out,int dkLen){
    u8 sb[128],U[20],T[20]; int i,j,blk=1,done=0;
    while(done<dkLen){
        for(i=0;i<sl;i++) sb[i]=salt[i];
        sb[sl]=blk>>24;sb[sl+1]=blk>>16;sb[sl+2]=blk>>8;sb[sl+3]=blk;
        hmac_sha1(pw,pl,sb,sl+4,U);
        for(i=0;i<20;i++) T[i]=U[i];
        for(j=1;j<iter;j++){ hmac_sha1(pw,pl,U,20,U); for(i=0;i<20;i++) T[i]^=U[i]; }
        for(i=0;i<20 && done<dkLen;i++) out[done++]=T[i];
        blk++;
    }
}

/* ---------------- PRF (PMK -> PTK), IEEE 802.11i ---------------- */
/* PRF-n: for i=0.. : HMAC-SHA1(key, label || 0x00 || data || i). */
static void wpa_prf(const u8* key,int kl,const char* label,const u8* data,int dl,u8* out,int outlen){
    u8 buf[256],hh[20]; int li=0,pos=0,i,ctr=0;
    while(label[li]) li++;
    while(pos<outlen){
        int bl=0,k;
        for(k=0;k<li;k++) buf[bl++]=(u8)label[k];
        buf[bl++]=0x00;
        for(k=0;k<dl;k++) buf[bl++]=data[k];
        buf[bl++]=(u8)ctr;
        hmac_sha1(key,kl,buf,bl,hh);
        for(k=0;k<20 && pos<outlen;k++) out[pos++]=hh[k];
        ctr++;
    }
}
/* Derive the PTK from PMK + the two MACs + the two nonces (sorted). */
static void wpa_ptk(const u8* pmk,const u8* aa,const u8* spa,const u8* anonce,const u8* snonce,u8* ptk,int ptklen){
    u8 data[76]; int i,p=0;
    const u8 *mlo,*mhi,*nlo,*nhi;
    mlo=(memcmp_(aa,spa,6)<0)?aa:spa; mhi=(mlo==aa)?spa:aa;
    nlo=(memcmp_(anonce,snonce,32)<0)?anonce:snonce; nhi=(nlo==anonce)?snonce:anonce;
    for(i=0;i<6;i++) data[p++]=mlo[i];
    for(i=0;i<6;i++) data[p++]=mhi[i];
    for(i=0;i<32;i++) data[p++]=nlo[i];
    for(i=0;i<32;i++) data[p++]=nhi[i];
    wpa_prf(pmk,32,"Pairwise key expansion",data,p,ptk,ptklen);
}

/* ---------------- AES-128 ---------------- */
static const u8 AES_SBOX[256]={
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
static u8 AES_ISBOX[256];
static int g_aes_inited=0;
static u8 xtime_(u8 x){ return (u8)((x<<1)^((x>>7)*0x1b)); }
static u8 gmul_(u8 a,u8 b){ u8 p=0,i; for(i=0;i<8;i++){ if(b&1)p^=a; { u8 hi=a&0x80; a<<=1; if(hi)a^=0x1b; } b>>=1; } return p; }
static void aes_init_(void){ int i; for(i=0;i<256;i++) AES_ISBOX[AES_SBOX[i]]=(u8)i; g_aes_inited=1; }
typedef struct { u8 rk[176]; } AES128;
static void aes128_setkey(AES128* a,const u8* key){
    int i; u8 t[4],rcon=1; if(!g_aes_inited) aes_init_();
    for(i=0;i<16;i++) a->rk[i]=key[i];
    for(i=16;i<176;i+=4){
        t[0]=a->rk[i-4];t[1]=a->rk[i-3];t[2]=a->rk[i-2];t[3]=a->rk[i-1];
        if(i%16==0){ u8 tmp=t[0]; t[0]=AES_SBOX[t[1]]^rcon; t[1]=AES_SBOX[t[2]]; t[2]=AES_SBOX[t[3]]; t[3]=AES_SBOX[tmp]; rcon=xtime_(rcon); }
        a->rk[i]=a->rk[i-16]^t[0]; a->rk[i+1]=a->rk[i-15]^t[1]; a->rk[i+2]=a->rk[i-14]^t[2]; a->rk[i+3]=a->rk[i-13]^t[3];
    }
}
static void aes128_encrypt(const AES128* a,const u8* in,u8* out){
    u8 s[16]; int i,r,c;
    for(i=0;i<16;i++) s[i]=in[i]^a->rk[i];
    for(r=1;r<10;r++){
        u8 t[16];
        for(i=0;i<16;i++) t[i]=AES_SBOX[s[i]];
        { u8 tm; tm=t[1];t[1]=t[5];t[5]=t[9];t[9]=t[13];t[13]=tm;
          tm=t[2];t[2]=t[10];t[10]=tm; tm=t[6];t[6]=t[14];t[14]=tm;
          tm=t[15];t[15]=t[11];t[11]=t[7];t[7]=t[3];t[3]=tm; }
        for(c=0;c<4;c++){ u8*col=t+c*4; u8 a0=col[0],a1=col[1],a2=col[2],a3=col[3];
            s[c*4+0]=xtime_(a0)^(xtime_(a1)^a1)^a2^a3;
            s[c*4+1]=a0^xtime_(a1)^(xtime_(a2)^a2)^a3;
            s[c*4+2]=a0^a1^xtime_(a2)^(xtime_(a3)^a3);
            s[c*4+3]=(xtime_(a0)^a0)^a1^a2^xtime_(a3); }
        for(i=0;i<16;i++) s[i]^=a->rk[r*16+i];
    }
    { u8 t[16]; for(i=0;i<16;i++) t[i]=AES_SBOX[s[i]];
      { u8 tm; tm=t[1];t[1]=t[5];t[5]=t[9];t[9]=t[13];t[13]=tm;
        tm=t[2];t[2]=t[10];t[10]=tm; tm=t[6];t[6]=t[14];t[14]=tm;
        tm=t[15];t[15]=t[11];t[11]=t[7];t[7]=t[3];t[3]=tm; }
      for(i=0;i<16;i++) out[i]=t[i]^a->rk[160+i]; }
}
static void aes128_decrypt(const AES128* a,const u8* in,u8* out){
    u8 s[16]; int i,r,c;
    for(i=0;i<16;i++) s[i]=in[i]^a->rk[160+i];
    for(r=9;r>=1;r--){
        u8 t[16];
        /* inv shift rows */
        for(i=0;i<16;i++) t[i]=s[i];
        { u8 tm; tm=t[13];t[13]=t[9];t[9]=t[5];t[5]=t[1];t[1]=tm;
          tm=t[2];t[2]=t[10];t[10]=tm; tm=t[6];t[6]=t[14];t[14]=tm;
          tm=t[3];t[3]=t[7];t[7]=t[11];t[11]=t[15];t[15]=tm; }
        for(i=0;i<16;i++) s[i]=AES_ISBOX[t[i]];       /* inv sub */
        for(i=0;i<16;i++) s[i]^=a->rk[r*16+i];        /* add round key */
        for(c=0;c<4;c++){ u8*col=s+c*4; u8 a0=col[0],a1=col[1],a2=col[2],a3=col[3];  /* inv mix */
            col[0]=gmul_(a0,14)^gmul_(a1,11)^gmul_(a2,13)^gmul_(a3,9);
            col[1]=gmul_(a0,9)^gmul_(a1,14)^gmul_(a2,11)^gmul_(a3,13);
            col[2]=gmul_(a0,13)^gmul_(a1,9)^gmul_(a2,14)^gmul_(a3,11);
            col[3]=gmul_(a0,11)^gmul_(a1,13)^gmul_(a2,9)^gmul_(a3,14); }
    }
    { u8 t[16]; for(i=0;i<16;i++) t[i]=s[i];
      { u8 tm; tm=t[13];t[13]=t[9];t[9]=t[5];t[5]=t[1];t[1]=tm;
        tm=t[2];t[2]=t[10];t[10]=tm; tm=t[6];t[6]=t[14];t[14]=tm;
        tm=t[3];t[3]=t[7];t[7]=t[11];t[11]=t[15];t[15]=tm; }
      for(i=0;i<16;i++) out[i]=AES_ISBOX[t[i]]^a->rk[i]; }
}

/* ---------------- AES Key Wrap (RFC 3394) - for the reference AP / tests ---- */
static void aes_wrap(const u8* kek,const u8* plain,int n8,u8* cipher){
    AES128 a; u8 A[8],B[16],R[512]; int n=n8/8,i,j,k;
    aes128_setkey(&a,kek);
    for(i=0;i<8;i++) A[i]=0xA6;
    for(i=0;i<n8;i++) R[i]=plain[i];
    for(j=0;j<6;j++){
        for(i=1;i<=n;i++){
            u32 t=(u32)(n*j+i);
            for(k=0;k<8;k++) B[k]=A[k];
            for(k=0;k<8;k++) B[8+k]=R[(i-1)*8+k];
            aes128_encrypt(&a,B,B);
            for(k=0;k<8;k++) A[k]=B[k];
            A[7]^=(u8)t; A[6]^=(u8)(t>>8); A[5]^=(u8)(t>>16); A[4]^=(u8)(t>>24);
            for(k=0;k<8;k++) R[(i-1)*8+k]=B[8+k];
        }
    }
    for(i=0;i<8;i++) cipher[i]=A[i];
    for(i=0;i<n8;i++) cipher[8+i]=R[i];
}

/* ---------------- AES Key Unwrap (RFC 3394) ---------------- */
/* Unwrap n*8 bytes of key data (cipher is (n+1)*8). Returns 1 if IV ok. */
static int aes_unwrap(const u8* kek,const u8* cipher,int n8,u8* plain){
    AES128 a; u8 A[8],B[16],R[512]; int n=n8/8,i,j,k;
    aes128_setkey(&a,kek);
    for(i=0;i<8;i++) A[i]=cipher[i];
    for(i=0;i<n8;i++) R[i]=cipher[8+i];
    for(j=5;j>=0;j--){
        for(i=n;i>=1;i--){
            u32 t=(u32)(n*j+i);
            for(k=0;k<8;k++) B[k]=A[k]; B[7]^=(u8)t; B[6]^=(u8)(t>>8); B[5]^=(u8)(t>>16); B[4]^=(u8)(t>>24);
            for(k=0;k<8;k++) B[8+k]=R[(i-1)*8+k];
            aes128_decrypt(&a,B,B);
            for(k=0;k<8;k++) A[k]=B[k];
            for(k=0;k<8;k++) R[(i-1)*8+k]=B[8+k];
        }
    }
    for(i=0;i<n8;i++) plain[i]=R[i];
    for(i=0;i<8;i++) if(A[i]!=0xA6) return 0;   /* default IV check */
    return 1;
}

/* ================= MD5 + HMAC-MD5 (WPA/TKIP EAPOL-Key MIC, key desc version 1) ========= */
typedef struct { u32 a,b,c,d, lenLo,lenHi; u8 buf[64]; u32 idx; } MD5C;
static u32 md5_rol(u32 v,int c){ return (v<<c)|(v>>(32-c)); }
static void md5_block(MD5C* s,const u8* p){
    static const u8 SS[64]={7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5,9,14,20,5,9,14,20,5,9,14,20,5,9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21};
    static const u32 KK[64]={
        0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
        0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
        0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
        0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
        0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
        0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
        0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
        0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u};
    u32 M[16],A=s->a,B=s->b,C=s->c,D=s->d,F,tmp; int i,g;
    for(i=0;i<16;i++) M[i]=p[i*4]|(p[i*4+1]<<8)|(p[i*4+2]<<16)|((u32)p[i*4+3]<<24);
    for(i=0;i<64;i++){
        if(i<16){ F=(B&C)|(~B&D); g=i; }
        else if(i<32){ F=(D&B)|(~D&C); g=(5*i+1)&15; }
        else if(i<48){ F=B^C^D; g=(3*i+5)&15; }
        else { F=C^(B|~D); g=(7*i)&15; }
        tmp=D; D=C; C=B;
        B=B+md5_rol(A+F+KK[i]+M[g], SS[i]);
        A=tmp;
    }
    s->a+=A; s->b+=B; s->c+=C; s->d+=D;
}
static void md5_init(MD5C* s){ s->a=0x67452301u;s->b=0xefcdab89u;s->c=0x98badcfeu;s->d=0x10325476u;s->lenLo=0;s->lenHi=0;s->idx=0; }
static void md5_update(MD5C* s,const u8* p,u32 n){
    u32 i; for(i=0;i<n;i++){ s->buf[s->idx++]=p[i]; if(++s->lenLo==0) s->lenHi++; if(s->idx==64){ md5_block(s,s->buf); s->idx=0; } } }
static void md5_final(MD5C* s,u8* out){
    u8 pad=0x80,z=0,lb[8]; u32 blo=s->lenLo<<3, bhi=(s->lenHi<<3)|(s->lenLo>>29);
    lb[0]=(u8)blo; lb[1]=(u8)(blo>>8); lb[2]=(u8)(blo>>16); lb[3]=(u8)(blo>>24);
    lb[4]=(u8)bhi; lb[5]=(u8)(bhi>>8); lb[6]=(u8)(bhi>>16); lb[7]=(u8)(bhi>>24);  /* LE bit length */
    md5_update(s,&pad,1); while(s->idx!=56) md5_update(s,&z,1); md5_update(s,lb,8);
    out[0]=(u8)s->a;out[1]=(u8)(s->a>>8);out[2]=(u8)(s->a>>16);out[3]=(u8)(s->a>>24);
    out[4]=(u8)s->b;out[5]=(u8)(s->b>>8);out[6]=(u8)(s->b>>16);out[7]=(u8)(s->b>>24);
    out[8]=(u8)s->c;out[9]=(u8)(s->c>>8);out[10]=(u8)(s->c>>16);out[11]=(u8)(s->c>>24);
    out[12]=(u8)s->d;out[13]=(u8)(s->d>>8);out[14]=(u8)(s->d>>16);out[15]=(u8)(s->d>>24);
}
static void md5(const u8* p,u32 n,u8* out){ MD5C s; md5_init(&s); md5_update(&s,p,n); md5_final(&s,out); }
static void hmac_md5(const u8* key,int kl,const u8* msg,int ml,u8* out){
    u8 k[64],ip[64],op[64],ih[16]; int i; MD5C s;
    for(i=0;i<64;i++) k[i]=0;
    if(kl>64){ md5(key,(u32)kl,k); } else { for(i=0;i<kl;i++) k[i]=key[i]; }
    for(i=0;i<64;i++){ ip[i]=k[i]^0x36; op[i]=k[i]^0x5c; }
    md5_init(&s); md5_update(&s,ip,64); md5_update(&s,msg,(u32)ml); md5_final(&s,ih);
    md5_init(&s); md5_update(&s,op,64); md5_update(&s,ih,16); md5_final(&s,out);
}

/* ================= RC4 (WPA/TKIP EAPOL-Key key-data encryption) ================= */
static void rc4_crypt(const u8* key,int klen,const u8* in,u8* out,int len,int drop){
    u8 S[256]; int i,j,k; u8 t;
    for(i=0;i<256;i++) S[i]=(u8)i;
    for(i=0,j=0;i<256;i++){ j=(j+S[i]+key[i%klen])&0xff; t=S[i];S[i]=S[j];S[j]=t; }
    i=0; j=0;
    for(k=0;k<drop;k++){ i=(i+1)&0xff; j=(j+S[i])&0xff; t=S[i];S[i]=S[j];S[j]=t; }
    for(k=0;k<len;k++){ i=(i+1)&0xff; j=(j+S[i])&0xff; t=S[i];S[i]=S[j];S[j]=t; out[k]=in[k]^S[(S[i]+S[j])&0xff]; }
}

#endif
