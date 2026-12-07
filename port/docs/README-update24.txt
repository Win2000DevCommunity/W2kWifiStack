================================================================================
 WiFi Wizard - Update 24 : the tray icon + "Connected" now survive, two fixes
================================================================================

THE INTERNET WORKS on your Compaq 802.11n - and your logs show exactly why: a
clean WPA2/AES 4-way handshake completing ("*** 4-WAY HANDSHAKE COMPLETE ***",
then group key installed). That's the whole stack working end to end.

Your logs also told me precisely why the two leftover things were happening, and
both are fixed here.


1) THE TRAY ICON WAS STUCK ON "DISCONNECTED"

   Your tray.log said  "WiFiTray build=u15"  - the OLD tray. The new tray from
   update 23 NEVER got installed: WiFiTray.exe is always running (it's the
   resident icon), and Windows won't let the installer overwrite a file that's in
   use. So the window updated, but the tray stayed the old version.

   FIX: the installer now CLOSES the running tray first, then copies the new one,
   then restarts it. Combined with update 23's change (the icon follows the card's
   real association, not just our handshake latch), the tray icon will now switch
   to "connected" when you're connected - matching the window.

2) REFRESH REVERTING THE ROW TO "AUTOMATIC"

   Good news first: update 23 already stopped Refresh from DROPPING the link - your
   log shows "[associated -> keep link, no scan]" and the connection stays up. What
   remained was only the DISPLAY: when the window rebuilds its list on Refresh, it
   loses the "Connected" mark, and the code that re-applies it was keyed off a value
   that gets wiped every second - so it never re-fired.

   FIX: the connected network's name is now remembered properly, and the "Connected"
   mark is re-applied about once a second while the card is still associated. So the
   row stays "Connected" across Refresh instead of flipping to "Automatic".


THE DELL N5050 - WHY IT WON'T CONNECT (and what I need)
--------------------------------------------------------------------------------
   Good: the Dell's card (Dell Wireless 1702) SCANS fine - it found 6 networks, and
   the connect even set everything correctly (auth=WPA2, enc=AES).

   The problem: after we tell the card to join "Windows 2000", the card does
   NOTHING - no handshake, no connect, no error (the kernel trace just stops after
   the SSID is set). The Compaq, on the very same network, reacts immediately. So
   this is a difference in how the Dell's card starts an association, not the
   network or the key.

   To pin it down, one quick test would help a lot: on the DELL, try connecting to
   your phone hotspot  TLink01_AC  (WPA2-only), and send me its  C:\van\wzx.log.
     - If TLink also does nothing -> the Dell's card needs a different way to start
       the association, and I'll add that.
     - If TLink connects -> it's specifically the mixed "Windows 2000" AP, and we
       just use WPA2-only on the Dell.
   (If the Dell has a Wi-Fi switch or an Fn key for wireless, it's already on since
   scanning works - so that's not it.)


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install this update on BOTH machines (it RESTARTS the tray, so the tray fix
      takes effect without even needing a reboot).
   2. Compaq: connect as before - the tray icon should now show connected, and
      Refresh should keep the row "Connected".
   3. Dell: try TLink01_AC and send  C:\van\wzx.log  (see above).

   Everything from updates 12-23 is included.
================================================================================
