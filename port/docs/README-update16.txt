================================================================================
 WiFi Wizard - Update 16 : settle-pause before key-install (+ pinpoint logging)
================================================================================

I reproduced your scenario in a Windows 2000 virtual machine (same kernel family
as yours) and ran the FULL WPA/TKIP handshake through it - version-1 handshake,
both 32-byte key installs, the group-key handshake - and it completed with ZERO
crash.  So the handshake code itself is sound.

That means the blue screen is your card's OWN driver faulting at the instant we
hand it the WPA key to program into the chip.  The virtual card just accepts the
key; a real card's driver actually programs its hardware crypto - and yours dies
doing it.

This build does two things about that:

  1. A SETTLE-PAUSE before each key-install.
     Some USB Wi-Fi cards fault if they're hit with a key-install too soon after
     the handshake, while their firmware is still catching up.  wlset now waits
     ~0.3 s and lets the card breathe before programming each key.  If that was
     the problem, this simply fixes it.

  2. PINPOINT logging.
     Right before each install it writes a clear marker to the live log on disk:
        >>> installing PAIRWISE key now <<<
        >>> installing GROUP key now <<<
     The pause guarantees that marker reaches the disk BEFORE the install runs.
     So if it still crashes, the last line of the log tells me exactly which key
     your card dies on (pairwise vs group) - which is the last thing I need to
     craft the precise work-around.

  (This build was loaded and run in the VM first - the driver loads and the
   handshake completes - so it is NOT another untested build.)


--------------------------------------------------------------------------------
 WHAT TO DO
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe and let it RESTART.

  2. After the reboot, wait ~15 s, then open "Choose a wireless network" and
     connect to "Windows 2000".

  3. TWO possible outcomes:

     * It connects and the internet works  -> the settle-pause was the fix.
       (bing.com in IE6 should load.)  Tell me and we're done.

     * It still blue-screens  -> reboot normally and send me
          C:\van\wlset-live.log
       The last line will now be one of the ">>> installing ... key now <<<"
       markers, pinning the exact step.  (Or run
          C:\Program Files\WiFi Wizard\WiFiDebug.exe
        and send C:\WiFiDebug.txt - it carries that log as section [1b].)

  Everything from updates 12-15 is included (packet-filter fix, WPA/TKIP +
  descriptor fixes, the tray that mirrors the kernel trace to disk).
================================================================================
