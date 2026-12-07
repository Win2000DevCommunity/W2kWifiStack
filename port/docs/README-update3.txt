WiFi Wizard - update 3  (the real fix for the password)
========================================================

WHAT THIS FIXES
  Your correct password (95BVBPE2) was rejected because the port misread the beacon and
  thought every network was old WEP - and WEP wants a 5- or 13-character key, so an
  8-character WPA2 password fails. The cause: I was reading the Wi-Fi security info at
  the wrong offset in the NDIS structure (the "EX" scan entry uses a 16-byte rates field,
  so the security elements live 8 bytes further along than I had it).

  I validated the fix against the EXACT bytes from YOUR adapter (your wifidiag.txt):
  it now correctly identifies both "Windows 2000" and "Ooredoo691E14" as WPA2-PSK, so the
  key dialog will ask for and accept your 8-character WPA2 passphrase instead of demanding
  a WEP key.

TO INSTALL
  Run WiFiWizardSetup.exe (tick "Do not restart now" on the finish page if you don't want
  a reboot). You can install straight over the previous version.

WHAT TO EXPECT NOW
  - Typing 95BVBPE2 will be ACCEPTED - no more "needs to be 5 or 13 characters" error.
  - It will then try to connect. It may still end up "not connected", because actually
    JOINING the network (making the card associate and run the WPA2 handshake) is the
    NEXT step I'm building - and I will not fake a "Connected" that isn't real.

GOOD NEWS FROM YOUR DIAGNOSTIC
  Your adapter (a Ralink-type chipset) implements every command needed to connect
  (set-SSID, add-key, auth-mode, encryption) AND does the WPA2 handshake itself once it
  has the key. So real "join a network" is a clear, achievable next step - it just needs
  to drive those commands from a small helper, because Windows 2000 doesn't let a normal
  program set them directly. (ndisq2-diagnostic.exe is included again, parser fixed, in
  case you want to re-run it later.)
