================================================================================
 WiFi Wizard - Update 15 : catch the BSOD (crash-surviving kernel trace)
================================================================================

First, straight with you: you asked if I tried it in the VM.  I could NOT -
the virtual machine (QEMU) isn't installed in the environment I'm working in,
and I can't add it there, so a kernel-level bug reached you untested.  That's
on me.

WHAT THE BLUE SCREEN MEANS

  STOP 0x000000D1  (DRIVER_IRQL_NOT_LESS_OR_EQUAL)
    params: 0x244409EC, 0x00000002, 0x00000000, 0x244409EC

  Decoded: at interrupt level 2, the CPU tried to execute code at the address
  0x244409EC and faulted - i.e. something jumped to a bad address.  The 1st and
  4th numbers being identical is the tell-tale sign of a corrupted code pointer.

  Crucially, this only started with update 14 - NOT because update 14 added the
  crash, but because update 14 is the FIRST build where the handshake actually
  COMPLETES on your card (update 12/13 looped and never got past msg 2).  So for
  the very first time your real card reached the "install keys + open the data
  path" stage, and the crash is in there.

THE PROBLEM I HAVE

  The driver already logs every step of that stage in detail (each key install,
  each card request).  But that log lives in kernel memory and is read back
  afterwards with WiFiDebug - and a blue screen WIPES it.  So I've been blind to
  the one stretch of code that matters.

WHAT THIS BUILD DOES

  It mirrors the kernel trace to DISK, continuously, so it survives the crash.

    - The tray (which runs all the time and already talks to the driver) now
      writes the full kernel trace to  C:\van\wlset-live.log  on every poll -
      fast (every ~150 ms) while the handshake is running.
    - So after the machine bugchecks and you reboot, the LAST line in that file
      is the exact kernel operation that was running when it crashed.  That tells
      me precisely what to fix - no more guessing.
    - WiFiDebug also now includes that file as section [1b].

  I did NOT change the driver in this build (so nothing new can go wrong in the
  kernel) - this build is purely to capture where it dies.


--------------------------------------------------------------------------------
 WHAT TO DO  (this is the important part)
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe and let it RESTART.

  2. After the reboot, WAIT ~15 seconds for the tray to start (so it's mirroring
     the log).  You don't need to see the tray icon for this to work, but if you
     do, good.

  3. Open "Choose a wireless network" and connect to "Windows 2000" - and let it
     blue-screen exactly like before.

  4. Reboot the machine normally.

  5. Send me  C:\van\wlset-live.log  - that's the file with the crash trail.
     (Or just run  C:\Program Files\WiFi Wizard\WiFiDebug.exe  and send
      C:\WiFiDebug.txt - it now contains that log as section [1b], plus the tray
      status in section [4].)

  The last few lines of that log will point at the exact faulting step, and I'll
  fix that specific thing.  This is the fastest way to a real fix given I can't
  reproduce your card here.

  If, by chance, it does NOT crash this time and gets online - even better; send
  the log anyway so I can confirm the handshake completed cleanly.

--------------------------------------------------------------------------------
 (unchanged) the WPA/TKIP + descriptor fixes from updates 12-14 are all still in
 this build; only the crash-logging was added.
================================================================================
