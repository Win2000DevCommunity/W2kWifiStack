================================================================================
 WiFi Wizard - Update 13 : WPA/TKIP support (the "Windows 2000" network)
================================================================================

Update 12 cracked the real-card problem: your debug log showed the packet
filter going in and EAPOL finally flowing.  But it then revealed the LAST
mile, and this build fixes it.

WHAT YOUR update-12 LOG SHOWED

    [wlset] set packet filter (0x0F) st=0x00000000   <- the fix from update 12
    [wlset] eapol_rx len=0x63 ki=0x0089              <- EAPOL now arriving!
    [wlset] send_eapol len=0x79                       <- we answered
    [wlset] eapol_rx len=0x63 ki=0x0089               <- ...but it just
    [wlset] send_eapol len=0x79                            repeats, ~40 times

So the handshake was finally RUNNING, but looping: the AP kept resending its
first message and never accepted our reply.

THE ROOT CAUSE (a real bug, found - not worked around)

  That "ki=0x0089" is the tell.  The bottom 3 bits of the key-info field are
  the EAPOL-Key "descriptor version", and 0x089 means VERSION 1.

    - Version 1 = WPA / TKIP.  The message authenticity code (MIC) is computed
      with HMAC-MD5, and the key data is obfuscated with RC4.
    - Version 2 = WPA2 / CCMP.  MIC is HMAC-SHA1, key data is AES key-wrap.

  My supplicant only implemented version 2 (WPA2/CCMP).  So against your
  "Windows 2000" network - which is WPA/TKIP - it computed the reply's MIC with
  the wrong algorithm (SHA1 instead of MD5).  The AP saw a bad MIC, discarded
  our reply, and resent its first message.  Forever.  That is the loop.

  (Your other network, Ooredoo691E14, is WPA2/AES - version 2 - which is why
  that path already worked.)

THE FIX

  wlset now reads the descriptor version out of each EAPOL-Key frame and does
  the right crypto for it:

    - Version 1 (WPA/TKIP):  HMAC-MD5 MIC, RC4 key-data, a 256-bit TKIP key
      (encryption key + the two Michael MIC keys, in the byte order NDIS wants),
      and it also handles the separate "group key" handshake that TKIP does
      after the 4-way to hand over the broadcast key.
    - Version 2 (WPA2/CCMP):  unchanged - exactly as before.

  All of the new WPA/TKIP crypto (MD5, HMAC-MD5, RC4) was validated against the
  published test vectors, and the whole handshake was validated end to end
  against a reference access point - both WPA/TKIP and WPA2/CCMP, including the
  group-key handshake - so the keys that come out are provably correct and the
  WPA2 path did not regress.


--------------------------------------------------------------------------------
 WHAT TO DO ON THE 802.11n-USB MACHINE
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe and let it RESTART when it asks.

  2. Open "Choose a wireless network" and connect to "Windows 2000" as usual.

  3. This time the trace should no longer loop.  Expect to see, after the
     eapol_rx lines:

        [wlset] *** 4-WAY HANDSHAKE COMPLETE ***
        [wlset] group key installed

     and then DHCP should get a real IP (not 169.254.x.x), and the internet /
     bing.com should work in IE6.

  4. If it still doesn't go green, grab a fresh debug log the same way
     (right-click the tray icon -> "Collect debug log") and send it.  The trace
     now logs the handshake version and each key install, so the log will show
     exactly where it stands.


--------------------------------------------------------------------------------
 A FASTER WAY TO CONFIRM, IF YOU WANT ONE
--------------------------------------------------------------------------------

  Your Ooredoo691E14 network is WPA2/AES, which already worked in update 12.  If
  you connect to THAT one and it gets online, that confirms the whole stack end
  to end on that machine - handy to know the card, driver and DHCP are all fine,
  independently of the TKIP fix.  (Not required - just a quick sanity check.)

  Likewise, if "Windows 2000" is your own hotspot and you have the option,
  switching it to WPA2/AES would use the already-proven path.  But you should
  not NEED to - WPA/TKIP is exactly what this build adds.


--------------------------------------------------------------------------------
 THE OTHER MACHINE (tray works, won't connect / only shows the list)
--------------------------------------------------------------------------------

  Install this build there too, try to connect, and send a debug log.  The
  version-aware handshake may be what it needed as well; either way the log now
  shows the descriptor version and will tell us what that card's AP is speaking.

  Everything from updates 6-12 is included (packet-filter fix, tray fix, the
  WPA status tooltip, the debug collector, the crash-trail logging).
================================================================================
