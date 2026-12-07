================================================================================
 WiFi Wizard - Update 22 : the "Refresh network list" link now forces a scan
================================================================================

This is update 21 (the empty-list / scan fix) plus one refinement you asked about.

You asked whether the left-pane "Refresh network list" link also uses the new
scan. It does - it runs the same path (WZCRefreshInterface -> the card scan via
wlset). But in update 21 the scan was throttled to once every 5 seconds to avoid
freezing the window during its automatic refreshes, which meant a Refresh click
in the first few seconds after opening would only re-read, not truly rescan.

FIXED in update 22: an explicit "Refresh network list" click now ALWAYS forces a
fresh card scan, ignoring that throttle. The automatic background refreshes keep
the throttle (so the window stays smooth); only your manual Refresh overrides it.

So:
  - Opening the window              -> triggers a fresh scan (as in update 21)
  - Clicking "Refresh network list" -> ALWAYS triggers a fresh scan now
  - The automatic polling in between -> throttled, no repeated freezes

Everything else is identical to update 21.


WHAT TO DO (same as before)
  1. Install WiFiWizardSetup.exe, let it RESTART.
  2. Open "Choose a wireless network" (give it 2-3 s to scan).
  3. If the list is empty, click "Refresh network list" in the left pane and wait
     a couple of seconds - it will now force a real rescan.
  4. Send me  C:\van\wzx.log  (plain text, drag it in). If networks appear, try
     connecting to TLink01_AC and send the log after that too.

  In the log you'll see, per scan:
      scan-trigger: BSSID_LIST_SCAN issued via wlset   <- scan fired
      ndis_scan: ... nets=0x0000000N                   <- N networks returned
  and when you click Refresh:
      WZCRefreshInterface inFlags=...                  <- your manual refresh
      scan-trigger: BSSID_LIST_SCAN issued via wlset   <- forced scan, every time

This build replaces update 21 - just use this one.
================================================================================
