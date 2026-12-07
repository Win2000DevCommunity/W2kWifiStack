/* uxx.dll - uxtheme shim: reports themes inactive so ported XP UI uses its
 * classic rendering path (W2K has no uxtheme / visual styles). */
#include "../sdk/wlbase.h"
typedef void* HTHEME; typedef void* HDC_; typedef void* HWND_;
HTHEME  WINAPI OpenThemeData(void* hwnd, LPCWSTR cls){ (void)hwnd;(void)cls; return NULL; }
HRESULT WINAPI CloseThemeData(HTHEME h){ (void)h; return S_OK; }
HRESULT WINAPI DrawThemeBackground(HTHEME a,void* b,int c,int d,const void* e,const void* f){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; return E_HANDLE; }
HRESULT WINAPI DrawThemeText(HTHEME a,void* b,int c,int d,LPCWSTR e,int f,DWORD g,DWORD h,const void* i){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; return E_HANDLE; }
HRESULT WINAPI GetThemeBackgroundContentRect(HTHEME a,void* b,int c,int d,const void* e,void* f){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; return E_HANDLE; }
HRESULT WINAPI GetThemePartSize(HTHEME a,void* b,int c,int d,void* e,int f,void* g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return E_HANDLE; }
HRESULT WINAPI GetThemeColor(HTHEME a,int b,int c,int d,DWORD* e){ (void)a;(void)b;(void)c;(void)d;(void)e; return E_HANDLE; }
BOOL    WINAPI IsThemeActive(void){ return FALSE; }
BOOL    WINAPI IsAppThemed(void){ return FALSE; }
BOOL WINAPI DllMain(HANDLE h,DWORD r,PVOID x){(void)h;(void)r;(void)x;return TRUE;}
