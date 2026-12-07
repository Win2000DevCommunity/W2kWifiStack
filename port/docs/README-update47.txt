WiFi Wizard - Update 47
=======================
The Dell fix: send the FULL-size SSID structure the card demands.

WHAT THE DIAGNOSTIC (update 46) PROVED
--------------------------------------
The debug driver logged the card's OWN reply to every command. On the Dell
Wireless 1702, every "set network" command came back with the same NDIS error:

    0xC0010016  =  NDIS_STATUS_BUFFER_TOO_SHORT   ("the buffer is too short")

That is the Broadcom driver telling us, in its own words, that the data we
handed it was smaller than it requires. It happened on two commands:

  * Set-SSID    - we sent 4 + (length of name) bytes   e.g. 15 for "ORANGE_B5C7"
  * Disassociate - we sent 0 bytes

Because Set-SSID was rejected, the service fell back to joining the network by
its hardware address (BSSID) instead of by name. That makes the radio light up
and "associate" - which is why the log showed the link come up - but it joins
WITHOUT the proper network/security context. With no real context, the WPA2
4-way handshake had nothing to complete against, so it stalled and Windows
never got an IP address. "Connected at the radio, but no internet."

Your working Compaq (Ralink card) never hit this: that chipset accepts the
short buffer and fills in the rest itself. The Dell's Broadcom chipset is
strict and insists on the exact structure Windows XP sends.

THE FIX
-------
Windows XP's wireless service always sends the SSID as the full, fixed
36-byte structure the standard defines:

    NDIS_802_11_SSID { ULONG SsidLength; UCHAR Ssid[32]; }   // 4 + 32 = 36

...zero-padded after the real name, no matter how short the name is. We were
sending a trimmed-down version. Now both the background service and the wizard
send the full 36 bytes, exactly like XP, and the Disassociate command now
sends its proper 4-byte argument instead of 0. Nothing else in the connect
path changed, so the Compaq keeps working unchanged.

With Set-SSID now accepted, the Dell joins the network BY NAME with the right
security context, the AP starts the 4-way handshake, and the supplicant (the
same code that already works on the Compaq) can finish it.

WHY I COULD NOT TEST THIS ON MY END
-----------------------------------
This bug only exists on the real Broadcom hardware. My test VM uses a virtual
Wi-Fi adapter that accepts any buffer size and has no real WPA2, so it cannot
reproduce - or confirm - a fix that is specifically about the Dell's strict
buffer checking. The evidence is the card's own error code, which pinpoints
exactly what was wrong. This build makes us send what the card asked for.

HOW TO INSTALL
--------------
1. Run WiFiWizardSetup.exe (it upgrades in place; no need to uninstall first).
2. Reboot.
3. Open the wireless wizard and connect to your network as before.

This build still includes the diagnostic driver, so if anything is still off,
the log will now show whether Set-SSID is ACCEPTED and how far the handshake
gets. After you test, please send me:

    C:\van\wifisvc.log      (and C:\van\wlset-live.log if present)

In a good run you should now see, instead of "SSID-set REJECTED":

    svc SSID-set OK (36-byte NDIS_802_11_SSID)

...followed by the handshake messages and the link coming up for real.

FILES IN THIS BUNDLE
--------------------
  WiFiWizardSetup.exe  - the full installer (what you run)
  wifisvc.exe          - background service      (build u47)
  wifitray.exe         - tray icon               (build u47)
  wlset.sys            - kernel helper + diagnostic logging
  vwifi.sys            - virtual adapter (VM only; not used on the Dell)
  README.txt           - this file
