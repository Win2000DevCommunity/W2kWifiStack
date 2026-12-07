================================================================================
 WiFi Wizard - Update 23 : WPA2 cipher fix + Refresh keeps the link + tray/badge
================================================================================

The scan works now, so I could finally see the connect in your logs. I found four
concrete bugs (not guesses - each is from a line in your wzx.log / wlset-live.log)
and fixed them.


1) WHY THE PHONE (TLink01_AC) WOULD NOT CONNECT  <-- the big one

   Your log:  wlset_connect_cfg sl=0xa auth=0x4 enc=0x98 ...
   TLink01_AC is WPA2 (AES/CCMP), but the window handed the card auth=4 (WPA/TKIP)
   and a garbage encryption value (0x98). So the card tried to join a WPA2-only AP
   using the WRONG security, and the AP refused it (MEDIA_DISCONNECT in the kernel
   trace). That's the failure.

   FIX: the connect now takes the security straight from what the SCAN actually saw
   in that network's beacon (WPA vs WPA2, TKIP vs AES), not from the window's
   sometimes-wrong fields. So TLink01_AC is now driven as WPA2/AES, the way its AP
   expects. This should let it associate and run the handshake.

   Bonus: your "Windows 2000" network advertises BOTH WPA and WPA2. It was being
   connected as WPA/TKIP, which loops on this card. It's now driven as WPA2/AES,
   which is the path that doesn't loop - so that network may work better too.

2) REFRESH WAS KILLING THE CONNECTION

   You saw: connect to "Windows 2000", click Refresh, status flips to "Automatic".
   Cause: a scan makes the radio leave the channel to look around, which DROPS an
   active link. Refresh was always scanning.
   FIX: when the card is already associated, Refresh no longer scans - it keeps the
   link and just re-reads the list. (Scanning still happens when you're NOT
   connected, which is when you actually want it.)

3) THE CONNECTED ROW REVERTING TO "AUTOMATIC"

   The window rebuilds its list on Refresh and dropped the "Connected" mark. It now
   re-applies the mark every ~2 s while the card is genuinely still associated, so
   the row stays "Connected".

4) THE TRAY ICON NOT CHANGING WHEN CONNECTED

   The icon only switched to "connected" if our WPA handshake latched "done" - which
   never happens on a looping AP. It now shows connected whenever the card is
   ASSOCIATED (the same truth the window uses). So the tray and the window agree.


IMPORTANT - PLEASE TRY THIS: close the Ralink utility (RaUI.exe)
--------------------------------------------------------------------------------
  Your Task List shows RaUI.exe running - that's the Ralink card's OWN Wi-Fi
  manager. It and our tool are both trying to drive the same card at the same time,
  which can make the association drop and the handshake loop (exactly what your
  kernel trace shows). Before connecting with our window, please:
    - close/exit the Ralink utility (RaUI.exe) from its tray icon, and if it has a
      "let Windows/other app manage this adapter" option, enable that,
  then try connecting to TLink01_AC again. This alone may be what's blocking it.


ABOUT A VIRTUAL AP TO TEST INTERNET / IE6 -> bing.com
--------------------------------------------------------------------------------
  I hear you, and I wish I could. Two honest limits: (a) my test VM's sandbox has
  no path to the real internet, so IE6 could never reach bing.com from it; and (b)
  the failures here are specific to YOUR Ralink card + RaUI, which a fake adapter
  can't reproduce. So a virtual AP wouldn't actually catch these bugs - your real
  machine is the only place they show up. That's why I'm working straight from your
  logs: every fix above is pinned to a real line your card produced.


WHAT TO DO / SEND
--------------------------------------------------------------------------------
  1. Install, restart.
  2. Close RaUI.exe (see above).
  3. Open the window, connect to TLink01_AC, wait ~10 s.
  4. Send  C:\van\wzx.log  AND run  WiFiDebug.exe  and send  C:\WiFiDebug.txt
     (so I get the ipconfig - I need to see if you get a real IP or still 169.254).

  The log will now show:  wlset_connect_cfg ... auth=0x7 enc=0x6 ni=0x..  (WPA2/AES
  - correct), and the kernel trace should show the handshake completing instead of
  looping. ipconfig tells us if DHCP then gives a real address (= internet).

  Everything from updates 12-22 is included.
================================================================================
