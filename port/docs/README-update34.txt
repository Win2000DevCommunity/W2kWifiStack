================================================================================
 WiFi Wizard - Update 34 : the service, with the tray double-click confirmed
================================================================================

This is update 33 (the "run as a service" change) plus the one thing you asked
me to make sure of: that clicking the tray icon actually opens the window.

THE TRAY DOUBLE-CLICK -> opens "Choose a wireless network"   -- FIXED + TESTED
--------------------------------------------------------------------------------
   You were right to ask. A service runs in the background session, so when it
   launches the window it has to aim it at YOUR desktop explicitly, or the window
   would start invisibly. I set that (lpDesktop = the interactive desktop) and
   then tested it in the Windows 2000 VM:

       - started the service,
       - double-clicked its tray icon,
       - the "Choose a wireless network" window opened, with the network list
         already filled in.

   So: double-click the tray icon -> the window opens, same as before. (The
   right-click menu's "Open" does the same thing.)


EVERYTHING ELSE IS UNCHANGED FROM UPDATE 33
--------------------------------------------------------------------------------
   - Runs as the service "WiFiWizardSvc" (auto-start at boot; NOT "wzcsvc", so it
     never clashes with the one Windows 2000 already has).
   - Keeps the Wi-Fi scan fresh in the background, so the list is ready instantly.
   - Auto-reconnects at boot to a saved network (update 32 password store).
   - Tray icon + XP balloons come from the service.
   - A manual "Disconnect" is respected (no instant reconnect); a fresh boot
     auto-connects.
   - Uninstaller stops + removes the service.


WHAT TO DO
--------------------------------------------------------------------------------
   Install on the Compaq. Check:
     1. the tray icon appears,
     2. double-click it -> the wireless window opens (list already there),
     3. after a restart, it reconnects to your saved network on its own.

   If anything's off, send  C:\van\wifisvc.log  as a plain .txt.

   Dell built-in card: unchanged (driver refuses association; use the USB adapter).
================================================================================
