#!/bin/bash
# Build the WiFi Wizard uninstaller + installer stub, then pack the self-extracting
# WiFiWizardSetup.exe (installer stub + appended payload archive).
set -e; cd "$(dirname "$0")"
SDK=../sdk
CC="clang --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin -Wall -Wno-unused-parameter"
LK="lld-link /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /entry:start"

echo "[*] uninstaller (uninst.exe)"
$CC uninst.c -o uninst.obj
$LK /out:uninst.exe uninst.obj $SDK/imp_kernel32.lib $SDK/imp_user32.lib $SDK/imp_advapi32.lib

echo "[*] installer stub (installer_stub.exe)"
$CC installer.c -o installer.obj
$LK /out:installer_stub.exe installer.obj setupwiz.res $SDK/imp_kernel32.lib $SDK/imp_user32.lib $SDK/imp_gdi32.lib $SDK/imp_advapi32.lib

echo "[*] pack -> WiFiWizardSetup.exe"
python3 -I pack_installer.py
echo "[*] done."
