================================================================================
 WiFi Wizard - Update 45 : the connection fix -- stop the service from killing
                           the WPA handshake
================================================================================

WHAT WAS ACTUALLY HAPPENING (from your kernel trace)
--------------------------------------------------------------------------------
   Your card DOES start connecting. The trace shows it associate (MEDIA_CONNECT)
   and begin the WPA 4-way handshake. Then, a fraction of a second later, the
   background service fires a Wi-Fi SCAN -- and a scan forces the radio to leave
   your access point's channel. The half-finished handshake dies on the spot
   (MEDIA_DISCONNECT), the service sees "not connected" and scans again, and it
   loops like that forever. That's why it never finishes connecting.

   Why the service scanned at the worst possible moment: during the handshake
   the card is associated but hasn't confirmed the network name yet, and the
   service was deciding "am I connected?" purely by that name. Seeing it blank,
   it assumed the card was idle and scanned -- right on top of the handshake.

   This also explains why connecting through the wizard stopped working once the
   service was running: the wizard already knows to leave the radio alone during
   a handshake, but the *service* was scanning in the background and knocking the
   wizard's handshake off the air.


THE FIX
--------------------------------------------------------------------------------
   The service now asks the card the direct question -- "are you connected right
   now?" (the media-connect state) -- instead of guessing from the network name.
   While the card is connected OR in the middle of a handshake, the service does
   NOT scan and does NOT re-arm the radio. It leaves it completely alone so the
   handshake can finish. Only when the card is genuinely idle does it scan and
   reconnect.

   This is the same rule the wizard already follows; the service just wasn't
   following it. With both of them off the radio during the handshake, the
   4-way exchange has a clear shot to complete.

   (Also still in here from the last build: the service's BSSID fallback, so it
   can set the network on a card that refuses the plain "set SSID", and a slower
   retry so it isn't hammering the card.)


HONEST NOTE
--------------------------------------------------------------------------------
   The test VM can't reproduce this -- its virtual card doesn't do a real WPA
   handshake -- so I can't show it to you working on identical hardware. But the
   cause is clear and specific in your trace (scan -> radio leaves channel ->
   handshake dies), and this removes it.

   Install the full WiFiWizardSetup.exe and reboot. Once the card settles it
   should hold the link. If it still drops, grab C:\van\wlset-live.log again: if
   you now see the handshake get PAST the first couple of messages (more EAPOL
   back-and-forth, then it stays up) we're on the right track; if it still dies
   right after the first exchange with no scan in between, then the card is
   rejecting our handshake for a key reason and that's the next thing I chase.


Files in this zip:
   WiFiWizardSetup.exe   full installer (updates 36-45) -- use this one
   wifisvc.exe           headless service  (keep beside wifitray.exe)
   wifitray.exe          tray icon         (keep beside wifisvc.exe)
   wlset.sys             kernel helper (spare; also inside the installer)
   vwifi.sys             virtual adapter -- test VM only, NOT the Dell
   README.txt            this file
================================================================================
