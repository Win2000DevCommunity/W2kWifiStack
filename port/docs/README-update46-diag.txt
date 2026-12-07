================================================================================
 WiFi Wizard - Update 46 : what's left, and one diagnostic to pin it
================================================================================

WHERE WE ARE (your u45 log confirmed it)
--------------------------------------------------------------------------------
   - u45 WORKED: the service no longer breaks the connection. Your log shows
     "[media up -> keep link, no scan]" -- it now leaves the radio alone during
     the handshake, exactly as intended.

   - What's left is NOT the service and NOT our software's timing anymore. It's
     the handshake itself on THIS Dell card. Your kernel trace shows the router
     send handshake message 1, we answer with message 2, and then the router
     just sends message 1 AGAIN -- up to six times -- and never moves on. When a
     router keeps repeating message 1 like that, it means it is NOT accepting
     our message 2. Then it gives up and the card drops.

   The exact same handshake code connects fine on your Compaq's card. So this is
   specific to the Dell's wireless adapter.


WHY I NEED ONE NUMBER FROM THE HARDWARE
--------------------------------------------------------------------------------
   The router checks message 2 with a signature (a "MIC") that is computed partly
   from your Wi-Fi card's own MAC address. We build that signature using the MAC
   the card REPORTS to us. If this particular card transmits using a DIFFERENT
   MAC than the one it reports, every message 2 will fail that check -- which is
   exactly the pattern in your trace -- and I cannot see that from my test VM
   (its virtual card doesn't do a real handshake).

   This build adds one line to the kernel log so we can check it directly.


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install this WiFiWizardSetup.exe and reboot.
   2. Try to connect (let it try for ~20-30 seconds).
   3. Send me TWO things:
        a) C:\van\wlset-live.log   -- it will now contain a line like
             [wlset] diag sta=XX:XX:XX:XX:XX:XX qb=0x6 ap=.. snonce0=..
        b) The adapter's MAC from a command prompt:  ipconfig /all
           (look for the wireless adapter's "Physical Address")

   If the "sta=" in the log does NOT match the Physical Address from ipconfig,
   that's the bug and it's fixable -- I'll make the handshake use the real MAC.
   If they DO match, the problem is elsewhere (the card not actually putting our
   message 2 on the air) and the log's new nonce/MIC lines tell me that instead.


HONEST NOTE
--------------------------------------------------------------------------------
   This Dell card is fighting us in a way the Compaq's card didn't -- it refuses
   the normal "set network name" command and now its handshake is being rejected.
   I'm not giving up on it, but it genuinely needs this one measurement from the
   real hardware, because the behaviour doesn't exist in any VM. Your Compaq
   setup is unaffected and still works.


Files in this zip:
   WiFiWizardSetup.exe   full installer (updates 36-46) with the diagnostic driver
   wlset.sys             the diagnostic kernel driver (also inside the installer)
   wifisvc.exe           headless service   (unchanged from u45)
   wifitray.exe          tray icon          (unchanged from u45)
   vwifi.sys             virtual adapter -- test VM only, NOT the Dell
   README.txt            this file
================================================================================
