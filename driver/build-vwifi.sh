#!/bin/bash
# Cross-build vwifi.sys (NDIS 5.0 miniport) for Windows 2000 WITHOUT the DDK,
# using clang/lld-link + a freestanding ndis5.h. Also builds the headless
# installer install_vwifi.exe. Produces a loadable, checksummed kernel driver.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
mkdir -p build && cd build
TOOLS=/home/claude/project/tools
SDK=/home/claude/project/sdk
REFNDIS=/home/claude/work/ref/w2k/ndis.sys

# 1) NDIS import lib from the real W2K ndis.sys (undecorated DLL names, @N symbols)
cat > ndis_imp.def <<'EOF'
LIBRARY ndis.sys
EXPORTS
    NdisInitializeWrapper@16
    NdisTerminateWrapper@8
    NdisMRegisterMiniport@12
    NdisAllocateMemoryWithTag@12
    NdisFreeMemory@12
    NdisAllocateSpinLock@4
    NdisFreeSpinLock@4
    NdisMSetAttributesEx@20
    NdisMIndicateStatus@16
    NdisMIndicateStatusComplete@4
    NdisMSendComplete@12
    NdisOpenConfiguration@12
    NdisCloseConfiguration@4
    NdisMRegisterDevice@24
    NdisMDeregisterDevice@4
    NdisWriteErrorLogEntry
EOF
llvm-dlltool -m i386 -k -d ndis_imp.def -l ndis.lib

# 1b) ntoskrnl import lib for the control device's IRP completion
cat > nt_imp.def <<'EOF'
LIBRARY ntoskrnl.exe
EXPORTS
    IoCompleteRequest@8
EOF
llvm-dlltool -m i386 -k -d nt_imp.def -l nt.lib

# 2) ndis.h shim so <ndis.h> resolves to our freestanding header
echo '#include "../ndis5.h"' > ndis.h

# 3) kernel runtime mem helpers
cat > krt.c <<'EOF'
void * __cdecl vwifi_memset(void *d,int c,unsigned n){unsigned char*p=d;while(n--)*p++=(unsigned char)c;return d;}
void * __cdecl vwifi_memcpy(void *d,const void*s,unsigned n){unsigned char*p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
void * __cdecl memset(void *d,int c,unsigned n){return vwifi_memset(d,c,n);}
void * __cdecl memcpy(void *d,const void*s,unsigned n){return vwifi_memcpy(d,s,n);}
EOF

# 4) compile (-mrtd = DDK /Gz stdcall-default convention) + link as native driver
CF="--target=i686-windows-msvc -c -O1 -ffreestanding -fno-builtin -fno-stack-protector -fno-ident -I. -I.."
clang $CF -mrtd ../vwifi.c -o vwifi.obj
clang --target=i686-windows-msvc -c -O1 -ffreestanding -fno-builtin krt.c -o krt.obj
# NOTE: no /align override — kernel maps driver sections, needs page (0x1000)
# SectionAlignment (default). A small /align:0x20 yields STATUS_INVALID_IMAGE_FORMAT.
lld-link /driver /subsystem:native,5.00 /osversion:5.00 /entry:DriverEntry@8 \
    /base:0x10000 /out:vwifi.sys vwifi.obj krt.obj ndis.lib nt.lib
python3 "$TOOLS/pecksum.py" vwifi.sys     # kernel drivers require a valid PE checksum

# 5) headless Net-class installer
clang --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin \
    ../install_vwifi.c -o install_vwifi.obj
cat > k32.def <<'EOF'
LIBRARY kernel32.dll
EXPORTS
    LoadLibraryA@4
    GetProcAddress@8
    CreateFileA@28
    WriteFile@20
    GetLastError@0
    ExitProcess@4
    CloseHandle@4
EOF
llvm-dlltool -m i386 -k -d k32.def -l k32.lib
lld-link /machine:x86 /subsystem:console,5.00 /osversion:5.00 /nodefaultlib \
    /entry:start /out:install_vwifi.exe install_vwifi.obj k32.lib

echo "built: $(ls -la vwifi.sys install_vwifi.exe)"
