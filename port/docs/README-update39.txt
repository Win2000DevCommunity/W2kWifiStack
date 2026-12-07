================================================================================
 WiFi Wizard - Update 39 : the installer (WiFiWizardSetup.exe) now has the
                           wireless icon
================================================================================

You wanted the installer itself to carry the wireless icon instead of the plain
generic one it had. Done -- and I used the exact icon you pointed at: the
antenna-in-a-white-tile from the Wireless Network Setup Wizard's own banner.


WHAT CHANGED
--------------------------------------------------------------------------------
   WiFiWizardSetup.exe had no icon of its own, so Explorer showed the blank
   default program icon. It now shows the wireless "broadcast antenna" tile --
   the silver antenna with the signal arcs on the dark tile, taken straight from
   the wizard's welcome banner (bitmap #300 in xpsp2res.dll). It's embedded at
   three sizes (16, 32, 48) so it looks right whether you view the file as a
   small icon, a large icon, or a tile.


HOW I VERIFIED IT
--------------------------------------------------------------------------------
   I extracted the icon back out of the finished WiFiWizardSetup.exe and
   rendered all three sizes to be sure it embedded cleanly and looks right. It's
   stored as a normal program icon (icon group #1, 8-bit -- the Windows 2000-safe
   format), which is the same standard icon that Explorer loads for every .exe,
   so it will show on the Compaq.


Nothing else changed -- this update is only the installer's icon. The disconnect
fix (36), the two left-panel dialogs (37), and the Control Panel "Wireless
Network Setup Wizard" item (38) are all still in here.


Files in this zip:
   WiFiWizardSetup.exe   the installer, now with the wireless icon
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
