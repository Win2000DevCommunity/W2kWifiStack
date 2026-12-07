================================================================================
 WiFi Wizard - Update 7 : VIRTUAL OVER-THE-AIR WPA2 (frames really flow)
================================================================================

Update 6 proved the kernel could run a WPA2 4-way handshake, but it proved it
against a test harness that INJECTED the access-point's frames: the handshake
logic was real, yet the EAPOL frames did not travel between two independent
drivers.  Update 6 even said so plainly - "requires real Wi-Fi hardware to
confirm: the real AP actually sending EAPOL msg1 ... vwifi has no radio and
emits no msg1."

Update 7 removes that gap.  vwifi.sys is now a real virtual access point.
When the station associates, the AP driver derives its own PMK, picks an
ANonce, and sends EAPOL msg1 UP through NDIS; wlset.sys (a separate driver)
receives it, replies with msg2; the AP verifies the station's MIC and sends
msg3; the station sends msg4; the AP verifies that MIC too.  The frames
genuinely pass from one driver to the other over NDIS - a virtual "air" - and
BOTH sides cryptographically verify the other.  No injection harness, no
canned log.

And it is driven entirely from the ported Windows XP wireless UI: you pick the
network, type the passphrase, click Connect, and the handshake runs.


--------------------------------------------------------------------------------
 1. WHAT NOW WORKS (verified live on Windows 2000 SP4)
--------------------------------------------------------------------------------

  * Virtual over-the-air WPA2 4-way handshake between TWO drivers.
    vwifi.sys (access point) and wlset.sys (station supplicant) complete the
    full msg1->msg2->msg3->msg4 exchange by passing EAPOL frames through NDIS,
    each verifying the other's MIC.  Captured live on the guest:

        [wlset] WPA2 supplicant armed
        [vwifi] *** AP: starting WPA2 4-way handshake ***
        [vwifi] AP -> STA EAPOL len=0x63              (msg1, ANonce)
        [wlset] PrStatus st=0x40010012                (STA receives it)
        [wlset] send_eapol len=0x79                   (msg2, SNonce+MIC)
        [vwifi] msg2 ok (STA authenticated) -> sending msg3   (AP verified MIC)
        [vwifi] AP -> STA EAPOL len=0x83              (msg3, GTK)
        [wlset] eapol_rx len=0x83 ki=0x13ca
        [wlset] send_eapol len=0x63                   (msg4)
        [vwifi] *** AP: 4-WAY HANDSHAKE COMPLETE - link authenticated ***
        [wlset] install_key pw=1 len=0x10             (pairwise TK installed)
        [wlset] install_key pw=0 len=0x10             (group GTK installed)
        [wlset] *** 4-WAY HANDSHAKE COMPLETE ***

    The AP accepting the station's msg2 MIC is the proof that both sides
    derived the SAME PTK from the SAME PMK - i.e. the passphrase was carried
    correctly all the way from the UI's key box to both drivers.

  * Triggered from the real UI, with the passphrase captured from the dialog.
    On Windows 2000 the XP "requires a network key" dialog keeps the key inside
    its own service and never hands it to the connect path.  The VAN watcher
    now reads the passphrase straight from the dialog's edit control (it lives
    in our own process, so GetWindowText returns the real text) and hands it to
    the connect shim, which derives the PMK and arms the supplicant.  A full
    UI connect to the WPA2 network "HOME-5A2C" runs the handshake above and the
    row flips to "Connected" - repeatably (tested across four separate connects,
    four complete handshakes).

  * Correct security classification in the UI.  vwifi now advertises a real
    RSN information element for WPA2 networks and a WPA vendor IE for WPA ones,
    so "Choose a wireless network" shows HOME-5A2C as WPA2-secured and
    netgear-7 as "(WPA)", and takes the WPA/WPA2 key path - not the WEP path
    update 6 had to fall back to.

  * Everything from update 6 still holds: kernel OID SET -> association, the
    DISPATCH-safe deferred receive path, one-click install of wlset as an
    auto-start service, and the validated crypto primitives.


--------------------------------------------------------------------------------
 2. THE ROOT CAUSES FIXED FOR THE OVER-THE-AIR PATH
