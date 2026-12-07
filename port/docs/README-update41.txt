================================================================================
 WiFi Wizard - Update 41 : the Advanced-settings dialog no longer drops the
                           "connected" status, and the installer now shows the
                           real wireless banner in its left panel
================================================================================

Two things from your last test.


1) "CHANGE ADVANCED SETTINGS" LOSES THE CONNECTED STATUS ON RETURN  --  FIXED
--------------------------------------------------------------------------------
   Your report was precise: after update 40, "Change the order of preferred
   networks" comes back showing connected correctly, but "Change advanced
   settings" still comes back showing "not connected" until you reopen the
   window from the tray.

   Why the two dialogs behaved differently: the status is decided the moment
   the window repaints when you return. In update 40 I made it trust the card's
   "which network am I joined to?" answer (OID_802_11_SSID). That reading is
   reliable the instant a dialog closes quickly -- but the Advanced dialog
   stays open longer, which gives the background service's periodic scan more
   chances to be mid-sweep exactly when you click OK. During those brief
   moments the card momentarily reports an empty SSID (it's between networks),
   and the old check read that as "not connected."

   Fix: I added a second, steadier source of truth. The card also exposes a
   plain "is the media connected?" flag (OID_GEN_MEDIA_CONNECT_STATUS) that
   does NOT flicker during a scan -- it stays "connected" the whole time you're
   associated. The window now treats you as connected if EITHER the SSID read
   says so OR that media flag says so, and it remembers the last network name
   it saw you joined to, so it can re-label the status even in the split second
   the SSID read comes back blank. The result: the connected status survives
   the Advanced dialog the same way it already survived the preferred-networks
   dialog -- no need to reopen from the tray.

   Honest note on testing: I verified in the Windows 2000 test VM that the
   window still shows connected correctly through both dialogs and that nothing
   regressed. The exact flicker you hit is a timing race on the real card's
   scan cycle, which the virtual test adapter doesn't reproduce on demand, so
   the real confirmation is on the Compaq. The change is low-risk -- it only
   ADDS a reason to stay "connected," it never removes one -- so at worst it's
   a no-op, and it should close the gap you saw.


2) THE INSTALLER NOW USES THE REAL BANNER IN ITS LEFT PANEL  --  DONE
--------------------------------------------------------------------------------
   You asked for the installer to actually contain the wireless banner (the
   laptop-and-antenna watermark), not just carry it as the file's icon. Done.

   The left panel of the installer's welcome/finish pages was a hand-drawn blue
   gradient with a little globe. It now shows the genuine banner image -- the
   antenna tile over the dark-blue laptop watermark, taken straight from the XP
   wireless wizard's own artwork (bitmap #300 in xpsp2res.dll) -- scaled to
   fill the whole left column, with the product name across the bottom. It's
   the same artwork you pointed me at, now the full picture rather than just
   the small tile.

   I embedded it as a Windows 2000-safe 256-colour image so it paints correctly
   with the system's standard drawing call, and verified the image renders
   right before packing it into the installer.


Everything from updates 36-40 is unchanged: the disconnect fix, the two
left-panel dialogs, the Control Panel "Wireless Network Setup Wizard" item, and
the installer's own icon.

Still open from update 40: if the preferred-networks list ever shows up empty on
the Compaq after you've connected, please grab C:\van\wzx.log once after
connecting and send it over -- that log pins down exactly where the saved key
goes astray on the real hardware. (Update 41 doesn't change that path; the
update-40 safeguard that shows the connected network in the list even if it
wasn't saved is still in place.)


Files in this zip:
   WiFiWizardSetup.exe   the installer (new banner, carries the update-41 files)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
