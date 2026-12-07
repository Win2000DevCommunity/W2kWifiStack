================================================================================
 WiFi Wizard - Update 19 : survive disabling/re-enabling the adapter
================================================================================

You nailed the start-up crash: disabling the Wi-Fi adapter and re-enabling it
while the app is running.  When the adapter is disabled, Windows tears down
wlset's connection to it - but wlset still had work in flight (a received frame
being processed, a reply being sent) that then used the now-dead connection and
bugchecked.

FIXED in this build:

  - When the adapter goes away, wlset now stops its send / receive / key-install
    paths FIRST and clears its state, so nothing touches the dead connection.
  - Every send, key-install and received frame is guarded: if the adapter isn't
    bound, it's dropped instead of crashing.
  - Re-enabling the adapter starts from a clean slate.

  So you can disable/enable the adapter (or let Windows do it) without the crash.
  The safe install-once behaviour from update 18 is unchanged.


--------------------------------------------------------------------------------
 STILL OPEN: getting online
--------------------------------------------------------------------------------

  Your phone's WPA2 hotspot (TLink01_AC) couldn't connect - and that's the clean
  single-cipher case that SHOULD work, so I want to see exactly where it stops.

  I could NOT open your last .zip here: it was saved with "best"/PPMd compression,
  which the tools in my environment can't read.  Please send the log one of these
  ways instead:
    - drag the file  C:\van\wlset-live.log  straight into the chat (as a .log/.txt), OR
    - zip it with NORMAL compression (not "best"/"ultra"), OR
    - run  C:\Program Files\WiFi Wizard\WiFiDebug.exe  and send C:\WiFiDebug.txt
      (that one is plain text).

  From the TLink01_AC attempt I specifically need to see whether the trace shows
  the handshake starting (eapol_rx), completing (4-WAY HANDSHAKE COMPLETE), and
  what the ipconfig section says (did DHCP get an IP, or is it 0.0.0.0 / 169.254).
  That tells me whether it's the handshake, the key, or DHCP.

  Everything from updates 12-18 is included.
================================================================================
