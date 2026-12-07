#!/bin/bash
# Regenerate the XP->W2K wireless UI port from reference binaries.
# Needs: ../../work/ref/xp (XP binaries), ../../work/ref/w2k, ../sdk import libs.
set -e; cd "$(dirname "$0")"
XP=../../work/ref/xp; SDK=../sdk; T=../../tools
CC=clang; CF="--target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin -Wall -Wno-unused-parameter"
LK="/dll /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /entry:DllMain /safeseh:no"
echo "[*] wzcdlg shims (k32x/uxx/nsx/wzx)"
$CC $CF shims/k32x.c -o k32x.obj; lld-link $LK @k32x.rsp /out:k32x.dll k32x.obj $SDK/imp_kernel32.lib $SDK/imp_ntdll.lib
$CC $CF shims/uxx.c  -o uxx.obj;  lld-link $LK @uxx.rsp  /out:uxx.dll  uxx.obj
$CC $CF shims/nsx.c  -o nsx.obj;  lld-link $LK @nsx.rsp  /out:nsx.dll  nsx.obj
$CC $CF shims/wzx.c  -o wzx.obj;  lld-link $LK /def:wzx_ord.def @wzx.rsp /out:wzx.dll wzx.obj $SDK/imp_kernel32.lib $SDK/imp_advapi32.lib $SDK/imp_user32.lib
echo "[*] netshell shims (shc/crx/d3x/d3dx/iphx) via mkfwddll"
python3 -I build-shims.py
echo "[*] redirect XP binaries"
python3 -I $T/imptool.py redirect $XP/wzcdlg.dll wzcdlg_w2k.dll KERNEL32.dll=k32x.dll netshell.dll=nsx.dll UxTheme.dll=uxx.dll WZCSAPI.DLL=wzx.dll
python3 -I $T/imptool.py redirect $XP/netshell.dll netshell_w2k.dll shell32.dll=shc.dll credui.dll=crx.dll dot3api.dll=d3x.dll dot3dlg.dll=d3dx.dll iphlpapi.dll=iphx.dll
echo "[*] host test exes"
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin wzctest.c -o wzctest.obj
lld-link /machine:x86 /subsystem:console,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:wzctest.exe wzctest.obj $SDK/imp_kernel32.lib
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin nstest.c -o nstest.obj
lld-link /machine:x86 /subsystem:console,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:nstest.exe nstest.obj $SDK/imp_kernel32.lib
echo "[*] done. Deploy *_w2k.dll (as wzcdlg.dll/netshell.dll) + shims + xpsp2res.dll + host on the W2K guest."

echo "[*] VAN host (vanq) + fast-iteration loader (fileport)"
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin vanq.c -o vanq.obj
lld-link /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:vanq.exe vanq.obj $SDK/imp_kernel32.lib $SDK/imp_user32.lib $SDK/imp_advapi32.lib
echo "[*] wireless tray icon (traywifi -> WiFiTray.exe)"
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin traywifi.c -o traywifi.obj
lld-link /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:traywifi.exe traywifi.obj $SDK/imp_kernel32.lib $SDK/imp_user32.lib $SDK/imp_shell32.lib $SDK/imp_advapi32.lib
echo "[*] debug log collector (wifidbg -> WiFiDebug.exe)"
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin wifidbg.c -o wifidbg.obj
lld-link /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:wifidbg.exe wifidbg.obj $SDK/imp_kernel32.lib $SDK/imp_user32.lib $SDK/imp_advapi32.lib
$CC --target=i686-windows-msvc -c -Os -ffreestanding -fno-stack-protector -fno-builtin fileport.c -o fileport.obj
lld-link /machine:x86 /subsystem:console,5.00 /osversion:5.00 /nodefaultlib /entry:start /out:fileport.exe fileport.obj $SDK/imp_kernel32.lib
echo "[*] VAN: run vanq.exe on the W2K guest with wzcdlg.dll + xpsp2res.dll + shims alongside."
