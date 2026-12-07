WiFi Wizard - update 4  (crash fixed + Control Panel icon)

WHAT I FIXED
1. The crash (ChooseWirelessNetwork.exe closing with "generated errors") when you entered
   the WPA2 password. Cause: once the correct password was accepted, the flow reached the
   WPA2 setup code for the first time, which called a set of EAPOL functions that my shim was
   forwarding to Windows 2000's own wzcsapi - and W2K's versions take a different number of
   arguments than Windows XP's, which corrupted the stack and crashed the program. I verified
   this precisely with the REA/Ghidra tools you sent (XP wants 20 bytes of arguments for one
   of them, W2K cleans up only 12 -> 8 bytes of corruption per call). Fixed: those functions
   are now handled locally with the exact Windows XP argument counts, so no corruption.
   Verified in a VM: entering an 8-char WPA2 key and connecting no longer crashes.

2. The Control Panel icon. There's now a "Wireless Networks" icon in Control Panel; double-
   clicking it opens "Choose a wireless network". Verified in a VM.

TO INSTALL
   Run WiFiWizardSetup.exe (tick "Do not restart now" if you don't want a reboot). Install
   straight over the previous version. The uninstaller (Add/Remove Programs) cleans everything.

WHAT TO EXPECT NOW
   - Your password 95BVBPE2 is accepted, and connecting no longer crashes.
   - It will still end up "not connected", because actually joining the network (making the
     card associate + run the handshake) is the remaining step - that needs a small kernel
     helper, which your diagnostic confirmed your adapter supports. That's the next milestone.
     I will not fake a "Connected" that isn't real.
