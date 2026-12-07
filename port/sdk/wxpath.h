/* wxpath.h - Freestanding Win32 path, data-directory, and UTF-8/UTF-16 helpers
 * for Windows 2000 SP4+. Zero CRT dependencies; safe for headless services
 * (kernel32 + dynamic advapi32 lookup) as well as GUI binaries.
 */
#ifndef WXPATH_H
#define WXPATH_H

#include "wlbase.h"

APIimp BOOL   WINAPI CreateDirectoryW(LPCWSTR, PVOID);
APIimp DWORD  WINAPI GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD);
APIimp DWORD  WINAPI GetModuleFileNameW(HMODULE, LPWSTR, DWORD);
APIimp HANDLE WINAPI CreateFileW(LPCWSTR, DWORD, DWORD, PVOID, DWORD, DWORD, HANDLE);
APIimp BOOL   WINAPI DeleteFileW(LPCWSTR);

#ifndef CSIDL_DESKTOPDIRECTORY
#define CSIDL_DESKTOPDIRECTORY 0x0010
#endif
#ifndef CSIDL_COMMON_APPDATA
#define CSIDL_COMMON_APPDATA   0x0023
#endif
#ifndef CSIDL_PROGRAM_FILES
#define CSIDL_PROGRAM_FILES    0x0026
#endif
#ifndef CSIDL_COMMON_DOCUMENTS
#define CSIDL_COMMON_DOCUMENTS 0x002E
#endif

static int wf_wcslen(const WCHAR* s){
    int n = 0;
    if(!s) return 0;
    while(s[n]) n++;
    return n;
}

static void wf_wcscpy(WCHAR* d, DWORD cap, const WCHAR* s){
    DWORD i = 0;
    if(!d || cap == 0) return;
    if(s){
        while(s[i] && i + 1 < cap){ d[i] = s[i]; i++; }
    }
    d[i] = 0;
}

static void wf_wcscat(WCHAR* d, DWORD cap, const WCHAR* s){
    DWORD i, j = 0;
    if(!d || !s || cap == 0) return;
    i = (DWORD)wf_wcslen(d);
    while(s[j] && i + 1 < cap){ d[i++] = s[j++]; }
    d[i] = 0;
}

static void wf_strip_trailing_slash(WCHAR* p){
    int n = wf_wcslen(p);
    while(n > 3 && p[n - 1] == L'\\'){ p[--n] = 0; }
}

static void wf_ensure_dir(const WCHAR* path){
    WCHAR tmp[MAX_PATH + 40];
    int i, len;
    if(!path || !path[0]) return;
    wf_wcscpy(tmp, (DWORD)(sizeof(tmp) / sizeof(tmp[0])), path);
    wf_strip_trailing_slash(tmp);
    len = wf_wcslen(tmp);
    for(i = 0; i < len; i++){
        if(tmp[i] == L'\\'){
            /* keep root "X:\" intact */
            if(i == 2 && tmp[1] == L':') continue;
            if(i > 0){
                tmp[i] = 0;
                CreateDirectoryW(tmp, 0);
                tmp[i] = L'\\';
            }
        }
    }
    CreateDirectoryW(tmp, 0);
}

static DWORD wf_expand_env_w(const WCHAR* src, WCHAR* dst, DWORD cap){
    typedef DWORD (WINAPI *pExpW)(LPCWSTR, LPWSTR, DWORD);
    static pExpW fn = 0;
    static int probed = 0;
    if(!probed){
        HMODULE hk = GetModuleHandleW(L"KERNEL32.DLL");
        if(!hk) hk = LoadLibraryW(L"KERNEL32.DLL");
        if(hk) fn = (pExpW)GetProcAddress(hk, "ExpandEnvironmentStringsW");
        probed = 1;
    }
    if(fn) return fn(src, dst, cap);
    wf_wcscpy(dst, cap, src);
    return (DWORD)wf_wcslen(dst) + 1;
}

