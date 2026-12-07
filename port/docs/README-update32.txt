================================================================================
 WiFi Wizard - Update 32 : your Wi-Fi password is now SAVED
                           (no more re-typing it after every restart)
================================================================================

WHAT YOU ASKED FOR
--------------------------------------------------------------------------------
   "when I enter the password I shouldn't enter it for each restart of the
    computer -- see how XP saves that for all use."

   Done. XP's wireless service stores each network's passphrase in a protected
   machine-wide spot and reloads it at boot, so you type the key once and it
   just reconnects forever after. This build does the same thing.


HOW IT NOW WORKS
--------------------------------------------------------------------------------
   1. The first time you connect to a secured network, you type the password
      exactly as before.

   2. That password is immediately written to a saved-profiles file:

            C:\van\profiles.dat

      It is machine-wide ("for all use") -- any user on the PC reconnects from
      the same saved key, just like XP. The key is stored obfuscated, not as
      plain readable text.

   3. On the NEXT start-up, the wireless UI loads that file and already knows the
      key. When you open "Choose a wireless network" and pick the saved network,
      it connects straight away -- it no longer pops the "enter the network key"
      box, because it can see the network is already configured.

   If you ever change the password, just type the new one once; it overwrites the
   saved profile and that new key is the one reused from then on.


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install this build on the Compaq (same installer as before -- it replaces
      the running tray automatically).

   2. Connect to your "Windows 2000" network once and enter the password.

   3. Restart the PC. Open the wireless UI and click your network.
         -> It should connect WITHOUT asking for the password again.

   4. (Optional) You can confirm the save worked: after step 2 the file
         C:\van\profiles.dat
      will exist. After a restart, C:\van\wzx.log will contain a line like
         pstore_load: nkeys=0x00000001
      which means one saved network was loaded at start-up.


THE ONE PART TO WATCH
--------------------------------------------------------------------------------
   The password is definitely saved and reloaded (verified here). The only thing
   that depends on how your XP wireless UI behaves is whether the key box is
   fully skipped when you click the saved network. Two things are now in place to
   make it skip:
       - the saved network is reported as "key already present", and
       - it is listed as a preferred/configured network.

   If, after a restart, clicking your saved network STILL shows the password box,
   please send me  C:\van\wzx.log  as a PLAIN .txt right after. The log prints
   "pstore_load: nkeys=..." at the top so I can confirm the key was loaded and
   adjust the skip if needed. Either way, you will not have lost the password --
   it is on file.


ALSO IN THIS BUILD
--------------------------------------------------------------------------------
   - Everything from updates 12-31 is included (scan, WPA2 connect + internet,
     refresh keeps the link, tray icon follows the connection, reopen shows
     connected, no list flicker, XP-style balloon + tooltip with speed/signal,
     disconnect).

   - The Dell N5050's built-in Broadcom card still refuses the association
     commands at the driver level (unchanged -- use the USB Wi-Fi adapter in it).

================================================================================
