================================================================================
 WiFi Wizard - Update 10 : the DEBUG build (one-click log collector)
================================================================================

You asked for a proper way to debug this on the real machines - here it is.

Until now, wlset (the kernel helper that does the association + WPA handshake)
could only log to the serial port, which a normal PC can't capture.  This build
keeps a copy of that whole kernel trace in memory and adds a one-click tool that
pulls it out into a plain text file you can read and send me - together with the
connect log and the IP state.  With that, I can see EXACTLY what each of your
two wireless cards is doing, instead of guessing.


--------------------------------------------------------------------------------
 HOW TO COLLECT A DEBUG LOG  (please do this on BOTH machines)
--------------------------------------------------------------------------------

  1. Open "Choose a wireless network" and TRY TO CONNECT to your network as
     usual (enter the key, click Connect).  Wait ~10 seconds.

  2. Collect the log, either way:
       - RIGHT-CLICK the WiFi tray icon  ->  "Collect debug log",   OR
       - Start > Run >  C:\Program Files\WiFi Wizard\WiFiDebug.exe

  3. Notepad opens C:\WiFiDebug.txt.  Send me that whole file.

  Do it once on the 802.11n-USB machine (connects but no internet) and once on
  the other machine (tray works but won't connect) - name which log is which.

  What the file contains (three sections):
    [1] wlset kernel trace - bind, the 802.11 OID sets, association
        (MEDIA_CONNECT), every EAPOL frame received, and the 4-way handshake
        result.  THIS is the part that was invisible before.
    [2] wzx.dll connect log - how the network was classified (WEP vs WPA) and
        the connect path.
    [3] ipconfig /all - the resulting IP.

  Reading it myself, the key things I'll look for:
    - does the trace show "eapol_rx" lines?  (If NOT, your card is keeping the
      WPA handshake frames to itself instead of handing them to the software -
      that's the 802.11n-USB card's likely problem.)
    - does it reach "*** 4-WAY HANDSHAKE COMPLETE ***"?  (If it completes but
      the link still drops, that's a different fix than if it never completes.)
    - on the machine that "won't connect at all", whether the connect even
      reaches wlset (bind + SSID set) or stops earlier in wzx.


--------------------------------------------------------------------------------
 ALSO IN THIS BUILD
--------------------------------------------------------------------------------

  - The tray fix from update 9 (the icon shows on real hardware and reopens the
    window) is included, so on the 802.11n-USB machine the tray icon should now
    appear once this build is installed - if it still doesn't, that machine is
    on an older build; install this one.
  - The tray tooltip shows the live WPA status (Connected / Checking network
    key... / Wrong key or security type / Not connected).

  Everything from updates 6-9 is included.


--------------------------------------------------------------------------------
 INSTALL
--------------------------------------------------------------------------------

  Run WiFiWizardSetup.exe (restart when asked is cleanest).  Uninstall from
  Add/Remove Programs.  The collector is C:\Program Files\WiFi Wizard\WiFiDebug.exe
  and it writes C:\WiFiDebug.txt.
================================================================================
