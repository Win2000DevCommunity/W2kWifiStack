================================================================================
 WiFi Wizard - Update 11 : catch the crash
================================================================================

On the 802.11n-USB machine, "Choose a wireless network" crashes ("has generated
errors and will be closed").  The debug log you sent showed wlset loaded fine
but NOTHING after it - no connect, and no UI log at all.

I found why there was no UI log: the installer never created C:\van, so the UI
had nowhere to write its log and left no trail.  (It only worked on my test
machine because that folder already existed there.)  That's fixed now, and this
build is built to CATCH the crash:

  - The UI now creates C:\van itself, writes its log through to disk after every
    single step (so a crash can't lose the trail), and tags each startup step.
    When it crashes, the LAST line in the log shows exactly how far it got.
  - WiFiDebug now also collects the Windows crash log (Dr. Watson), which names
    the faulting module and address.

I could not reproduce the crash here - your machines run a modified Windows 2000
(the kind that can run modern Chrome), and my ported UI does low-level in-memory
patching that is clearly hitting something different on that kernel.  These two
logs will tell me precisely where, so I can fix it instead of guessing.


--------------------------------------------------------------------------------
 WHAT TO DO ON THE 802.11n-USB MACHINE (the one that crashes)
--------------------------------------------------------------------------------

  1. Install this build (WiFiWizardSetup.exe).  Restart if it asks.

  2. Open "Choose a wireless network" and let it crash as before (click OK on the
     error).

  3. Collect the log:
        RIGHT-CLICK the WiFi tray icon -> "Collect debug log"
        (or Start > Run >  C:\Program Files\WiFi Wizard\WiFiDebug.exe)

  4. Notepad opens C:\WiFiDebug.txt - send me that whole file.

  The part I need most is section [2] (the UI log - its last line shows the step
  it died on) and section [3] (the Dr. Watson crash log - the faulting address).


--------------------------------------------------------------------------------
 AND ON THE OTHER MACHINE (tray works, but won't connect / only shows the list)
--------------------------------------------------------------------------------

  Same thing: install this build, open the wireless window, TRY to connect to
  your network (enter the key, click Connect), wait ~10 seconds, then collect the
  log the same way and send it - labelled as the second machine.

  There, section [2] will show whether the connect even reaches wlset, and
  section [1] whether the card produced any EAPOL/handshake activity.

Two C:\WiFiDebug.txt files - one from each machine - and I'll finally be able to
see what each card and each kernel is actually doing.


--------------------------------------------------------------------------------
 NOTES
--------------------------------------------------------------------------------

  - Everything from updates 6-10 is included (tray fix, WPA status tooltip, the
    kernel-trace collector, the virtual over-the-air handshake).
  - WiFiDebug writes C:\WiFiDebug.txt and opens it in Notepad.  It is safe to run
    any time; it only reads logs + runs ipconfig.
================================================================================