static int wf_reg_read_sz(HKEY root, const WCHAR* subkey, const WCHAR* valname, WCHAR* out, DWORD cap){
    typedef LONG (WINAPI *pRO)(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
    typedef LONG (WINAPI *pRQ)(HKEY, LPCWSTR, LPDWORD, LPDWORD, PBYTE, LPDWORD);
    typedef LONG (WINAPI *pRC)(HKEY);
    static pRO pOpen = 0; static pRQ pQuery = 0; static pRC pClose = 0;
    static int init = 0;
    HKEY hk = 0;
    WCHAR raw[MAX_PATH + 80];
    DWORD ty = 0, cb = sizeof(raw);

    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!init){
        HMODULE ha = GetModuleHandleW(L"ADVAPI32.DLL");
        if(!ha) ha = LoadLibraryW(L"ADVAPI32.DLL");
        if(ha){
            pOpen  = (pRO)GetProcAddress(ha, "RegOpenKeyExW");
            pQuery = (pRQ)GetProcAddress(ha, "RegQueryValueExW");
            pClose = (pRC)GetProcAddress(ha, "RegCloseKey");
        }
        init = 1;
    }
    if(!pOpen || !pQuery || !pClose) return 0;
    if(pOpen(root, subkey, 0, KEY_READ, &hk) != 0) return 0;
    if(pQuery(hk, valname, 0, &ty, (PBYTE)raw, &cb) == 0 && (ty == 1 || ty == 2) && cb >= 2){
        DWORD chars = cb / 2;
        if(chars >= (DWORD)(sizeof(raw) / sizeof(raw[0]))) chars = (sizeof(raw) / sizeof(raw[0])) - 1;
        raw[chars] = 0;
        pClose(hk);
        if(ty == 2){
            wf_expand_env_w(raw, out, cap);
        } else {
            wf_wcscpy(out, cap, raw);
        }
        return out[0] != 0;
    }
    pClose(hk);
    return 0;
}

static int wf_shell_folder_w(int csidl, WCHAR* out, DWORD cap, int loadShell);
static void wf_get_module_dir(HMODULE hMod, WCHAR* out, DWORD cap);

static int wf_get_windows_dir(WCHAR* out, DWORD cap){
    typedef UINT (WINAPI *pGetWinW)(LPWSTR, UINT);
    static pGetWinW fn = 0;
    static pGetWinW fnSys = 0;
    static int probed = 0;
    UINT n = 0;
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!probed){
        HMODULE hk = GetModuleHandleW(L"KERNEL32.DLL");
        if(!hk) hk = LoadLibraryW(L"KERNEL32.DLL");
        if(hk){
            fn = (pGetWinW)GetProcAddress(hk, "GetWindowsDirectoryW");
            fnSys = (pGetWinW)GetProcAddress(hk, "GetSystemWindowsDirectoryW");
        }
        probed = 1;
    }
    if(fn) n = fn(out, (UINT)cap);
    if((!n || n >= cap) && fnSys) n = fnSys(out, (UINT)cap);
    if(!n || n >= cap) n = (UINT)GetEnvironmentVariableW(L"SystemRoot", out, cap);
    if(!n || n >= cap) n = (UINT)GetEnvironmentVariableW(L"WINDIR", out, cap);
    if(!n || n >= cap){ out[0] = 0; return 0; }
    wf_strip_trailing_slash(out);
    return out[0] != 0;
}

static int wf_get_system_dir(WCHAR* out, DWORD cap){
    typedef UINT (WINAPI *pGetSysW)(LPWSTR, UINT);
    static pGetSysW fn = 0;
    static int probed = 0;
    UINT n = 0;
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!probed){
        HMODULE hk = GetModuleHandleW(L"KERNEL32.DLL");
        if(!hk) hk = LoadLibraryW(L"KERNEL32.DLL");
        if(hk) fn = (pGetSysW)GetProcAddress(hk, "GetSystemDirectoryW");
        probed = 1;
    }
    if(fn) n = fn(out, (UINT)cap);
    if(!n || n >= cap){
        if(!wf_get_windows_dir(out, cap)) return 0;
        wf_wcscat(out, cap, L"\\system32");
    }
    wf_strip_trailing_slash(out);
    return out[0] != 0;
}

