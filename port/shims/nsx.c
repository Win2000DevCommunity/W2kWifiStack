/* nsx.dll - netshell shim: the 5 connection-status/support entry points wzcdlg
 * imports. Correct stdcall arity; benign returns (status unknown / no-op dialog)
 * so wzcdlg loads and its wireless paths degrade gracefully without netshell. */
#include "../sdk/wlbase.h"
/* HrGetNetConExtendedStatusFromGuid(LPWSTR guid, int* pStatus, ...)=3 args */
HRESULT WINAPI HrGetNetConExtendedStatusFromGuid(void* a,void* b,void* c){ (void)a;(void)b;(void)c; return E_FAIL; }
/* HrIsIpStateCheckingEnabled(BOOL*)=1 arg */
HRESULT WINAPI HrIsIpStateCheckingEnabled(void* a){ if(a) *(int*)a=0; return S_OK; }
/* HrGetStatusStringFromNetConExtendedStatus(int status, LPWSTR buf, int cch)=3 */
HRESULT WINAPI HrGetStatusStringFromNetConExtendedStatus(int a,void* b,int c){ (void)a;(void)c; if(b) ((WCHAR*)b)[0]=0; return S_OK; }
/* RaiseSupportDialog(...)=4 args -> no-op */
HRESULT WINAPI RaiseSupportDialog(void* a,void* b,void* c,void* d){ (void)a;(void)b;(void)c;(void)d; return S_OK; }
/* NormalizeExtendedStatus(int status, int* out)=2 args */
HRESULT WINAPI NormalizeExtendedStatus(int a,void* b){ if(b) *(int*)b=a; return S_OK; }
BOOL WINAPI DllMain(HANDLE h,DWORD r,PVOID x){(void)h;(void)r;(void)x;return TRUE;}
