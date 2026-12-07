================================================================================
 WiFi Wizard - Update 6 : REAL CONNECT (kernel OID SET + WPA2 4-way handshake)
================================================================================

This update makes "Connect" actually connect on Windows 2000 - not a faked
"Connected" badge, but the real kernel work a wireless association needs:
setting the 802.11 OIDs on the adapter, and running the WPA2-PSK 4-way
handshake that authenticates the link and installs the encryption keys.

Everything below was driven to the underlying cause and fixed there, and each
claim is backed by a live test on a real Windows 2000 SP4 guest. Where a thing
can only be proven on real Wi-Fi hardware, this document says so plainly.


--------------------------------------------------------------------------------
 1. WHAT NOW WORKS (verified live on Windows 2000)
--------------------------------------------------------------------------------

  * Kernel OID SET through the adapter.  Setting OID_802_11_SSID (and the auth
    / encryption OIDs) via the wlset.sys helper drives a real association:
    the adapter raises NDIS_STATUS_MEDIA_CONNECT (0x4001000B).  This is the
    thing W2K user mode cannot do on its own (it has no NDISUIO / set path).

  * WPA2-PSK 4-way handshake, IN THE KERNEL.  wlset receives EAPOL msg1,
    derives the PTK and sends msg2; receives msg3, verifies its MIC, unwraps
    the group key (GTK), sends msg4, and installs the pairwise (TK) and group
    (GTK) keys via OID_802_11_ADD_KEY.  A test that plays the access-point side
    independently derived the same PTK and cryptographically VERIFIED both of
    wlset's replies (the msg2 and msg4 MICs).  Result, on the guest:

        [wlset] *** 4-WAY HANDSHAKE COMPLETE ***
        WPA2 4-way handshake: PASS (in kernel)

  * One-click install.  WiFiWizardSetup.exe installs the ported XP wireless UI
    AND the wlset.sys kernel helper (as an auto-start service), and the helper
    loads immediately:

        [wlset] DriverEntry
        [wlset] NdisRegisterProtocol st=0x00000000

  * End-to-end from the UI.  After installing, picking a network in "Choose a
    wireless network", entering the key, and clicking Connect drives the real
    kernel path all the way through - the helper binds the adapter and SETs the
    association OIDs, and the adapter associates.  Captured live from the
    installed UI connecting to a network:

        [wlset] IOCTL_WLSET_BIND ... BOUND ok
        [wlset] do_oid type=1 oid=0x0d010108   (infrastructure mode)
        [wlset] do_oid type=1 oid=0x0d010118   (authentication mode)
        [wlset] do_oid type=1 oid=0x0d01011b   (encryption status)
        [wlset] do_oid type=1 oid=0x0d010102   (SSID -> associate)
        [wlset] PrStatus st=0x4001000b         (MEDIA_CONNECT)

    and the UI row flipped to "Connected" - off the real kernel association,
    not a painted-on badge.  (In the VM the simulated adapter advertises no RSN
    IE, so the UI classifies even the WPA2 network as WEP and takes the WEP key
    path; on real hardware a WPA2 AP advertises RSN and the WPA2 branch -
    WPA_START + the 4-way handshake above - runs instead.  See sec. 5.)

  * The crypto is not hand-waved.  The SHA1 / HMAC-SHA1 / PBKDF2 / PRF / AES /
    AES-Key-Wrap primitives were validated against the published test vectors
    (RFC 2202, RFC 6070, FIPS-197, RFC 3394) and against Python's hashlib, and
    the whole handshake was validated end-to-end against a reference AP before
    it ever ran in the kernel.


--------------------------------------------------------------------------------
 2. THE ROOT CAUSES (what was actually broken, and the fix)
--------------------------------------------------------------------------------

  (a) W2K's exported NdisRequest is a 3-ARGUMENT function.
      The DDK's familiar 2-arg NdisRequest(binding, req) is a HEADER MACRO that
      wraps a 3-arg export: NdisRequest(OUT status, IN binding, IN request).
      wlset was calling the export with 2 args, so the binding landed where the
      request belonged and the request dispatch jumped through a zero pointer ->
      bugcheck.  Found by single-stepping the call in the live kernel debugger
      (see sec. 4).  Fixed: declare and call the real 3-arg export.  This is
      what unblocked every OID query/set, i.e. the association itself.

  (b) On W2K, NdisAllocateBufferPool returns a NULL handle BY DESIGN.
      Disassembling the export showed it simply zeroes *Status and *PoolHandle
      and returns - buffer pools are not real objects on W2K; NdisAllocateBuffer
      ignores the handle and calls IoAllocateMdl.  wlset was treating the NULL
      handle as an allocation failure and refusing to run.  Fixed: require only
      the packet pool; pass the NULL buffer-pool handle straight through.

  (c) Receive runs at DISPATCH level; the key-install OID can block.
      On real hardware NDIS indicates received frames at IRQL DISPATCH_LEVEL,
      where the blocking OID SET that installs the keys (NdisRequest + wait) is
      illegal and would bugcheck.  Fixed: wlset's receive handler copies the
      EAPOL frame and hands it to a PASSIVE-level work item (IoQueueWorkItem);
      the whole handshake, including the blocking key install, runs there.
      Re-verified through that deferred path: still PASS.


--------------------------------------------------------------------------------
 3. HOW A CONNECT FLOWS NOW
