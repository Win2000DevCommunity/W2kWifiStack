/* fileport.exe - guest-resident fast-iteration loader (v2, non-blocking).
 * Listens on COM2 for commands from the host so we can push a freshly built
 * wzx.dll / vanq.exe and drive vanq without rebooting or fighting the GUI.
 * Uses shared <DataDir> instead of hardcoded C:\van.
 */
#include "sdk/wlbase.h"
#include "sdk/wxpath.h"

APIimp VOID   WINAPI ExitProcess(UINT);
APIimp DWORD  WINAPI GetLastError(void);
APIimp BOOL   WINAPI ReadFile(HANDLE,PVOID,DWORD,LPDWORD,PVOID);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR,DWORD,DWORD,PVOID,DWORD,DWORD,HANDLE);
APIimp BOOL   WINAPI SetCommTimeouts(HANDLE,PVOID);
APIimp BOOL   WINAPI SetCommState(HANDLE,PVOID);
APIimp BOOL   WINAPI SetupComm(HANDLE,DWORD,DWORD);
APIimp VOID   WINAPI Sleep(DWORD);
APIimp DWORD  WINAPI WaitForSingleObject(HANDLE,DWORD);
APIimp BOOL   WINAPI CreateProcessW(LPCWSTR,LPWSTR,PVOID,PVOID,BOOL,DWORD,PVOID,LPCWSTR,PVOID,PVOID);
APIimp BOOL   WINAPI TerminateProcess(HANDLE,UINT);
APIimp DWORD  WINAPI GetFileSize(HANDLE,LPDWORD);

static HANDLE g_com1, g_com2, g_vanq;
static int sl(const char*s){int n=0;while(s[n])n++;return n;}
static void o(const char*s){DWORD w;WriteFile(g_com2,s,sl(s),&w,0);}
static void ox(DWORD v){char b[11];int i;b[0]='0';b[1]='x';for(i=9;i>=2;i--){b[i]="0123456789abcdef"[v&0xF];v>>=4;}b[10]=0;o(b);}

#pragma pack(push,1)
typedef struct { DWORD DCBlength; DWORD BaudRate; DWORD flags; WORD wReserved;
    WORD XonLim; WORD XoffLim; BYTE ByteSize; BYTE Parity; BYTE StopBits;
    char XonChar,XoffChar,ErrorChar,EofChar,EvtChar; WORD wReserved1; } DCB;
typedef struct { DWORD ReadIntervalTimeout, ReadTotalTimeoutMultiplier, ReadTotalTimeoutConstant,
    WriteTotalTimeoutMultiplier, WriteTotalTimeoutConstant; } COMMTIMEOUTS;
#pragma pack(pop)

static int readn(BYTE* buf, DWORD n){
    DWORD got=0, r, spins=0;
    while(got<n){
        r=0;
        if(!ReadFile(g_com2, buf+got, n-got, &r, 0)){ o("readerr "); ox(GetLastError()); o("\r\n"); return 0; }
        if(r){ got+=r; spins=0; } else { Sleep(5); if(++spins>200000){ o("rtimeout\r\n"); return 0; } }
    }
    return 1;
}
static DWORD rd_u32(void){ BYTE b[4]; if(!readn(b,4)) return 0; return b[0]|(b[1]<<8)|(b[2]<<16)|((DWORD)b[3]<<24); }