static int wf_get_system_drive(WCHAR* out, DWORD cap){
    WCHAR win[MAX_PATH];
    DWORD n;
    if(!out || cap < 3) return 0;
    out[0] = 0;
    n = GetEnvironmentVariableW(L"SystemDrive", out, cap);
    if(n >= 2 && n < cap && out[1] == L':'){
        out[2] = 0;
        return 1;
    }
    if(wf_get_windows_dir(win, MAX_PATH) && win[0] && win[1] == L':'){
        out[0] = win[0]; out[1] = L':'; out[2] = 0;
        return 1;
    }
    n = GetModuleFileNameW(0, win, MAX_PATH);
    if(n >= 2 && win[1] == L':'){
        out[0] = win[0]; out[1] = L':'; out[2] = 0;
        return 1;
    }
    return 0;
}

static int wf_get_program_files(WCHAR* out, DWORD cap){
    DWORD n;
    if(!out || cap == 0) return 0;
    out[0] = 0;
    n = GetEnvironmentVariableW(L"ProgramFiles", out, cap);
    if(n > 0 && n < cap){
        wf_strip_trailing_slash(out);
        return 1;
    }
    if(wf_reg_read_sz(HKEY_LOCAL_MACHINE,
            L"Software\\Microsoft\\Windows\\CurrentVersion",
            L"ProgramFilesDir", out, cap)){
        wf_strip_trailing_slash(out);
        return 1;
    }
    if(wf_shell_folder_w(CSIDL_PROGRAM_FILES, out, cap, 1)){
        wf_strip_trailing_slash(out);
        return 1;
    }
    return 0;
}

static int wf_shell_folder_w(int csidl, WCHAR* out, DWORD cap, int loadShell){
    typedef BOOL (WINAPI *pSHGetSpecW)(HWND, LPWSTR, int, BOOL);
    HMODULE hs;
    pSHGetSpecW fn;
    WCHAR buf[MAX_PATH + 16];
    if(!out || cap == 0) return 0;
    out[0] = 0;
    hs = GetModuleHandleW(L"SHELL32.DLL");
    if(!hs && loadShell) hs = LoadLibraryW(L"SHELL32.DLL");
    if(!hs) return 0;
    fn = (pSHGetSpecW)GetProcAddress(hs, "SHGetSpecialFolderPathW");
    if(!fn) return 0;
    buf[0] = 0;
    if(fn(0, buf, csidl, TRUE) && buf[0]){
        wf_wcscpy(out, cap, buf);
        wf_strip_trailing_slash(out);
        return 1;
    }
    return 0;
}

/* Shared machine-wide directory replacing hardcoded C:\van.
 * Priority:
 *   1. HKLM\Software\WiFiWizard -> DataDir (written by installer)
 *   2. HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\WiFiWizard -> DataDir
 *   3. %ALLUSERSPROFILE%\WiFi Wizard  (deterministic in both LocalSystem service & user session)
 *   4. <SystemDrive>\WiFiWizard
 */
static void wf_get_data_dir(WCHAR* out, DWORD cap){
    WCHAR tmp[MAX_PATH];
    DWORD n;
    if(!out || cap == 0) return;
    out[0] = 0;
    if(wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"Software\\WiFiWizard", L"DataDir", out, cap) ||
       wf_reg_read_sz(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\WiFiWizard", L"DataDir", out, cap)){
        wf_strip_trailing_slash(out);
        wf_ensure_dir(out);
        return;
    }
    n = GetEnvironmentVariableW(L"ALLUSERSPROFILE", tmp, MAX_PATH);
    if(n > 0 && n < MAX_PATH - 16){
        wf_wcscpy(out, cap, tmp);
        wf_strip_trailing_slash(out);
        wf_wcscat(out, cap, L"\\WiFi Wizard");
        wf_ensure_dir(out);
        return;
    }
    if(wf_get_system_drive(out, cap)){
        wf_wcscat(out, cap, L"\\WiFiWizard");
        wf_ensure_dir(out);
        return;
    }
    wf_get_module_dir(0, out, cap);
    wf_wcscat(out, cap, L"\\data");
    wf_ensure_dir(out);
}

static void wf_make_data_path(WCHAR* out, DWORD cap, const WCHAR* file){
    wf_get_data_dir(out, cap);
    wf_wcscat(out, cap, L"\\");
    wf_wcscat(out, cap, file);
}

static void wf_get_module_dir(HMODULE hMod, WCHAR* out, DWORD cap){
    DWORD n;
    int i, slash = -1;
    if(!out || cap == 0) return;
    out[0] = 0;
    n = GetModuleFileNameW(hMod, out, cap);
    if(n == 0 || n >= cap){ out[0] = 0; return; }
    for(i = 0; i < (int)n; i++) if(out[i] == L'\\') slash = i;
    if(slash >= 0) out[slash] = 0;
    else out[0] = 0;
}

