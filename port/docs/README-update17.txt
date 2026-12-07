================================================================================
 WiFi Wizard - Update 17 : keep the key in sync when the AP re-keys
================================================================================

Your update-16 logs were great news - TWO things are now fixed:

  * NO MORE BLUE SCREEN.  The settle-pause did it; the kernel log shows the full
    handshake completing and the keys installing, no crash.
  * THE TRAY ICON WORKS.  tray.log shows "NIM_ADD ok" - exactly the fix landing.

What's left is the internet, and your logs show why.

WHAT THE LOGS SHOW

  Your "Windows 2000" network is a MIXED WPA/WPA2 access point - the UI sees its
  auth flip between WPA (TKIP) and WPA2 (AES), and the kernel log shows the AP
  running BOTH a TKIP and a CCMP handshake.  On a mixed AP the card keeps
  re-associating, and each time, the AP runs a FRESH 4-way handshake with a new
  random number (ANonce), which means a brand-new key each time.

THE BUG I FOUND (and fixed)

  wlset installed the key from the FIRST handshake and then, on every re-key,
  kept the old one.  So after the first re-association the card's key and the
  AP's key were different - the link could never carry data, DHCP never
  finished, and it looped.  That's why it said "connected" for a moment and then
  forgot it (it really did drop), and why google never loaded.

  Now wlset re-installs the key on EVERY handshake (whenever the AP picks a new
  ANonce), so the two stay in sync across re-keys.  Validated in the VM: a second
  handshake with a new ANonce now re-installs correctly.


--------------------------------------------------------------------------------
 WHAT TO DO
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe, let it RESTART, connect to "Windows 2000".

  2. If it gets online - great.  If it's better but still flaky, that's the
     mixed-mode AP fighting us, and you have two clean options:

     EASIEST, and a great end-to-end test:
       Connect to your "Ooredoo691E14" network instead - it's WPA2/AES (the
       path I've proven works perfectly in the VM).  If that one gets you online,
       it confirms the whole stack is good and the only trouble is the mixed AP.

     IF "Windows 2000" IS YOUR OWN HOTSPOT:
       Set it to WPA2-only (AES/CCMP), not "WPA/WPA2 mixed".  That removes the
       TKIP/CCMP thrashing entirely and uses the proven path.

  3. Either way, if you want me to keep chasing the mixed TKIP path, send a fresh
     C:\van\wlset-live.log after a "Windows 2000" attempt - the log now marks
     ">>> AP re-keyed (new ANonce) - re-installing <<<" so I can see the re-key
     loop settle (or not).


--------------------------------------------------------------------------------
 THE "OPEN NETWORK EXITS WITHOUT CONNECTING"
--------------------------------------------------------------------------------

  That's a separate path (no handshake at all for an open network).  To fix it I
  need to see it: try connecting to the open network, then run
     C:\Program Files\WiFi Wizard\WiFiDebug.exe
  and send C:\WiFiDebug.txt - section [2] will show how far the connect got.

  Everything from updates 12-16 is included (packet-filter, WPA/TKIP + descriptor
  fixes, the BSOD settle-pause, the tray that mirrors the kernel trace to disk).
================================================================================
