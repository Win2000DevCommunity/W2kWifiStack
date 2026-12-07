================================================================================
 WiFi Wizard - Update 14 : the handshake actually completes now + tray fix
================================================================================

Two things in this build: the real reason the WPA/TKIP handshake kept looping
(so no internet), and a proper fix + diagnostics for the missing tray icon.


================================================================================
 1) WHY "GOOGLE DIDN'T WORK" - the handshake was looping on a tiny header byte
================================================================================

Your update-13 log showed real progress: the TKIP code was running (the reply
grew to 0x7b bytes, built with the WPA vendor info element and signed with the
WPA/TKIP MIC). But it STILL looped - the AP kept resending its first message
and never accepted our reply:

    [wlset] eapol_rx len=0x63 ki=0x0089      <- AP's msg 1 (WPA/TKIP)
    [wlset] send_eapol len=0x7b              <- our msg 2 ... ignored
    [wlset] eapol_rx len=0x63 ki=0x0089      <- AP resends msg 1
    ( ...repeats ~40 times, never "HANDSHAKE COMPLETE" )

THE ROOT CAUSE (a real bug, found - not worked around)

  Every EAPOL-Key frame starts with a one-byte "descriptor type" field:
  254 for WPA, 2 for WPA2/RSN.  My reply was leaving that byte 0.

  A real access point validates that byte and DROPS any key frame whose
  descriptor type isn't 254 or 2 - BEFORE it even checks the signature.  So
  our otherwise-correct msg 2 was thrown away as malformed, the AP resent
  msg 1, and round and round it went.

  This was invisible in my test setup because the virtual AP there didn't
  validate that byte - the exact same "works in the VM, fails on the real
  router" trap as the earlier packet-filter bug.  I've now made the test AP
  strict about it, and added that case to the automated handshake test so it
  can't regress.

THE FIX

  The supplicant now echoes the descriptor type from the AP's own frame into
  every reply (msg 2, msg 4, and the group-key reply).  With that one byte
  correct, the AP accepts msg 2 and the 4-way handshake can complete.

  Validated end to end against a reference AP for WPA/TKIP and WPA2/CCMP,
  including the group-key handshake - all green.

  On your 802.11n-USB machine, connecting to "Windows 2000" should now reach:

      [wlset] *** 4-WAY HANDSHAKE COMPLETE ***
      [wlset] group key installed

  and then DHCP should get a real IP and bing.com should load in IE6.


================================================================================
 2) THE TRAY ICON - fixed, and now self-logging
================================================================================

You were right that the debug log should cover the tray.  It now does, and in
the process I found the most likely reason it never appeared on that machine:

  WHY IT WAS MISSING

    Programs that auto-start at logon (the tray is one) often start BEFORE the
    Windows taskbar/notification area is ready.  When that happens the call
    that adds the icon fails - and the old tray gave up after one try and never
    tried again, so the icon was lost for the whole session.  (On a machine
    where the taskbar happens to be ready in time, it worked - which is why it
    showed on one PC but not the other.)

  THE FIX

    The tray now:
      - only considers the icon "added" when the add actually SUCCEEDS, and
        keeps retrying until it does;
      - listens for the system "TaskbarCreated" signal and re-adds the icon
        whenever Explorer (re)starts the taskbar - the standard, correct way.

  NEW DIAGNOSTICS

    - The tray writes its own log to C:\van\tray.log (every startup step and
      each icon-add attempt + result).
    - WiFiDebug now has a section [4] "WiFi tray icon" that reports whether the
      tray is running right now, whether it's registered to auto-start, and
      dumps that tray.log.  So if it's STILL missing, that section will say
      exactly why (never started / not registered / add failing / crashed).


--------------------------------------------------------------------------------
 WHAT TO DO
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe and let it RESTART when it asks.

  2. After the reboot, look for the tray icon and open "Choose a wireless
     network", connect to "Windows 2000".  Give it ~10 seconds.

  3. If internet works - that was it.  If anything's still off (no icon, or
     still no internet), collect a fresh log:
        Start > Run >  C:\Program Files\WiFi Wizard\WiFiDebug.exe
     and send C:\WiFiDebug.txt.  This build's log now shows, in order:
       [1] the handshake (should end in HANDSHAKE COMPLETE + group key),
       [2] the UI log (now tagged build=u14 so we can confirm the update took),
       [4] the tray section (running? registered? its own startup trail).

  Note: do open the wireless window at least once BEFORE collecting the log,
  so section [2] has something in it (last time it was collected first).

  Everything from updates 6-13 is included (packet-filter fix, version-aware
  WPA/TKIP + WPA2/CCMP handshake, debug collector, crash-trail logging).
================================================================================
