/* k32x.dll - kernel32 shim for ported XP binaries: forwards all used kernel32
 * calls to the real KERNEL32 (via .def forwarders); implements GetProcessId,
 * which W2K kernel32 lacks. */
#include "../sdk/wlbase.h"
#define ProcessBasicInformation 0
typedef struct { NTSTATUS ExitStatus; PVOID Peb; DWORD Aff; LONG Prio; DWORD Pid; DWORD ParentPid; } PBI;
DWORD WINAPI GetProcessId(HANDLE Process){
    PBI pbi; NTSTATUS st; ULONG len=0; int i; for(i=0;i<(int)sizeof(pbi);i++)((BYTE*)&pbi)[i]=0;
    if(!Process){ SetLastError(ERROR_INVALID_HANDLE); return 0; }
    st=NtQueryInformationProcess(Process,ProcessBasicInformation,&pbi,sizeof(pbi),&len);
    if(st){ SetLastError(RtlNtStatusToDosError(st)); return 0; }
    return pbi.Pid;
}
BOOL WINAPI DllMain(HANDLE h,DWORD r,PVOID x){(void)h;(void)r;(void)x;return TRUE;}
