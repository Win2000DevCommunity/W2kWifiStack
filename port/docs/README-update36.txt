================================================================================
 WiFi Wizard - Update 36 : Disconnect actually disconnects now
                           (reverse-engineered from XP's own wzcsvc.dll)
================================================================================

You were right that it still wasn't working, and you were right to tell me to go
look at how XP really does it instead of guessing. I did exactly that -- I pulled
the disconnect code straight out of Windows XP's wzcsvc.dll -- and it showed the
bug immediately.


WHAT WAS WRONG
--------------------------------------------------------------------------------
   When you clicked Disconnect, my code did two things:
      1. told the card to disassociate, and
      2. cleared the "network I want" setting to EMPTY.

   Step 2 was the bug. On your card (and almost every Wi-Fi miniport), an EMPTY
   "desired network" does not mean "don't connect" -- it means "connect to ANY /
   the best network you can find." So the instant I cleared it, the card just
   re-joined the strongest network it knew, which was the one you'd just left.

   Your logs showed this exactly: every single Disconnect was immediately followed
   by the card reporting itself connected again (conn=1). It was never staying
   disconnected -- it was reconnecting in the same breath.


WHAT XP ACTUALLY DOES  (the reverse-engineering)
--------------------------------------------------------------------------------
   I disassembled XP's wzcsvc.dll (the service behind XP's "View Wireless
   Networks") using its debug symbols. XP has a dedicated function for exactly
   this, and its name alone gives the game away:

        DevioSetRandomSsid()

   Instead of clearing the desired network to empty, XP fills it with a 32-byte
   RANDOM name -- a network that does not exist. The card then goes hunting for
   that random network, can't find it (because it's not real), and so it sits
   there disconnected. It can't "helpfully" rejoin your real network, because as
   far as it's concerned you asked for a completely different one.

   That's the whole trick, and it's the opposite of what I was doing: XP sets a
   bogus name on purpose; I was clearing the name, which the card read as "pick
   anything." XP also resets the encryption setting at the same time to tear down
   the old key state. I replicated both steps precisely.


THE FIX
--------------------------------------------------------------------------------
   Disconnect now does what XP does:
      - disassociate from the current network, then
      - set the desired network to 32 random bytes (a name nothing will match), then
      - reset the encryption status.

   The card can no longer sneak back onto the network you just left. Reconnecting
   is unaffected -- when you pick your network again, that sets the real name back
   and connects normally (and your saved password is still remembered).


WHAT TO DO
--------------------------------------------------------------------------------
   Install update 36 on the Compaq (it replaces the files and restarts the
   service + tray). Then test the thing that was broken:

      1. Connect to your network.
      2. Click Disconnect  ->  it should now STAY disconnected (no auto-rejoin).
      3. Pick your network again  ->  should reconnect normally, no password re-type.
      4. (Optional) restart: it should auto-reconnect on its own at boot, as before.

   If you want to confirm what it did, C:\van\wzx.log will now show a line like:
      wlset_disconnect(u36): DISASSOC d1=... randSSID d2=... encRESET d3=...
   on each Disconnect (instead of the old "clear-SSID" line).

   Everything from update 35 (no reconnect crash, tray at boot, auto-reconnect)
   is unchanged and still in here.


Files in this zip:
   WiFiWizardSetup.exe   the installer (run this on the Compaq)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
