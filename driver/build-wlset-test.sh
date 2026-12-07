#!/bin/bash
# Build the wlset.sys helper driver + wlsetup.exe installer/tester + wlset.iso.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; cd "$HERE"
SDK=../../project/sdk; [ -d "$SDK" ] || SDK=/home/claude/project/sdk
CC=clang
CF="--target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin -Wall -Wno-unused-parameter -I$SDK"

echo "[*] driver: wlset.sys"
./build-wlset.sh >/dev/null
cp build-wlset/wlset.sys wlset.sys

echo "[*] exe: wlsetup.exe"
# freestanding mem helpers the WPA crypto may reference
cat > wlsetup_krt.c <<'EOF'
void *__cdecl memset(void *d,int c,unsigned n){unsigned char*p=d;while(n--)*p++=(unsigned char)c;return d;}
void *__cdecl memcpy(void *d,const void*s,unsigned n){unsigned char*p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
EOF
$CC $CF wlsetup.c -o wlsetup.obj
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-builtin wlsetup_krt.c -o wlsetup_krt.obj
lld-link /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib \
    /entry:start /out:wlsetup.exe wlsetup.obj wlsetup_krt.obj \
    "$SDK/imp_kernel32.lib" "$SDK/imp_user32.lib" "$SDK/imp_advapi32.lib" "$SDK/imp_ntdll.lib"

echo "[*] iso: wlset.iso"
python3 - "$HERE" <<'PY'
import sys; sys.path.insert(0,sys.argv[1])
import iso_build
h=sys.argv[1]
iso_build.build([('WLSET.SYS',h+'/wlset.sys'),('WLSETUP.EXE',h+'/wlsetup.exe')],
                h+'/wlset.iso')
PY
echo "[OK] $(ls -la wlset.sys wlsetup.exe wlset.iso)"
