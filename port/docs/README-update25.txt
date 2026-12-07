================================================================================
 WiFi Wizard - Update 25 : reopen shows "Connected", tray names the network,
                           + a fix to try on the Dell
================================================================================

The Compaq is fully working - connected, tray icon correct, Google works.
This update polishes the two display things you flagged and takes a real shot at
the Dell, based on exactly what each machine's log showed.


1) REOPEN SHOWING "AUTOMATIC" (Compaq)

   When you close the window and reopen it from the tray, it's a BRAND-NEW program
   that doesn't yet know what you're connected to, so it showed the row as
   "Automatic" even though the card is connected (your tray icon correctly showed
   connected - good).

   FIX: on open, the window now ASKS the card what it's currently connected to
   (the same OID the tray uses) and marks that row "Connected" right away. So a
   reopen shows "Connected", matching reality and the tray.


2) TRAY ICON NOW NAMES THE NETWORK (XP-style)

   - Hover tooltip now shows:  "Wireless Network Connection<newline><SSID> - Connected"
   - And the moment you connect, it pops a balloon:  "Connected to <SSID>"
   just like XP. (I verified the balloon data block is exactly the size Windows 2000
   expects - 936 bytes - so it won't disturb the icon that's already working.)


3) THE DELL N5050 - I FOUND THE EXACT ERROR

   Your Dell log finally showed it. We set everything right (WPA2/AES), then tell the
   card to join the network - and the card's driver answers with error 0xC0010016,
   which is NDIS_STATUS_NOT_ACCEPTED: "I won't accept that right now." It did this on
   BOTH "Windows 2000" and TLink01_AC, so it's the card, not the network.

   This is a known quirk of some cards (the Dell Wireless 1702's driver): they won't
   accept a new network until you RESET their wireless state first. Windows XP's
   service always does this ("disassociate, then associate"); we weren't.

   FIX: we now disassociate (reset) the card right before joining, exactly like XP.
   This is the standard remedy for 0xC0010016. It's harmless to the Compaq (which is
   idle at that point anyway).

   PLEASE test the Dell again with this build and send  C:\van\wlset-live.log. If the
   SSID-set now succeeds, you'll see the handshake start (eapol_rx lines) instead of
   the 0xC0010016 error. If it STILL says 0xC0010016, that card needs a deeper
   card-specific step and I'll chase it with that log.


WHAT I TESTED IN THE VM (as you asked)
--------------------------------------------------------------------------------
   I booted Windows 2000 in my VM, loaded this build's window + engine, and confirmed
   they run, scan (found 5 networks), and draw the list with NO crash - so these
   changes don't disturb the working path. The actual "close and reopen while
   connected" and the balloon are things my VM's test rig can't stage (it has no real
   radio and auto-closes the window), so those are the parts for you to confirm on
   the Compaq - but the reopen fix reuses the exact connection check that already
   works there.


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install on both machines, restart.
   2. Compaq: connect, watch for the "Connected to <SSID>" balloon; close + reopen
      the window - it should now say "Connected", not "Automatic".
   3. Dell: try to connect and send  C:\van\wlset-live.log  (see #3 above).

   Everything from updates 12-24 is included.
================================================================================
