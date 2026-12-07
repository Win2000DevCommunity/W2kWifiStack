================================================================================
 WiFi Wizard - Update 21 : make the network list actually scan (empty-list fix)
================================================================================

The crash is gone - your own log confirms it. The window now opens, probes the
list safely, and closes cleanly (no more dying at start). Thank you for the clean
log; that is exactly what I needed.

Now the real problem: the list was EMPTY ("No wireless networks found in range")
even though networks are there.


WHY THE LIST WAS EMPTY (from your log)

  The window reads the card's list of nearby networks with this line in the log:
      ndis_scan: wireless adapter {....}
      vwx_refresh(ndis): nets=0x00000000
  nets=0 means the card handed back ZERO networks.

  Here is the catch: that read only returns the card's *cached* scan results. The
  cache stays empty until something TELLS the card to scan. On Windows XP the
  Wireless Zero Config service does that. On Windows 2000 there is no such
  service, and user-mode code is not allowed to issue the "go scan now" command
  to the card at all - only a kernel driver can. We ship that kernel driver
  (wlset), but nothing was asking it to trigger a scan, so the card never scanned
  and the list was always empty.


FIXED IN THIS BUILD (u21)

  When the window scans, it now asks the wlset kernel helper to issue the real
  "scan now" command to your card (OID_802_11_BSSID_LIST_SCAN), waits a couple of
  seconds for the radio to finish, and THEN reads the list. So real networks
  should finally appear.

  It uses the exact same kernel path the Connect button already used on your card,
  so it is not new untested territory on the driver side - it just asks the card
  to scan instead of to connect.

  What you'll notice: when you open "Choose a wireless network" it may pause for
  about 2-3 seconds (that's the scan running) and then fill in the networks.


WHAT TO DO

  1. Install WiFiWizardSetup.exe, let it RESTART.
  2. Open "Choose a wireless network". Give it a few seconds the first time.
  3. Do your networks appear now (TLink01_AC, your "Windows 2000" AP, etc.)?
  4. Either way, send me  C:\van\wzx.log  (drag it into the chat - it's plain text).
     If networks DO appear, also try connecting to TLink01_AC and send the log
     after that.

  The log will now show new lines that tell us exactly what happened:
      scan-trigger: BSSID_LIST_SCAN issued via wlset   <- scan was triggered, good
      scan-trigger: wlset not bound -> cannot scan     <- helper couldn't attach (I'll chase)
      ndis_scan: ... nets=0x0000000N                   <- N networks came back
  So whichever way it goes, the next log tells me the answer instead of guessing.


HONEST NOTE ON TESTING

  My test VM has no real Wi-Fi radio, so it cannot test a real scan - only your
  actual card can. That's why I'm leaning on the log: it now reports each step
  (did wlset attach? did the scan fire? how many networks returned?). If anything
  is off, that log points me straight at it.

STILL OPEN (after we get networks listing + connecting)
  - Getting online after connect ("google doesn't work").
  - Showing "Connected" when you reopen the window (I now know your build keeps
    the row name at offset +0x44 - noted for that fix).
  - Mixed WPA/WPA2 "Windows 2000" AP still loops on this card; WPA2-only
    (like TLink01_AC) is the clean path.

  Everything from updates 12-20 is included.
================================================================================
