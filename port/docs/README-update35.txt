================================================================================
 WiFi Wizard - Update 35 : fixes the reconnect crash + the boot-time tray
================================================================================

Two problems from your last report, both fixed. Thank you for the drwtsn32 log
and the Compaq logs -- they pointed straight at the causes.


1) CRASH when reconnecting after a Disconnect   -- FIXED
--------------------------------------------------------------------------------
   What happened: Disconnect now works, but trying to connect again crashed
   "Choose a wireless network" (the 0xC0000005 in the Dr. Watson log, inside
   wzcdlg.dll's network-builder).

   Cause: to skip re-typing your saved password, update 32 started handing the XP
   wireless UI a "preferred networks" list that included your saved network even
   while you were disconnected. After a Disconnect, the UI walked that list with a
   bad count and crashed the instant you tried to reconnect.

   Fix: the preferred list is back to what the stable builds used -- only the
   network you're actually connected to. Your saved password still works and is
   still not re-typed: that part comes from a different flag on the visible network
   list, which is unchanged. I reproduced the exact disconnected-state query in the
   VM and confirmed it no longer faults.


2) Tray icon + balloons don't show at boot (only after a manual start)  -- FIXED
--------------------------------------------------------------------------------
   What happened: when the service auto-started at boot, the tray icon never
   appeared and no balloons showed -- it only worked if you launched it by hand.

   Cause: a Windows service that starts at boot runs in a background session that
   has no desktop/taskbar yet, so the tray icon can never attach there (your log
   showed it retrying forever). Running it by hand worked because that ran in your
   own logged-in session.

   Fix: split the two jobs cleanly, which is actually how XP does it too:
      - The SERVICE (starts at boot) now does ONLY the background work -- keeps the
        scan warm and auto-reconnects. No tray from the service.
      - The TRAY ICON + balloons are now a small instance that auto-starts at LOGON
        in your own session (where the taskbar lives), so it shows reliably every
        time. The installer sets this up and launches it right after installing, so
        you don't have to log off/on.

   So you still get: scan ready before you open anything (service, at boot), and
   the icon + balloons (logon tray). It's the same wifisvc.exe doing both roles.


WHAT TO DO
--------------------------------------------------------------------------------
   Install update 35 on the Compaq (it stops the old service + tray, replaces them,
   and starts both the service and the tray). Then:
      1. The tray icon should appear right after install, and again at every boot
         once you've logged in -- without launching anything by hand.
      2. Connect to your network, Disconnect, then connect again -> should NOT crash.
      3. After a restart, it should reconnect to your saved network on its own.

   If anything's still off, the logs are:
      C:\van\wifisvc.log   (service + tray)
      C:\van\wzx.log       (the wireless UI)
   Send them as plain .txt.


NOTES
--------------------------------------------------------------------------------
   - To check the pieces: Services shows "WiFi Wizard Wireless Service" (Automatic);
     the logon tray shows up as a wifisvc.exe in Task Manager in your session.
   - Everything else from updates 12-34 is included.
   - Dell built-in card unchanged (driver refuses association; use the USB adapter).
================================================================================
