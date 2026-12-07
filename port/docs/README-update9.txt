================================================================================
 WiFi Wizard - Update 9 : tray icon on real hardware + visible WPA status
================================================================================

Two fixes, from the real-machine testing:

  1. The tray icon now actually appears on real hardware (and reopens the window).
  2. The tray now SHOWS the WPA handshake status, so "connects but no internet"
     stops being a black box - you can see whether the security handshake is
     succeeding, stuck, or failing.


--------------------------------------------------------------------------------
 1. TRAY ICON: "it never launched" on the real machine  (FIXED - root cause)
--------------------------------------------------------------------------------

  Root cause: WiFiTray decided whether to show its icon by opening the *virtual*
  test driver's control device (\\.\VWIFI).  That device only exists in the
  software test VM.  On a real Windows 2000 machine with a real wireless card
  there is no \\.\VWIFI, so WiFiTray concluded "no adapter" and REMOVED its own
  icon - which is exactly why it never appeared for you.

  Fixed:
    - On real hardware the tray now reads the wlset helper (\\.\WLSET), which is
      bound to your real card, to get the connection/handshake state.
    - The icon is now ALWAYS shown while the tray is running - it never removes
      itself - so a double-click can always open "Choose a wireless network".
    - If two copies would start (the installer launches it AND it auto-starts at
      logon), the second now bows out, so you never get two icons.

  After installing, the tray icon is in the notification area; double-click it to
  open the wireless window (verified live).


--------------------------------------------------------------------------------
 2. "CONNECTS BUT NO INTERNET": now visible, and here is what your log shows
--------------------------------------------------------------------------------

  Your `ipconfig /all` output is the key.  One reading showed:

        IP Address. . . . . . : 0.0.0.0
        DHCP Server . . . . . : 192.168.1.1      <-- your router ANSWERED DHCP

  and the others showed 169.254.x (APIPA) and "Media State: Cable Disconnected".

  Read together, that means: the wireless link comes up and DHCP packets DO
  reach your router (it even replied - that's the 192.168.1.1), but the link
  then DROPS before the address is finished, so Windows falls back to the
  169.254 APIPA address and there is no internet.  In other words the problem is
  not DHCP timing - it is that the WPA connection is NOT STAYING UP.

  The most likely reason: your "802.11n USB Wireless LAN Card" runs its OWN WPA
  handshake in firmware, which fights with the handshake wlset runs in software.
  One of them completes, data flows for a second (hence the DHCP reply), then
  the association is torn down.

  TO SEE EXACTLY WHAT IS HAPPENING (this update makes it visible):

    After you click Connect, HOVER the mouse over the tray icon.  The tooltip
    now reads one of:

      "Connected"                      -> the WPA handshake completed and held.
                                          If you still have no internet here,
                                          it's purely DHCP - run `ipconfig /renew`.
      "Checking network key..."        -> the handshake is running / never
                                          finishing (card likely not handing the
                                          security frames to the software).
      "Wrong key or security type"     -> the handshake was rejected (wrong
                                          passphrase, or WEP-vs-WPA mismatch).
      "Not connected"                  -> the link is down / dropped.

    Please tell me which of those the tooltip shows a few seconds after you
    connect.  That single word tells me whether to fix the handshake handling,
    the security-type classification, or the DHCP step - instead of guessing.

  ALSO please confirm: is your network actually WPA/WPA2, or WEP?  (The key
  dialog's "40/104-bit" line is a WEP hint, and if your network is really WPA2
  but is being treated as WEP, that alone would explain the drop.)

  NOTE: none of this can be reproduced in the software-only test VM - it has no
  radio and no network behind the virtual adapter at all - so the fix for your
  card is driven by what the tooltip (and your WEP/WPA2 answer) report from the
  real machine.


--------------------------------------------------------------------------------
 3. INSTALL
--------------------------------------------------------------------------------

  Run WiFiWizardSetup.exe.  Restarting when asked is cleanest (it loads the
  helper and auto-starts the tray), but the tray also starts right after install.
  Everything from updates 6-8 is included.  Uninstall from Add/Remove Programs.
================================================================================
