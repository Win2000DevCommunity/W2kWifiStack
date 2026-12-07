================================================================================
 WiFi Wizard - Update 43 : service works right after install but fails with
                           Error 1053 after a reboot, with NOTHING in the log
                           -- fixed by making the service headless, like XP
================================================================================

Your two clues together cracked this:
  - it works right after installation, but after a reboot it's 1053 again, and
  - after the reboot the service writes NOTHING to C:\van\wifisvc.log.


WHY "NOTHING IN THE LOG" IS THE KEY
--------------------------------------------------------------------------------
   The very first thing the service does when it starts is open that log and
   write its banner line. If after a reboot there's not even a banner, the
   process is dying BEFORE a single line of our code runs -- i.e. in the
   Windows loader, while it's loading the DLLs the program needs, not in our
   logic. (That's also why it's 1053: the process never gets far enough to tell
   Windows "I'm running.")


THE CAUSE
--------------------------------------------------------------------------------
   Our service and its tray icon were the SAME program (wifisvc.exe). Because
   the tray code is in there, the program depends on the Windows GUI libraries
   (shell32 / user32) -- and the loader loads those every time the program
   starts, even when it's running purely as the background service.

   - When you start it after install, you're already logged in, the desktop is
     up, and shell32 loads fine. It works.
   - At BOOT, Windows auto-starts the service very early, in the pre-logon
     session, before the desktop is ready. Loading shell32 that early can fail
     outright -- and on your Dell it does. The process dies in the loader, logs
     nothing, and Windows reports 1053.

   This is why my Windows 2000 test VM never showed it: a bare VM has a minimal
   shell32 that loads even that early; a real Dell has far more hooked into
   shell32, so it doesn't.


THE FIX -- exactly how XP is built
--------------------------------------------------------------------------------
   You asked whether XP separates these. It does. XP's wireless service
   (wzcsvc) is HEADLESS -- it runs the radio in the background and draws no
   icon at all; the wireless tray icon and balloons are shown separately, by
   the shell, in your logged-in session.

   I split ours the same way:

     wifisvc.exe   the background service. Now HEADLESS -- it links only the
                   core Windows libraries (kernel32 + advapi32) and NOTHING
                   graphical. I checked the finished file's import table to be
                   sure: no shell32, no user32. There is nothing left that can
                   fail to load early in boot. It's also no longer marked
                   "interactive," matching XP.

     wifitray.exe  the tray icon + balloons. Runs at logon, in your session,
                   where the GUI libraries are always safe to load. Same icon
                   and behaviour as before -- just in its own process now.

   The installer registers wifisvc.exe as the boot service and launches
   wifitray.exe at logon. On an update it also flips the already-registered
   service from "interactive" to a plain background service and repoints it at
   the new headless binary.


HONEST STATUS
--------------------------------------------------------------------------------
   I could not reproduce your exact reboot failure in the VM (its shell32 loads
   fine that early), so I can't show you the before/after on identical hardware.
   What I can stand behind: the service binary now provably loads no GUI library
   at all, which is the only way to get the "nothing in the log" boot failure
   you saw. This is the correct, XP-faithful structure regardless.

   After you install this and reboot: if it's fixed, you'll see a fresh banner
   in C:\van\wifisvc.log written at boot and the service shown as Started. If by
   any chance it still fails, that log (or the System log in Event Viewer) will
   now tell us exactly where, because the headless service has nothing left to
   trip over at load time.


Files in this zip:
   WiFiWizardSetup.exe   the full installer (updates 36-43)
   wifisvc.exe           the headless service alone (drop-in, for a quick test)
   wifitray.exe          the separate tray (goes beside wifisvc.exe)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Dell
   README.txt            this file
================================================================================
