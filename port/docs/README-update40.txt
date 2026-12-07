================================================================================
 WiFi Wizard - Update 40 : connection-status fix after the left-panel dialogs,
                           and the empty preferred-list
================================================================================

Two things from your testing.


1) CONNECTION STATUS GOES WRONG AFTER THE LEFT-PANEL DIALOGS  --  FIXED
--------------------------------------------------------------------------------
   You nailed the symptom exactly: close/reopen from the tray always shows
   "connected", but coming back from a left-panel dialog, the window sometimes
   showed "not connected" until you closed it and reopened from the tray.

   Cause: while the card is associated, we deliberately do NOT re-scan (scanning
   makes the radio leave the channel and would drop the link). So we re-read the
   card's *cached* network list -- and that cached list can be stale or empty and
   not contain the network you're actually joined to. The old code only marked
   you "connected" if it found the joined network in that list, so when the list
   was stale it wrongly fell back to "not connected". Reopening from the tray
   happened to catch a moment when the list was fresh, which is why that worked.

   Fix: the card's own "what SSID am I joined to?" answer is now the source of
   truth. If the card says it's associated, we report connected -- and if the
   joined network isn't in the cached scan list, we add it ourselves. So the
   status stays correct across the dialogs, with no need to reopen from the tray.


2) PREFERRED-NETWORKS LIST APPEARS EMPTY  --  partial fix + I need one log
--------------------------------------------------------------------------------
   I tried hard to reproduce this in the Windows 2000 VM: I connected to a
   secured (WPA) test network, typed the key, and opened "Change the order of
   preferred networks" -- and the network DID show up in the list. So the basic
   mechanism (saving the network you connect to) is working here, which means
   something about your hardware's connect path is routing the key differently
   than the VM does, and it isn't landing in the saved list.

   What I changed now: the dialog will no longer show an empty list while you're
   actually connected -- if the network you're joined to isn't already saved, it
   gets added to the list so you can at least see and manage it.

   To fix the real cause (so it's saved properly, with its key, every time), I
   need to see one log from the Compaq. After you connect to your network, grab:

        C:\van\wzx.log

   and send it to me. It records exactly how the key arrives and whether it got
   saved, which will tell me precisely where it's going astray on real hardware.


What to do: install update 40 and the status-after-dialogs problem should be
gone. For the preferred list, send me C:\van\wzx.log after connecting.

Everything from updates 36-39 (disconnect, the two dialogs, the Control Panel
item, the installer icon) is unchanged.


Files in this zip:
   WiFiWizardSetup.exe   the installer
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