--------------------------------------------------------------------------------

  (a) NdisMIndicateReceivePacket is NOT exported by W2K ndis.sys.
      It is a macro that dispatches through the undocumented miniport block, so
      the AP could not use it to push EAPOL frames up to the station's protocol.
      Fixed: the AP indicates the frame with NdisMIndicateStatus carrying
      NDIS_STATUS_MEDIA_SPECIFIC_INDICATION (0x40010012) - a documented,
      exported channel - and wlset's ProtocolStatus handler picks the EAPOL
      frame out of it.  This is the "air": a real NDIS indication from one
      driver delivered to another.

  (b) Receives arrive at DISPATCH level; the key install blocks.
      The station's handshake step that installs keys (NdisRequest + wait) is
      illegal at DISPATCH_LEVEL.  Fixed (carried over and re-proven from update
      6): the received EAPOL frame is copied and processed on a PASSIVE-level
      work item, so the blocking key install is legal.

  (c) The passphrase never reached the connect config on W2K.
      Diagnosed from the connect log: the key the user typed was in none of the
      WZC config fields the shim receives.  Fixed: a watcher reads it from the
      key dialog's edit control and stashes it by SSID; the connect recovers it
      and derives the PMK.  (144 captures / 3 recoveries observed across the
      test connects - the capture is continuous while the dialog is open, so it
      does not depend on a single lucky poll.)

  (d) The connect chose WEP vs WPA by the Privacy bit, which can be 0.
      wzcdlg hands the connect config auth=WPA2-PSK but sometimes Privacy=0,
      which was misread as WEP.  Fixed: choose the path by the AUTHENTICATION
      mode (>=WPA -> WPA/WPA2), and resolve the AP BSSID from the scan entry
      when the config's BSSID is zero, so the station's PTK matches the AP's.


--------------------------------------------------------------------------------
 3. HOW THE OVER-THE-AIR HANDSHAKE FLOWS
--------------------------------------------------------------------------------

  "Choose a wireless network" -> pick HOME-5A2C -> type passphrase -> Connect
        |
        | (VAN watcher reads the passphrase from the dialog edit control,
        |  stashes it by SSID into wzx.dll)
        v
  wzx.dll (WZCSAPI shim) -> wlset_connect_cfg():
        bind wlset to the adapter; SET infra / auth=WPA2-PSK / enc=CCMP;
        PMK = PBKDF2-SHA1(passphrase, SSID, 4096, 256);
        WPA_START (PMK + AP BSSID -> arm the station supplicant);
        SET OID_802_11_SSID  ->  associate
        |
        v
  vwifi.sys (ACCESS POINT) sees the SSID set, and because the network is
  WPA2-PSK it plays the AP:
        PMK = PBKDF2-SHA1(AP passphrase, SSID, 4096, 256);  pick ANonce;
        send EAPOL msg1 UP  (NdisMIndicateStatus, MEDIA_SPECIFIC_INDICATION)
        |
        v           <===== the frames travel between the two drivers =====>
  wlset.sys (STATION) ProtocolStatus -> PASSIVE work item:
        msg1 in -> derive PTK -> msg2 out (NdisSend, ethertype 0x888E)
        |                                      |
        |   vwifi verifies msg2 MIC -> msg3 out (GTK, encrypted key data)
        v                                      v
        msg3 in -> verify MIC, unwrap GTK -> msg4 out
                                               |
                   vwifi verifies msg4 MIC -> AP: link authenticated
        |
        v
  wlset installs the pairwise TK and group GTK (OID_802_11_ADD_KEY) -> CONNECTED

  The PMK is never installed as a key; the installed keys (TK, GTK) are the ones
  the handshake derives.


--------------------------------------------------------------------------------
 4. WHAT IS NOW PROVEN IN THE VM vs. WHAT STILL NEEDS REAL HARDWARE
