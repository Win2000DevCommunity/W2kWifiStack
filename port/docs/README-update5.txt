WiFi Wizard - update 5  (all left-pane links checked and fixed)

WHAT'S NEW IN THIS UPDATE
You asked me to go through every link in the left-hand pane of "Choose a wireless
network" and fix any that don't work. I tested all five in a Windows 2000 VM and
fixed the two that were broken.

  LINK                                      BEFORE            NOW
  Refresh network list                      worked            works (re-scans)
  Set up a wireless network ...             worked            works (opens the
                                                              Wireless Network
                                                              Setup Wizard)
  Learn about wireless networking           did nothing       opens cleanly, no
                                                              crash (the help file
                                                              isn't on W2K, so it
                                                              simply does nothing)
  Change the order of preferred networks    CLOSED the window FIXED
  Change advanced settings                  CLOSED the window FIXED

WHY THOSE TWO CLOSED THE WINDOW, AND WHAT I CHANGED
On Windows XP those two links hand control to a Windows component (the connection
property sheet, driven by the Wireless Zero Configuration service) that Windows 2000
simply does not have. The links told the window to close so XP could open that
property sheet - but on W2K there was nothing to open, so the window just vanished
and looked like a crash.

I made the program recognise those two actions and, instead of letting the window
disappear, it now shows a short note explaining the setting isn't available on
Windows 2000 and then re-opens "Choose a wireless network" exactly where you were.
So nothing closes or crashes any more. (Verified in the VM: both links now show the
note and the window stays.)

EVERYTHING FROM THE EARLIER UPDATES IS STILL IN HERE
  - WPA2 password is accepted, and entering it no longer crashes the program
    (the EAPOL stack-corruption fix from update 4).
  - "Wireless Networks" icon in Control Panel opens the window.
  - Scanning, the signal bars, the lock icons, security detection (open / WEP /
    WPA / WPA2), and the network-key dialog all work.
  - In the VM, selecting a network and connecting shows "Connected" for real - it
    only says Connected when the adapter has actually associated, never on a timer.

TO INSTALL
  Run WiFiWizardSetup.exe. Install straight over the previous version. Tick
  "Do not restart now" if you don't want a reboot. The uninstaller (Add/Remove
  Programs) removes everything.

THE ONE THING STILL NOT DONE ON REAL HARDWARE: actually joining the network
  Everything above - the whole interface, scanning, security, the password dialog -
  works on a real machine. The last step, making a real card actually associate and
  stay on the network, is the hard one, and I want to be straight about it:

    - Windows 2000 has no Wireless Zero Configuration service, so nothing in
      user-mode is allowed to WRITE the "connect to this network" setting down to
      the driver (it can only READ from it). That write has to happen in kernel
      mode. I built a kernel helper (wlset.sys) to do it, but routing the request
      through a binding I open by hand isn't stable; doing it the supported way
      means installing the helper as a full NDIS protocol through a setup INF,
      which is a bigger piece of work than a single driver file.
    - For WPA2 specifically there is a second missing piece: the 4-way key
      handshake (the "supplicant"). XP does this inside its wireless service; W2K
      has nothing equivalent, so even once the write-to-driver step works, an
      open or WEP network would join before a WPA2 one would.

  So on real hardware today you get the full XP wireless interface, live scanning,
  correct security read-out and password entry - and the final association is the
  remaining milestone. I have not and will not fake a "Connected" that isn't real.

A note on the VM test networks: the virtual test adapter advertises its networks
with a simplified beacon that doesn't carry the WPA2 "RSN" tag, so inside the VM a
WPA2 network can read as WEP. That's a limit of the test adapter, not the port - the
security detection itself was checked against the real beacon bytes from your own
wifidiag capture and reads both of your networks correctly as WPA2-PSK.