static void write_file_w(const WCHAR* fname, DWORD len){
    WCHAR path[MAX_PATH+40]; HANDLE h;
    static BYTE chunk[4096]; DWORD left=len,w;
    wf_make_data_path(path, MAX_PATH+40, fname);
    h=CreateFileW(path,0x40000000,0,0,2,0x80,0);
    while(left){ DWORD t=left>sizeof(chunk)?sizeof(chunk):left; if(!readn(chunk,t)) break; if(h!=(HANDLE)-1)WriteFile(h,chunk,t,&w,0); left-=t; }
    if(h!=(HANDLE)-1) CloseHandle(h);
    o("wrote "); o(fname[0]=='w'?"wzx.dll":"vanq.exe"); o(" "); ox(len); o("\r\n");
}
static void run_vanq(void){
    WCHAR exe[MAX_PATH+40], cmd[MAX_PATH+48], lp[MAX_PATH+40];
    BYTE pi[16],si[68]; int i;
    for(i=0;i<68;i++)si[i]=0; for(i=0;i<16;i++)pi[i]=0; *(DWORD*)si=68;
    wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
    { HANDLE h=CreateFileW(lp,0x40000000,3,0,2/*CREATE_ALWAYS*/,0,0); if(h!=(HANDLE)-1)CloseHandle(h); }
    wf_make_data_path(exe, MAX_PATH+40, L"vanq.exe");
    cmd[0]=L'"'; cmd[1]=0; wf_wcscat(cmd, MAX_PATH+48, exe); wf_wcscat(cmd, MAX_PATH+48, L"\"");
    if(g_vanq){ TerminateProcess(g_vanq,0); CloseHandle(g_vanq); g_vanq=0; }
    if(CreateProcessW(exe,cmd,0,0,0,0,0,0,si,pi)){ g_vanq=*(HANDLE*)pi; o("ran vanq\r\n"); }
    else { o("CreateProcess fail "); ox(GetLastError()); o("\r\n"); }
}
static void kill_vanq(void){
    if(g_vanq){ TerminateProcess(g_vanq,0); CloseHandle(g_vanq); g_vanq=0; o("killed vanq\r\n"); }
    else o("no vanq\r\n");
}
static DWORD fsize(HANDLE h){ DWORD hi=0; return GetFileSize(h,&hi); }
static void dump_log(void){
    WCHAR lp[MAX_PATH+40]; HANDLE h; static BYTE b[8192]; DWORD r,w; BYTE hdr[5];
    wf_make_data_path(lp, MAX_PATH+40, L"wzx.log");
    h=CreateFileW(lp,0x80000000,3,0,3,0,0);
    if(h==(HANDLE)-1){ hdr[0]='L'; hdr[1]=hdr[2]=hdr[3]=hdr[4]=0; WriteFile(g_com2,hdr,5,&w,0); return; }
    { DWORD n=fsize(h); hdr[0]='L'; hdr[1]=n&0xff; hdr[2]=(n>>8)&0xff; hdr[3]=(n>>16)&0xff; hdr[4]=(n>>24)&0xff; WriteFile(g_com2,hdr,5,&w,0); }
    while(ReadFile(h,b,sizeof(b),&r,0)&&r){ WriteFile(g_com2,b,r,&w,0); }
    CloseHandle(h);
}

void __stdcall start(void){
    DCB dcb; COMMTIMEOUTS to; BYTE cmd[1]; DWORD r; int i;
    g_com1=CreateFileA("COM1",0x40000000,3,0,3,0,0);
    o("\r\n===FILEPORT v2===\r\n");
    g_com2=CreateFileA("COM2",0xC0000000,0,0,3,0,0);
    if(g_com2==(HANDLE)-1){ o("COM2 FAIL "); ox(GetLastError()); o("\r\n"); ExitProcess(1); }
    SetupComm(g_com2,8192,8192);
    for(i=0;i<(int)sizeof(dcb);i++)((BYTE*)&dcb)[i]=0;
    dcb.DCBlength=sizeof(dcb); dcb.BaudRate=115200; dcb.flags=0x11; dcb.ByteSize=8;
    SetCommState(g_com2,&dcb);
    to.ReadIntervalTimeout=0xFFFFFFFF; to.ReadTotalTimeoutMultiplier=0; to.ReadTotalTimeoutConstant=0;
    to.WriteTotalTimeoutMultiplier=0; to.WriteTotalTimeoutConstant=0;
    SetCommTimeouts(g_com2,&to);
    o("ready\r\n");
    for(;;){
        r=0;
        if(!ReadFile(g_com2,cmd,1,&r,0)){ Sleep(50); continue; }
        if(!r){ Sleep(10); continue; }
        if(cmd[0]=='W'){ DWORD l=rd_u32(); write_file_w(L"wzx.dll",l); }
        else if(cmd[0]=='V'){ DWORD l=rd_u32(); write_file_w(L"vanq.exe",l); }
        else if(cmd[0]=='G'){ run_vanq(); }
        else if(cmd[0]=='K'){ kill_vanq(); }
        else if(cmd[0]=='D'){ dump_log(); }
        else if(cmd[0]=='Q'){ o("quit\r\n"); break; }
    }
    ExitProcess(0);
}
