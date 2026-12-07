#!/bin/bash
# Build wlset.sys (NDIS 5.0 protocol helper) - same freestanding toolchain as vwifi.sys.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
mkdir -p build-wlset && cd build-wlset
TOOLS=/home/claude/project/tools

# ndis.sys protocol imports
cat > ndis_p.def <<'EOF'
LIBRARY ndis.sys
EXPORTS
    NdisRegisterProtocol@16
    NdisDeregisterProtocol@8
    NdisOpenAdapter@44
    NdisCloseAdapter@8
    NdisCompleteBindAdapter@12
    NdisRequest@12
    NdisInitializeEvent@4
    NdisSetEvent@4
    NdisResetEvent@4
    NdisWaitEvent@8
    NdisAllocatePacketPool@16
    NdisFreePacketPool@4
    NdisAllocateBufferPool@12
    NdisFreeBufferPool@4
    NdisAllocatePacket@12
    NdisFreePacket@4
    NdisAllocateBuffer@20
    NdisFreeBuffer@4
    NdisSend@12
    NdisTransferData@28
    NdisQueryBuffer@12
    NdisAllocateMemoryWithTag@12
    NdisFreeMemory@12
    NdisMSleep@4
EOF
llvm-dlltool -m i386 -k -d ndis_p.def -l ndisp.lib

# ntoskrnl imports (control device + unicode string)
cat > nt.def <<'EOF'
LIBRARY ntoskrnl.exe
EXPORTS
    IoCreateDevice@28
    IoCreateSymbolicLink@8
    IoDeleteDevice@4
    IoDeleteSymbolicLink@4
    IoCompleteRequest@8
    RtlInitUnicodeString@8
    IoAllocateWorkItem@4
    IoQueueWorkItem@16
    IoFreeWorkItem@4
    KeInitializeMutex@8
    KeWaitForSingleObject@20
    KeReleaseMutex@8
EOF
llvm-dlltool -m i386 -k -d nt.def -l nt.lib

# kernel runtime mem helpers (compiler may emit memset/memcpy)
cat > krt.c <<'EOF'
void *__cdecl memset(void *d,int c,unsigned n){unsigned char*p=d;while(n--)*p++=(unsigned char)c;return d;}
void *__cdecl memcpy(void *d,const void*s,unsigned n){unsigned char*p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
EOF

CF="--target=i686-windows-msvc -c -O1 -ffreestanding -fno-builtin -fno-stack-protector -fno-ident -I.."
clang $CF -mrtd ../wlset.c -o wlset.obj
clang --target=i686-windows-msvc -c -O1 -ffreestanding -fno-builtin krt.c -o krt.obj
lld-link /driver /subsystem:native,5.00 /osversion:5.00 /entry:DriverEntry@8 \
    /base:0x10000 /out:wlset.sys wlset.obj krt.obj ndisp.lib nt.lib
python3 "$TOOLS/pecksum.py" wlset.sys
echo "built: $(ls -la wlset.sys)"
