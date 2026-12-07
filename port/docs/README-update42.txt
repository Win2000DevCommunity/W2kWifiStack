================================================================================
 WiFi Wizard - Update 42 : the "WiFi Wizard Wireless Service" wouldn't start
                           (Error 1053) -- fixed, with XP's own service as the
                           reference
================================================================================

You hit "Error 1053: The service did not respond to the start or control
request in a timely fashion" when starting the WiFi Wizard Wireless Service.


WHAT 1053 ACTUALLY MEANS
--------------------------------------------------------------------------------
   It is NOT "the program crashed." It means Windows started the service process
   and then waited for it to report "I'm running" -- and that report never came
   in time. Either the process got stuck before reporting, or it died during
   those first moments, before Windows heard back from it.


THE ROOT CAUSE (confirmed by reverse-engineering XP's wireless service)
--------------------------------------------------------------------------------
   I disassembled XP's own wireless service, wzcsvc.dll (the function WZCSvcMain),
   to see the exact order it does things on startup. XP:

       1. registers its control handler,
       2. reports START_PENDING,
       3. brings up only its *framework* (events, RPC, its database, and the
          Plug-and-Play notification it uses to hear about network cards),
       4. reports **RUNNING**,
       5. and ONLY THEN starts the engine that actually talks to the radio.

   In other words, XP tells Windows "I'm running" BEFORE it ever touches a
   wireless card.

   Our service did it in the opposite order. It kicked off the background
   scanner -- which immediately queries the wireless card -- and reported
   "RUNNING" right after, with the two racing each other. On your Compaq that
   was fine. On this Dell the wireless card is different, and that very first
   query against it stalls or faults for a moment. Because it was racing the
   "RUNNING" report, the process got sunk before Windows heard "RUNNING" -->
   Error 1053. That's why the same build starts on one machine and not the other.


THE FIX
--------------------------------------------------------------------------------
   The service now follows XP's order exactly:

   - It reports RUNNING to Windows FIRST, as soon as its own bookkeeping is up,
     and only THEN starts the background scanner that touches the card. The card
     can be as slow or as grumpy as it likes now -- Windows has already been told
     the service is running, so there is nothing left to time out.

   - The scanner waits a moment after startup before its first probe, so the
     "RUNNING" status is firmly registered first.

   - I added a last-resort fault logger. If that first card query ever does
     misbehave on an unfamiliar adapter, it now writes the exact fault location
     to C:\van\wifisvc.log instead of vanishing silently -- so if anything is
     still off on your hardware, the log will point straight at it.

   Nothing about the scanning or auto-reconnect logic changed -- only *when* the
   service tells Windows it has started.


TWO WAYS TO APPLY IT
--------------------------------------------------------------------------------
   EASY (full): run WiFiWizardSetup.exe again. It stops the old service, drops
   in the new one, and restarts it. This is the normal path and also carries
   everything from updates 36-41 (the dialogs, the Control Panel item, the
   installer banner).

   FAST (just the service, to test this one fix): there's a spare wifisvc.exe in
   this zip. If you'd rather not run the whole installer:
       1. Services panel -> WiFi Wizard Wireless Service -> Stop (if running).
       2. Copy this wifisvc.exe over the one in
          C:\Program Files\WiFi Wizard\wifisvc.exe
       3. Start the service again.
   (If Stop says it's already stopped from the failed start, just do steps 2-3.)


IF IT STILL DOESN'T START
--------------------------------------------------------------------------------
   Send me C:\van\wifisvc.log after the attempt. This build logs each startup
   step by name -- entry reached, control handler registered, RUNNING reported,
   worker launched -- plus any fault address. That log will tell me exactly which
   step is failing on your hardware, with no more guessing.


Files in this zip:
   WiFiWizardSetup.exe   the full installer (updates 36-42)
   wifisvc.exe           the fixed service alone (for the FAST path above)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Dell
   README.txt            this file
================================================================================