--------------------------------------------------------------------------------

  PROVEN IN THE VM (real W2K kernel, real NDIS, two real drivers):
    - a complete WPA2 4-way handshake with EAPOL frames genuinely passing
      between two independent drivers over NDIS, mutually MIC-verified
    - driven end-to-end from the installed XP wireless UI, with the passphrase
      captured from the key dialog
    - correct WPA/WPA2 classification from real RSN / WPA information elements
    - the kernel OID SET -> association, DISPATCH-safe deferred receive, and
      key install from update 6

  STILL REQUIRES REAL WI-FI HARDWARE TO CONFIRM (narrower than before):
    - a real radio actually modulating the frames onto 2.4/5 GHz.  The virtual
      "air" here is an NDIS indication between two drivers on one machine; it
      exercises the identical software path a real card's receive takes, but it
      is not RF.
    - that YOUR specific wireless miniport passes EAPOL (0x888E) frames UP to
      bound protocols rather than consuming them in its own firmware/supplicant.
      Most NDIS miniports do (that is how XP's 802.1X supplicant receives them);
      a card that runs its own supplicant may not, in which case wlset will
      associate but the handshake frames won't reach it - a property of that
      card's driver, not of wlset.

  The difference from update 6: the AP side of the handshake - a peer deriving
  the PMK, sending msg1, and verifying the station's replies - is no longer an
  injection harness.  It is a second driver, and the frames really move between
  them.  What's left for hardware is the RF itself and your card's willingness
  to hand EAPOL up.


--------------------------------------------------------------------------------
 5. THE LIVE WINDOWS 2000 KERNEL DEBUGGER (unchanged, still included)
--------------------------------------------------------------------------------

    debug-tool/launch-debug.sh  - boots the W2K guest with QEMU's GDB stub on a
                                  unix socket (single CPU, so stepping is sane).
    debug-tool/w2kdbg.py        - a GDB-remote client (registers, memory,
                                  software + hardware breakpoints, single-step,
                                  continue, detach) that speaks the raw gdb
                                  protocol - no gdb binary needed.

  wlset.sys and vwifi.sys both carry a direct-to-COM1 serial tracer (port
  0x3F8), so the whole bind / OID / handshake path - on both the station and
  the AP side - is visible in the serial log, even across a bugcheck.


--------------------------------------------------------------------------------
 6. INSTALL / FILES
--------------------------------------------------------------------------------

  WiFiWizardSetup.exe   self-extracting installer: the XP wireless UI
                        (redirected to the W2K shims) + wlset.sys.  Installs
                        wlset as the "wlset" auto-start kernel service and
                        starts it.  After installing, run
                        "C:\Program Files\WiFi Wizard\ChooseWirelessNetwork.exe".

  Key pieces:
    wlset.sys    kernel helper / station supplicant: NDIS 5.0 protocol driver.
                 \\.\WLSET control device; OID query/set + WPA2 4-way handshake.
    wzx.dll      WZCSAPI shim: drives wlset on connect (sec. 3); inside the
                 installer.
    vwifi.sys    software test miniport that now also plays the WPA2 ACCESS
                 POINT for the virtual over-the-air handshake.  VM/demo only;
                 NOT installed on real hardware (your real card replaces it).

  evidence/      the live capture backing sec. 1 (serial trace + UI screenshots).

  Uninstall from Add/Remove Programs ("WiFi Wizard").  To remove the helper by
  hand: `sc stop wlset & sc delete wlset`, then delete
  %SystemRoot%\system32\drivers\wlset.sys.

  SAFETY: wlset binds as an ordinary NDIS protocol and only looks at EAPOL
  (0x888E) frames; all other traffic passes through untouched.  It opens
  exactly the one adapter wzx confirms is wireless, and never probes others.


--------------------------------------------------------------------------------
 7. THE VIRTUAL OVER-THE-AIR DEMO (no real hardware needed)
--------------------------------------------------------------------------------

  The demo runs the handshake above on a Windows 2000 guest where vwifi.sys is
  installed as the (virtual) wireless adapter AND acts as the AP:

    1. Boot the W2K guest with vwifi.sys installed as a network adapter.
    2. Install WiFiWizardSetup.exe (installs the UI + wlset.sys, starts wlset).
    3. Run "Choose a wireless network", pick HOME-5A2C (shown as WPA2).
    4. Enter the demo passphrase and click Connect.
    5. The serial log shows the full two-driver handshake (sec. 1); the row
       flips to "Connected".

  The demo passphrase for the built-in HOME-5A2C network is "wifiwizard".


--------------------------------------------------------------------------------
 8. BUILD
--------------------------------------------------------------------------------

    qemu/virtual-wifi/build-wlset-test.sh   -> wlset.sys (station supplicant)
    qemu/virtual-wifi/build-vwifi.sh        -> vwifi.sys (test miniport + AP)
    port/build-port.sh                      -> wzx.dll + redirected XP binaries
    port/build-installer.sh                 -> WiFiWizardSetup.exe
================================================================================
