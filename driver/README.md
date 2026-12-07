# VWIFI — software 802.11 test miniport (simulated wireless)

Lets Windows 2000 WZC (and `wlanapi-compat` / UI above it) run the real wireless
path with no radio. Registers as an NDIS 5.0 `NdisMedium802_3` miniport that
answers the 802.11 OIDs WZC issues (`OID_802_11_BSSID_LIST`, `_BSSID_LIST_SCAN`,
`_SSID`, `_INFRASTRUCTURE_MODE`, `_AUTHENTICATION_MODE`, `_WEP_STATUS`,
`_ADD_WEP`, `_DISASSOCIATE`, …) from a controllable in-memory BSS table.

**This is simulated.** It proves the software stack end-to-end; it is not an
over-the-air test. Results produced with it must be reported as simulated.

## Status (verified on the W2K QEMU guest)
- **Cross-builds WITHOUT the DDK** — `build-vwifi.sh` compiles `vwifi.c` with
  clang + a freestanding `ndis5.h` (no Windows 2000 DDK needed) and links a valid
  native `vwifi.sys` with lld-link. `tools/pecksum.py` writes the PE checksum that
  kernel drivers require.
- **Loads on Windows 2000** — installs and the kernel loads the driver: DriverEntry
  → `NdisMRegisterMiniport` → MiniportInitialize run with no bugcheck and no load
  error (once the image is checksummed and page-aligned — see "Gotchas").
- **Installs as a bound network adapter** — `install_vwifi.exe` (headless, SetupDi)
  creates the root devnode and the net-class install binds it. The registry shows
  the adapter instance bound to **Ndisuio + Tcpip** with the simulated SSIDs under
  `Parameters`, and W2K treats it as a live NIC (ICW prompt, DHCP attempt at boot).
- **WZC classification — the remaining frontier.** After reboot, `wlanprobe`
  (WZCEnumInterfaces via `wlanapi-compat`) still returns `interfaces=0`: W2K's WZC
  service does not yet enumerate vwifi as a *managed wireless* interface. Adding
  `OID_GEN_PHYSICAL_MEDIUM → NdisPhysicalMediumWirelessLan` (the OID the real
  `wzcsvc.dll` queries) was necessary but not sufficient. The remaining work is the
  W2K-specific WZC↔NDISUIO open/probe handshake (WZC opens `\Device\NDISUIO`, binds
  it to the adapter's `\Device\{GUID}`, then probes); pin it down against
  `wzcsvc.pdb`. Until then the ported XP UI loads but its live network *list* is
  empty for lack of a WZC-managed interface.

## Build (no DDK — this repo)
```
cd qemu/virtual-wifi
./build-vwifi.sh        # -> build/vwifi.sys (checksummed) + build/install_vwifi.exe
```
`ndis5.h` is the freestanding NDIS 5.0 ABI subset; `build/ndis.lib` is an import
lib generated from the real W2K `ndis.sys` exports. (The original W2K DDK path —
`build -cZ` — still works if you have the DDK.) A broken miniport can hang the
guest, so test only on a disposable VM snapshot (`qemu -snapshot`).

## Install on the guest
Headless (what this project does): boot W2K with `-snapshot` and the `vwifi.iso`
(driver + INF + `install_vwifi.exe` + `wlanprobe`) as D:, then run
`D:\INSVW.BAT` (runs `install_vwifi.exe`), click **Yes** on the unsigned-driver
prompt, and **reboot** so the adapter binds at NDIS load time.
Manual alternative: Control Panel → Add/Remove Hardware → add a new device →
*No, select from list* → Network adapters → *Have Disk* → `vwifi.inf` → pick
"VWIFI Test 802.11 Adapter (simulated)" (root-enumerated, no PCI device needed).

## Gotchas (both hit and fixed this session)
- **`STATUS_IMAGE_CHECKSUM_MISMATCH (0xC0000221)`** — kernel drivers must carry a
  correct PE `CheckSum`; lld-link leaves it 0. Fixed by `tools/pecksum.py`.
- **`STATUS_INVALID_IMAGE_FORMAT (0xC000007B)`** — the kernel maps driver sections
  and needs **page (0x1000) SectionAlignment**; do NOT pass a small `/align`.
- Guest CPU must be **Pentium II+** (CMOV) — same as the ported XP binaries.

## Control the simulation
`HKLM\SYSTEM\CurrentControlSet\Services\vwifi\Parameters`:
`Ssid<i>` (REG_SZ), `Privacy<i>` (REG_DWORD 0/1), `Rssi<i>` (REG_DWORD, -dBm).
A `WlanConnect`/WZC set of `OID_802_11_SSID` flips the adapter to "connected"
and indicates `NDIS_STATUS_MEDIA_CONNECT`, so connect/disconnect and status
notifications can be exercised deterministically.

## Scope
Implemented: scan/list, SSID get/set with connect indication, infra/auth/WEP
state, the GEN/802.3 OIDs WZC needs. Not implemented: real frame tx/rx (virtual
adapter completes sends and receives nothing), WPA 4-way handshake, 802.1X —
matching the WEP/WPA-PSK-era experience the compat layer targets.
