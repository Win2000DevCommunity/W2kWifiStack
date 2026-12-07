================================================================================
 WiFi Wizard - Update 12 : THE FIX for the real-card WPA handshake
================================================================================

Your debug log from the 802.11n-USB machine cracked it.  The kernel trace showed
the card doing everything right up to a point, and then going silent:

    [wlset] BOUND ok                       <- bound to your real card
    [wlset] do_oid ... (infra / auth / enc OIDs set)
    [wlset] WPA2 supplicant armed
    [wlset] do_oid ... SSID set
    [wlset] PrStatus st=0x4001000b         <- the card ASSOCIATED (MEDIA_CONNECT)
    ( ... nothing. no EAPOL. ever. )

The card associated, but wlset received ZERO EAPOL frames - so the WPA 4-way
handshake could never even start, the keys never installed, and there was no
data path (which is why DHCP sat at 0.0.0.0 and fell back to 169.254).

THE ROOT CAUSE (a real bug):

  An NDIS protocol driver receives NO frames from a card until it asks for them
  by setting a "packet filter".  wlset never did.  On your real card that means
  the card had no reason to hand wlset any received frames - including the AP's
  EAPOL handshake - so the handshake stalled forever.

  This was invisible in my test VM because the virtual access point delivered
  EAPOL up a different channel (a status indication) that is NOT gated by the
  packet filter.  A real card uses the normal, filtered receive path - so the
  missing filter only ever mattered on real hardware.  That's exactly why it
  "worked" in every VM test and failed on your machine.

THE FIX:

  Right after binding to the card, wlset now requests the packet filter
  (directed + broadcast + multicast), so the card delivers the EAPOL handshake
  frames up to it.  Verified: the filter request succeeds and the full 4-way
  handshake still completes.

  On your 802.11n-USB machine this should now let the handshake actually run:
  the card associates, the AP's EAPOL msg1 finally reaches wlset, the 4-way
  handshake completes, the keys install, and DHCP can get a real IP.


--------------------------------------------------------------------------------
 INSTALL  (please RESTART this time)
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe and let it RESTART when it asks.  (The restart
     matters now: it loads the fixed driver cleanly and starts the tray icon
     fresh - which should also fix the tray not showing, if an old copy was
     still running from a previous install.)

  2. After the restart, open "Choose a wireless network" and connect to your
     network as usual.

  3. If it gets online - great, that was it.  If it still doesn't, collect a
     fresh debug log the same way (right-click tray -> "Collect debug log", or
     run C:\Program Files\WiFi Wizard\WiFiDebug.exe) and send it:
       - this time the trace should show "set packet filter" and then
         "eapol_rx" lines.  If you see "eapol_rx" but it still drops, we're on
         the last mile (key install); if you STILL see no "eapol_rx" after the
         filter is set, then this particular card really is doing WPA in its own
         firmware and keeping the frames - and I'll tell you straight that it
         needs its vendor driver for WPA (it would still work on an open/WEP
         network).


--------------------------------------------------------------------------------
 THE OTHER MACHINE (won't connect / only shows the list)
--------------------------------------------------------------------------------

  Install this build there too and try to connect, then send a debug log - the
  packet-filter fix may help it as well, and the log will show whether its
  connect even reaches the card.

  Everything from updates 6-11 is included (tray fix, WPA-status tooltip, the
  debug collector, the crash-trail logging).
================================================================================
