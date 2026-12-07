#!/usr/bin/env python3
# Bundle the port runtime files into the installer stub -> WiFiWizardSetup.exe.
# Archive = [u32 count] then per file [u32 namelen][name ascii][u32 datalen][data].
# Appended to the stub, followed by trailer: b'WFWZ' + u32(archive_size).
import struct, sys, os
PORT=os.path.dirname(os.path.abspath(__file__))
STUB=os.path.join(PORT,'installer_stub.exe')
OUT =os.path.join(PORT,'WiFiWizardSetup.exe')

# (source file in port dir, destination filename when installed)
MANIFEST=[
 ('wzcdlg_w2k.dll',  'wzcdlg.dll'),
 ('netshell_w2k.dll','netshell.dll'),
 ('xpsp2res.dll',    'xpsp2res.dll'),
 ('k32x.dll','k32x.dll'), ('uxx.dll','uxx.dll'), ('nsx.dll','nsx.dll'),
 ('wzx.dll','wzx.dll'),   ('shc.dll','shc.dll'), ('crx.dll','crx.dll'),
 ('d3x.dll','d3x.dll'),   ('d3dx.dll','d3dx.dll'),('iphx.dll','iphx.dll'),
 ('vanq.exe',    'ChooseWirelessNetwork.exe'),
 ('wifisvc.exe', 'wifisvc.exe'),     # HEADLESS service: boot-time scan + auto-reconnect (no user32/shell32)
 ('wifitray.exe','wifitray.exe'),    # logon-session tray (the GUI; launched from the Run key)
 ('wifidbg.exe', 'WiFiDebug.exe'),   # one-click diagnostic log collector
 ('uninst.exe',  'uninst.exe'),
 ('wizcpl.cpl',  'wizcpl.cpl'),
 ('wlset.sys',   'wlset.sys'),   # kernel helper: installed as a service; real OID SET + WPA2 4-way handshake
]

arch=bytearray()
arch+=struct.pack('<I', len(MANIFEST))
for src,dest in MANIFEST:
    data=open(os.path.join(PORT,src),'rb').read()
    nb=dest.encode('ascii')
    arch+=struct.pack('<I', len(nb)); arch+=nb
    arch+=struct.pack('<I', len(data)); arch+=data
    print("  + %-28s -> %-28s %8d bytes"%(src,dest,len(data)))

stub=open(STUB,'rb').read()
out=bytearray(stub); out+=arch; out+=b'WFWZ'; out+=struct.pack('<I', len(arch))
open(OUT,'wb').write(out)
print("stub %d + archive %d (%d files) -> %s  (%d bytes total)"%(
      len(stub), len(arch), len(MANIFEST), OUT, len(out)))
