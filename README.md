# Porting the Windows XP SP3 wireless subsystem to Windows 2000 SP4

This project ports Microsoft's **actual Windows XP wireless UI binaries** to
Windows 2000 — not reimplemented — by loading the real XP DLLs through
**compatibility shim DLLs + PE import-table redirection**, and backs them with
the W2K Wireless Zero Configuration service. Everything is built and tested on
Windows 2000 and Windows XP running under **QEMU built from source** in this
environment.

## What works (verified on the W2K guest under QEMU)

1. **The real XP "Choose a wireless network" window runs on Windows 2000 — it
   lists networks and runs the full connect + network-key flow.** The genuine
   XP SP2 `CWZCQuickCfg` dialog (raised from `wzcdlg.dll`) renders with its
   Network Tasks / Related Tasks panes, lists five networks from the synthetic
   WZC backend (SSID, signal, security), and on **Connect** shows the real
   *"requires a network key (WEP/WPA)"* dialog, runs XP's own WEP/WPA key
   validation, and proceeds to the *"connecting…"* dialog. This is the exact
   window and dialog users know from XP, driven end-to-end on 2K. See
   `evidence/van/van-networks-listed.png`, `van-key-dialog.png`,
   `van-connecting.png`, and **`docs/VAN-PORT.md`** for the full write-up.

2. **The real XP Wireless Network Setup Wizard runs on Windows 2000.**
   `wzcdlg.dll` (XP SP2) is import-redirected onto the shims and loaded on W2K;
   `FlashConfigRunWizard` shows the genuine XP wizard, interactive through its
   WEP/WPA key radios and validation dialogs. See `evidence/w2k-wizard-*.png`.

3. **The real XP netshell.dll runs on Windows 2000.** The SP2 network-shell
   host binary loads via the shims and exits cleanly (`NS_EXIT=0`).

4. **A virtual wireless NDIS adapter cross-built without the DDK.**
   `qemu/virtual-wifi/vwifi.sys` (NDIS 5.0 802.11 miniport) is compiled here with
   clang + a freestanding `ndis5.h` (no Windows 2000 DDK), **loads on W2K** with no
   bugcheck, and installs as a network adapter bound to Ndisuio+Tcpip.

## How the VAN window is driven

The window is `CWZCQuickCfg`, a self-contained modal dialog in `wzcdlg.dll`
(not netshell's shell-folder object, which needs system connection-manager COM).
`port/vanq.c` hosts it by calling `CSettings::StartMainModalWindow` (RVA 0x310a4)
directly, and the synthetic `wzx` backend feeds the network list through
`WZCQueryInterface`. Getting the list to display and connect required recovering
the exact `INTF_ENTRY` / `WZC_WLAN_CONFIG` layouts from the binary (a missing
`dwCapabilities` field, a fixed **0x2c8**-byte scan-entry stride) and three small
in-memory compatibility patches for behaviours that depend on the real WZC
service / NDIS driver (keep non-EAP nodes, relax the driver-scan in-range gate,
accept infrastructure networks on connect). All of this is detailed in
**`docs/VAN-PORT.md`**.

## The asynchronous connection notifications (recovered + delivered)

The connect flow was driven past the *"connecting…"* dialog by recovering the
**asynchronous WZC-service notifications** the UI waits for and delivering them
from a synthetic-service thread:

* The connecting dialog (`CDialogConnectWaitForValidIP`) blocks on an external
  **`WM_USER+2` (status=connected)** window message — never a poll. The port now
  posts it exactly as `wzcsvc` would, and the dialog advances through its real
  states *"Waiting for the network…"* → *"Waiting for network to be ready…"*
  (`evidence/lifecycle/connecting-waiting-for-ready.png`).
* The list *Connected* badge is driven by a second notification,
  **`WM_USER+6`** carrying a `CConnectedNotificationItem` (built by
  `UpdateListView`, RVA `0x16537`); the mechanism and ABI are recovered and the
  message is delivered.
* **WEP / WPA-PSK / WPA2-PSK** key validation all run correctly (distinct WEP vs
  WPA/WPA2 length rules), verified live against `linksys` (WPA).

Full write-up: **`docs/CONNECTION-LIFECYCLE.md`**.

## The honest frontier

The only step the synthetic path still stops short of is **obtaining a DHCP IP**:
`CDialogConnectWaitForValidIP` waits for a valid lease before it reports
*Connected*, which genuinely needs a real adapter + DHCP server. The classic
"Wireless Networks" **property page** and the **system-tray icon** live in
netshell (the VAN's *"Change advanced settings"* / *"preferred networks"* links
return command codes `0x1b6x` for a full host to open that page); hosting it
standalone is the next milestone. A separate strand — making W2K's own WZC
service classify the `vwifi` virtual adapter as a managed wireless interface
(`WlanEnumInterfaces`) — remains open in `docs/DEV-NOTES.md`.

## Layout
- `port/` — the ported XP binaries (import-redirected), the 9 compat shims, the
  build scripts (`build-port.sh`, `build-shims.py`), test harnesses, `portall.iso`.
- `src/`, `sdk/` — the compat sources (`wlanapi` over W2K WZC, the shim C) + the
  freestanding Win32 headers.
- `qemu/virtual-wifi/` — `vwifi.c` + `ndis5.h` + `build-vwifi.sh` +
  `install_vwifi.c` + the INF (the virtual 802.11 adapter).
- `tools/` — self-contained PE toolkit: `pe.py` (parser), `imptool.py` (import
  redirector), `mkfwddll.py` (forwarder-DLL builder), `pecksum.py` (driver
  checksum), `deps.py`, `mkiso.py`, `mkfat12.py`.
- `docs/` — `PORT-ARCHITECTURE.md`, `DEV-NOTES.md`, `COMPATIBILITY-REPORT.md`,
  `DEPENDENCY-MAP.md`, `BUILD.md`.
- `evidence/` — screenshots + serial captures from the running VMs.

## How it's built (no Microsoft toolchain)
clang `--target=i686-windows-msvc` + `lld-link` (MS flags, `/subsystem:...,5.00`),
`llvm-dlltool -k` for stdcall import libs, and the Python PE toolkit under
`tools/`. QEMU (`qemu-system-i386`, TCG) was compiled from source; W2K runs on
`-cpu pentium2` (the XP binaries use CMOV, so a Pentium II+ guest is required).