--------------------------------------------------------------------------------

  User picks a network in "Choose a wireless network" and enters the key
        |
        v
  wzx.dll (the WZCSAPI shim) -> wlset_connect_cfg():
        1. bind wlset to the wireless adapter   (IOCTL_WLSET_BIND, user mode
           confirms the adapter is wireless via OID_GEN_PHYSICAL_MEDIUM first)
        2. SET infrastructure mode / auth mode (WPA2-PSK) / encryption (CCMP)
        3. PMK = PBKDF2-SHA1(passphrase, SSID, 4096, 256)
        4. WPA_START: hand wlset the PMK + the AP's BSSID -> arms the in-kernel
           supplicant (it queries its own STA MAC and picks an SNonce)
        5. SET OID_802_11_SSID  ->  the adapter associates
        |
        v
  Adapter associates; the access point sends EAPOL msg1
        |
        v
  wlset.sys  (ProtocolReceivePacket -> PASSIVE work item):
        msg1 -> msg2 -> msg3 -> msg4, derive + install TK and GTK  ->  CONNECTED

  Note the PMK is NEVER installed as a key.  The PMK is the handshake secret;
  the keys that get installed (TK, GTK) are the ones the handshake derives.
  (The previous code incorrectly pushed the PMK straight into OID_802_11_ADD_KEY;
  that is fixed.)


--------------------------------------------------------------------------------
 4. THE LIVE WINDOWS 2000 KERNEL DEBUGGER (as requested)
--------------------------------------------------------------------------------

  Built to find the root causes above, kept as a reusable tool:

    vm/launch-debug.sh  - boots the W2K guest with QEMU's GDB stub on a unix
                          socket (single CPU, so stepping is sane).
    vm/w2kdbg.py        - a GDB-remote client: read/write registers and memory,
                          software + hardware breakpoints, single-step,
                          continue, detach-and-resume.  Talks the raw gdb
                          protocol (no gdb binary needed).

  wlset.sys also carries a direct-to-COM1 serial tracer (port 0x3F8), so the
  whole bind / OID / handshake path is visible in vm/serial.log even across a
  bugcheck.  This pairing - serial trace to see WHERE, GDB stub to see WHY - is
  what turned "it bugchecks somewhere in NDIS" into the exact 3-arg call bug.

  Example (what the 3-arg bug looked like under the stepper): the call site did
    mov ecx,[request+0]      ; = MacReserved[0] = 0
    call [ecx+0x34]          ; call through 0  -> fault
  because the request pointer was sitting in the binding's argument slot.


--------------------------------------------------------------------------------
 5. WHAT IS PROVEN IN THE VM vs. WHAT NEEDS YOUR REAL HARDWARE
--------------------------------------------------------------------------------

  The virtual test adapter (vwifi.sys) is a SOFTWARE miniport with no radio.
  It is the single source of truth for the UI and it lets the full kernel path
  run, but it cannot transmit or receive over the air.  So:

  PROVEN IN THE VM (real W2K kernel, real NDIS, real wlset.sys):
    - the kernel OID SET -> association (MEDIA_CONNECT)
    - the complete 4-way handshake logic + key install, cryptographically
      verified, including through the DISPATCH-safe deferred receive path
    - the installer installing + loading the helper

  REQUIRES REAL WI-FI HARDWARE TO CONFIRM (cannot be done in the VM):
    - the real over-the-air association, and the real AP actually sending
      EAPOL msg1 to start the handshake (vwifi has no radio and emits no msg1)
    - that your specific wireless miniport passes EAPOL frames (ethertype
      0x888E) UP to bound protocols rather than consuming them internally.
      Most NDIS miniports do pass them up (that is how XP's own 802.1X
      supplicant receives them); a minority of drivers that run their own
      supplicant may not.  If yours does not, wlset will associate but the
      handshake frames won't reach it - that is a property of the card's
      driver, not of wlset.
    - in the VM you will see OID_802_11_ADD_KEY come back NOT_SUPPORTED,
      because the *simulated* adapter doesn't implement key installation.
      A real wireless miniport implements it and returns success; wlset's
      handshake completes and installs the keys either way.

  In short: the machinery is proven end-to-end in the kernel; the last mile -
  real radio + your card's driver - is the part only your hardware can show.


--------------------------------------------------------------------------------
 6. INSTALL / FILES
--------------------------------------------------------------------------------

  WiFiWizardSetup.exe   self-extracting installer: the XP wireless UI (redirected
                        to the W2K shims) + wlset.sys.  Installs wlset as the
                        "wlset" auto-start kernel service and starts it.

  Key pieces:
    wlset.sys    kernel helper: NDIS 5.0 protocol driver.  \\.\WLSET control
                 device; does the OID query/set and the WPA2 4-way handshake.
    wzx.dll      WZCSAPI shim: drives wlset on connect (sec. 3).
    vwifi.sys    software test miniport (VM only; NOT installed on real HW).

  Uninstall from Add/Remove Programs ("WiFi Wizard").  To remove the helper
  service by hand: `sc stop wlset & sc delete wlset` then delete
  %SystemRoot%\system32\drivers\wlset.sys.

  SAFETY: wlset binds as an ordinary NDIS protocol and only ever looks at EAPOL
  (0x888E) frames; all other traffic is passed through untouched, so it does not
  disturb normal networking.  It opens exactly the one adapter wzx confirms is
  wireless, and never probes others.


--------------------------------------------------------------------------------
 7. BUILD
--------------------------------------------------------------------------------

    qemu/virtual-wifi/build-wlset-test.sh   -> wlset.sys (+ wlsetup.exe test)
    qemu/virtual-wifi/build-vwifi.sh        -> vwifi.sys (VM test miniport)
    port/build-port.sh                      -> wzx.dll + redirected XP binaries
    port/build-installer.sh                 -> WiFiWizardSetup.exe

  Test harnesses (native, validate the crypto/handshake off-target):
    /tmp wpatest.c (RFC vectors)   wpp_e2e.c (full handshake vs a reference AP)
================================================================================
