================================================================================
 WiFi Wizard - Update 44 : the tray icon is back, and the service can now
                           actually establish the connection (not just the wizard)
================================================================================

First, the good news your logs confirmed: update 43 fixed the real problem. The
service now starts headless at boot, writes its banner to the log, reports
RUNNING -- no more Error 1053, no more empty log. That part is solved.

Update 43 then exposed two things, and this update fixes both.


1) THE TRAY ICON DISAPPEARED  --  FIXED
--------------------------------------------------------------------------------
   When I split the program in two (headless wifisvc.exe for the service,
   wifitray.exe for the icon), the Run key that launches the icon at logon was
   still pointing at the OLD name, wifisvc.exe. That used to be the tray; now
   it's the headless service, so at logon Windows launched it, it found no
   service to talk to, and it just exited -- no icon. Your log shows exactly
   that: "StartServiceCtrlDispatcher failed ... (headless -> exit)".

   Two-part fix:
   - The full installer now rewrites that Run key to wifitray.exe.
   - As a safety net, if wifisvc.exe is ever started as a normal program again
     (a stale Run key, or if you hand-copied just the one file), it now launches
     wifitray.exe itself instead of silently exiting. So the icon comes back
     either way.

   IMPORTANT: run the full WiFiWizardSetup.exe for this one (not a file swap),
   so the Run key gets corrected. And wifisvc.exe + wifitray.exe are a pair now
   -- they must sit in the same folder.


2) IT CONNECTS VIA THE WIZARD BUT THE SERVICE COULDN'T  --  FIXED
--------------------------------------------------------------------------------
   Your card (a Dell Wireless adapter) refuses the normal "set SSID" command --
   the kernel trace shows it answering NOT_ACCEPTED (0xC0010016) every time. The
   wizard already knew how to cope: when "set SSID" is refused, it associates by
   the access point's MAC address (BSSID) instead, resets the card, and retries.
   That's why connecting through the wizard worked.

   The background service did NOT have that fallback -- it only knew the plain
   "set SSID", which your card rejects, so once the service (rather than the
   wizard) was the one trying to reconnect after a reboot, it could never get
   there. I gave the service the exact same BSSID fallback the wizard uses, so
   the two now connect the same way.

   I also made the auto-reconnect gentler. It was retrying every ~20 seconds,
   and because each retry disconnects and re-arms the WPA handshake, it kept
   tearing down a connection that was still forming -- the "connects then drops,
   over and over" you can see in the trace. It now waits longer between tries so
   a handshake has time to finish and the link can settle.


HONEST STATUS
--------------------------------------------------------------------------------
   The VM can't reproduce your card's "set SSID refused" behaviour (its test
   adapter accepts it), so I can't show you the connect fix working on identical
   hardware -- but it's a direct copy of the fallback your wizard already uses
   successfully on this exact card, now in the service too. Your card's WPA
   handshake has been a bit flaky throughout (even the wizard sometimes reports
   "not connected"); this brings the service up to parity with the wizard and
   stops the service from fighting it.

   After installing: reboot, and you should see the tray icon again and, once
   the card settles, a connection. If it still won't hold the link, grab
   C:\van\wlset-live.log (the kernel handshake trace) right after it tries --
   that shows whether the 4-way handshake is completing or the card is dropping
   on its own, which is the next thing to chase.


Files in this zip:
   WiFiWizardSetup.exe   the full installer (updates 36-44) -- use this one
   wifisvc.exe           headless service   (pair: keep beside wifitray.exe)
   wifitray.exe          the tray icon      (pair: keep beside wifisvc.exe)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Dell
   README.txt            this file
================================================================================