static void wf_get_writable_log_dir(WCHAR* out, DWORD cap, int loadShell){
    WCHAR tmp[MAX_PATH];
    DWORD n;
    if(wf_shell_folder_w(CSIDL_DESKTOPDIRECTORY, out, cap, loadShell)) return;
    n = GetEnvironmentVariableW(L"USERPROFILE", tmp, MAX_PATH);
    if(n > 0 && n < MAX_PATH){
        wf_wcscpy(out, cap, tmp);
        wf_strip_trailing_slash(out);
        return;
    }
    n = GetEnvironmentVariableW(L"TEMP", tmp, MAX_PATH);
    if(n > 0 && n < MAX_PATH){
        wf_wcscpy(out, cap, tmp);
        wf_strip_trailing_slash(out);
        return;
    }
    wf_get_data_dir(out, cap);
}

static void wf_get_temp_file_path(WCHAR* out, DWORD cap, const WCHAR* file){
    WCHAR tmp[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"TEMP", tmp, MAX_PATH);
    if(n > 0 && n < MAX_PATH){
        wf_wcscpy(out, cap, tmp);
        wf_strip_trailing_slash(out);
        wf_wcscat(out, cap, L"\\");
        wf_wcscat(out, cap, file);
        return;
    }
    wf_get_system_drive(out, cap);
    wf_wcscat(out, cap, L"\\");
    wf_wcscat(out, cap, file);
}

/* Check UTF-8 validity cleanly without passing MB_ERR_INVALID_CHARS to CP_UTF8
 * (Windows 2000 requires dwFlags == 0 for CP_UTF8). */
static int wf_is_valid_utf8(const unsigned char* s, int len){
    int i = 0;
    while(i < len){
        unsigned char c = s[i];
        int extra = 0;
        if(c < 0x80){ i++; continue; }
        if((c & 0xE0) == 0xC0){ if(c < 0xC2) return 0; extra = 1; }
        else if((c & 0xF0) == 0xE0){ extra = 2; }
        else if((c & 0xF8) == 0xF0){ if(c > 0xF4) return 0; extra = 3; }
        else return 0;
        if(i + extra >= len) return 0;
        while(extra--){
            i++;
            if((s[i] & 0xC0) != 0x80) return 0;
        }
        i++;
    }
    return 1;
}

static int wf_bytes_to_wide(const char* src, int srcLen, WCHAR* dst, int dstCap){
    int n, cp;
    if(!dst || dstCap <= 0) return 0;
    dst[0] = 0;
    if(!src) return 0;
    if(srcLen < 0){
        srcLen = 0;
        while(src[srcLen]) srcLen++;
    }
    if(srcLen == 0) return 0;
    cp = wf_is_valid_utf8((const unsigned char*)src, srcLen) ? 65001u /*CP_UTF8*/ : 0u /*CP_ACP*/;
    n = MultiByteToWideChar(cp, 0, src, srcLen, dst, dstCap - 1);
    if(n <= 0 && cp != 0)
        n = MultiByteToWideChar(0u /*CP_ACP*/, 0, src, srcLen, dst, dstCap - 1);
    if(n < 0) n = 0;
    if(n >= dstCap) n = dstCap - 1;
    dst[n] = 0;
    return n;
}

static int wf_wide_to_utf8(const WCHAR* src, int srcLen, char* dst, int dstCap){
    int n;
    if(!dst || dstCap <= 0) return 0;
    dst[0] = 0;
    if(!src) return 0;
    if(srcLen < 0) srcLen = wf_wcslen(src);
    if(srcLen == 0) return 0;
    n = WideCharToMultiByte(65001u /*CP_UTF8*/, 0, src, srcLen, dst, dstCap - 1, 0, 0);
    if(n <= 0)
        n = WideCharToMultiByte(0u /*CP_ACP*/, 0, src, srcLen, dst, dstCap - 1, 0, 0);
    if(n < 0) n = 0;
    if(n >= dstCap) n = dstCap - 1;
    dst[n] = 0;
    return n;
}

#endif /* WXPATH_H */
