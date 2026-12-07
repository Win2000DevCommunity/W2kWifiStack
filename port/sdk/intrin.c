/* Minimal freestanding intrinsics for -nodefaultlib PE DLLs. The compiler may
 * lower struct copies / zeroing to these; provide safe C versions. */
void *memset(void *d, int c, unsigned n){ unsigned char *p=(unsigned char*)d; while(n--)*p++=(unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned n){ unsigned char *p=(unsigned char*)d; const unsigned char *q=(const unsigned char*)s; while(n--)*p++=*q++; return d; }
int memcmp(const void *a, const void *b, unsigned n){ const unsigned char *x=(const unsigned char*)a,*y=(const unsigned char*)b; while(n--){ if(*x!=*y) return (int)*x-(int)*y; x++; y++; } return 0; }
