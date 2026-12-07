================================================================================
 WiFi Wizard - Update 33 : now a real Windows SERVICE
                           (scans before you open the window, like XP's wzcsvc)
================================================================================

WHAT YOU ASKED FOR
--------------------------------------------------------------------------------
   "make the tray app a custom service, not a simple process, so the scan happens
    before I launch the GUI and the balloons appear before the GUI launches --
    and give the service a different name so it doesn't clash with the wzcsvc
    that Windows 2000 already has. Auto-reconnect at boot too."

   Done, all of it.


WHAT CHANGED
--------------------------------------------------------------------------------
   The old WiFiTray.exe (a normal program that only ran after you logged in) is
   replaced by a proper Windows service:

        Service name:   WiFiWizardSvc        (NOT "wzcsvc" -- your W2K keeps its own)
        Display name:   WiFi Wizard Wireless Service
        Startup:        Automatic (starts at BOOT)
        Type:           Win32, interactive (so it can still show the tray icon)

   Because it is a service, it starts at boot and does three things on its own,
   before you ever open anything:

   1. BACKGROUND SCANNING -- it keeps the Wi-Fi scan fresh the whole time, so when
      you open "Choose a wireless network" the list is ALREADY THERE. No wait.

   2. AUTO-RECONNECT -- if a network you saved the password for (update 32) is in
      range, the service connects to it automatically at boot, with no clicks,
      the way XP reconnects to a preferred network.

   3. TRAY ICON + BALLOONS -- the same classic two-monitors icon and the XP-style
      balloons ("Wireless networks detected", "...is now connected", speed +
      signal in the tooltip) now come from the service. Once Windows has drawn the
      taskbar after you log in, the icon appears and the balloons can pop even
      before you open the window.

   It is still ONE thing doing everything (scan + icon + reconnect), just running
   as a service instead of a plain program, exactly as you asked.


ABOUT DISCONNECT (so the two features don't fight)
--------------------------------------------------------------------------------
   If you click "Disconnect" in the window, the service will NOT immediately drag
   you back on. A deliberate disconnect is remembered for the session; auto-connect
   resumes the next time you connect by hand, or at the next boot. (A fresh boot
   always auto-connects, like XP.)


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install on the Compaq (same installer; it stops the old tray, removes its
      old autostart, registers + starts the new service -- no reboot needed, though
      a reboot is the cleanest way to confirm the boot-time behaviour).

   2. You should see the tray icon appear as before. Open "Choose a wireless
      network": the list should be populated instantly.

   3. Restart the PC without opening anything. The service should reconnect you to
      your saved network on its own.

   To check it's running: Control Panel > Administrative Tools > Services, look for
   "WiFi Wizard Wireless Service" (Started, Automatic).


WHAT I VERIFIED, AND WHAT IS FOR YOU TO CONFIRM
--------------------------------------------------------------------------------
   Verified here in the Windows 2000 VM: the service binary runs, keeps scanning
   in the background on its own thread, shows the tray icon, loads your saved
   profiles, and never crashes. The connect/auto-reconnect code is the exact same
   code the working GUI uses.

   For you to confirm on the Compaq (the VM has no real radio, so it can't):
      - the service starts at boot and the list is ready instantly, and
      - it auto-reconnects to your saved network.
   If anything's off, send me  C:\van\wifisvc.log  as a plain .txt -- it now logs
   the scan result ("nets=...") and each reconnect attempt, so I can see exactly
   what the service saw.


ALSO IN THIS BUILD
--------------------------------------------------------------------------------
   - Everything from updates 12-32 (scan, WPA2 + internet, saved passwords, tray,
     balloons, disconnect, no flicker).
   - The uninstaller now also stops and removes the WiFiWizardSvc service.
   - Dell N5050 built-in card: unchanged (its driver refuses association; use the
     USB adapter).
================================================================================
