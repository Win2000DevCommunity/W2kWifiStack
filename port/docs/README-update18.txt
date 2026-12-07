================================================================================
 WiFi Wizard - Update 18 : undo the update-17 crash (back to safe install-once)
================================================================================

Update 17 crashed your machine at start-up.  That is my fault, and this build
undoes it.

WHAT WENT WRONG

  Update 17 re-installed the WPA key on every re-key, to keep in sync with your
  mixed-mode AP.  But your card's driver FAULTS when its crypto engine is
  reprogrammed repeatedly (that fragile key-install is the very thing the
  settle-pause was protecting).  Your mixed AP re-keys in a rapid loop, and as
  soon as the wireless UI reconnected to "Windows 2000" on open, update 17
  hammered that fragile key-install over and over -> crash, right at start.

  Update 16 did NOT crash because it installed the key ONCE and ignored the
  repeats.  This build goes back to exactly that safe behaviour.

  So: update 18 = update 16's safe key-install (ONE install per connection) +
  the BSOD settle-pause + the working tray.  No more start-up crash.


--------------------------------------------------------------------------------
 THE HONEST SITUATION WITH "Windows 2000"
--------------------------------------------------------------------------------

  Your "Windows 2000" network is a MIXED WPA/WPA2 access point.  On your specific
  card these two facts collide and there is no safe software fix in the middle:

    - the AP re-keys in a fast loop, which NEEDS the key re-installed to stay in
      sync, but
    - this card's driver crashes if the key IS re-installed.

  So I can make it SAFE (install once -> no crash, but the mixed AP keeps looping
  and never gets online) or I can make it SYNC (re-install -> crashes this card).
  I can't have both on this hardware + this AP.  The way to actually get online
  is to give the card a SINGLE-cipher network:

    1. BEST TEST - connect to "Ooredoo691E14".  It's WPA2/AES, the path proven to
       work.  If that gets you online, the whole stack is confirmed good and only
       the mixed AP is the problem.

    2. IF "Windows 2000" IS YOUR HOTSPOT - set it to WPA2-only (AES), not
       "WPA/WPA2 mixed".  Then this same build should connect and stay online.

  Tip: if the UI keeps auto-reconnecting to "Windows 2000" and looping, open
  "Choose a wireless network", and connect to the WPA2 network instead so it
  becomes the preferred one.


--------------------------------------------------------------------------------
 INSTALL
--------------------------------------------------------------------------------

  1. Install WiFiWizardSetup.exe, let it RESTART.  The start-up crash is gone.
  2. Connect to a WPA2-only network (see above) to get online.
  3. The open-network "exits without connecting" issue is still on my list - run
     WiFiDebug.exe right after trying an open network and send C:\WiFiDebug.txt
     and I'll chase that next.
================================================================================
