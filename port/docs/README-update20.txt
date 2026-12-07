================================================================================
 WiFi Wizard - Update 20 : fix the window crashing on open (you were right)
================================================================================

First: you were right, and I was wrong to doubt it earlier. The user.dmp you
sent IS our app crashing - ChooseWirelessNetwork.exe - and I traced it to the
exact machine instruction that faulted. Thank you for sending the dump; that is
what let me find it. (The first log I looked at last time had an OLD, unrelated
browser crash at the TOP of it, and I stopped there instead of reading to the
bottom. That was my mistake. The fresh files you just sent are clean and show
only our crash.)


WHAT WAS ACTUALLY CRASHING

  The wireless window runs a small background helper that reads the network-list
  rows and writes their state to the log (this is diagnostic - it helps me see
  what the list contains). To read each row it looks at fields at fixed positions
  inside the row object.

  Those positions were measured from the copy of the dialog on MY test build.
  On your machine's copy, the rows are laid out a little differently, so one of
  those "fields" was not a real pointer - it was the value 0x00080100, which
  LOOKS like a pointer but points at memory that isn't there. The helper read it
  blindly and the whole window died instantly - right as it finished opening.
  That is exactly the "it crashes at start / the window won't stay" you saw.

  Important: this was NOT the handshake, NOT the key, NOT the driver, and NOT a
  blue screen. It was the window's own diagnostic code reading a bad pointer.
  Everything the handshake/driver work from the earlier updates is untouched.


FIXED IN THIS BUILD (u20)

  Every one of those "read a field at a fixed position" steps now first asks
  Windows "is this memory actually there and readable?" (via VirtualQuery) before
  touching it. If a position doesn't line up on your build, it is written to the
  log and skipped - it can never crash the window again.

  As a bonus, that same log will now show me exactly how YOUR machine lays the
  rows out (lines like  nm@0xNN=[TLink01_AC] ), which is what I need to finish
  the two things still open below.


WHAT TO DO

  1. Install WiFiWizardSetup.exe and let it RESTART.
  2. Open "Choose a wireless network". It should now STAY OPEN (no crash).
  3. Try to connect to your phone hotspot  TLink01_AC  (that WPA2 network is the
     clean single-cipher test that should work end to end).
  4. Then send me ONE of these - both are plain text, easy to attach:
       - run  C:\Program Files\WiFi Wizard\WiFiDebug.exe  and send  C:\WiFiDebug.txt
       - or just drag  C:\van\wzx.log  into the chat
     (Please don't zip with "best"/"ultra"/RAR - I can't open those here. A plain
      .txt/.log, or a NORMAL-compression zip, works.)

  From that log I will see: whether the row probe now runs without crashing
  ("rows: ..." lines with no fault), where your build keeps the SSID, whether the
  connect reaches the handshake and completes, and what ipconfig shows (real IP
  vs 0.0.0.0 / 169.254). That tells me whether the remaining "no internet" is the
  key install or DHCP, and lets me make the row show "Connected" correctly on
  reopen.


STILL OPEN (unchanged from update 18/19 - will tackle next, with the new log)

  - Getting online after connect (the "google doesn't work" part).
  - The window not showing "Connected" when you close and reopen it.
  - The mixed WPA/WPA2 "Windows 2000" AP still loops on this card; a WPA2-only
    network is the way to actually get online. TLink01_AC is WPA2-only - good.

  Everything from updates 12-19 is included.
================================================================================
