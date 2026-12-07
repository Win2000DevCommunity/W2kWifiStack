void *__cdecl memset(void *d,int c,unsigned n){unsigned char*p=d;while(n--)*p++=(unsigned char)c;return d;}
void *__cdecl memcpy(void *d,const void*s,unsigned n){unsigned char*p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
