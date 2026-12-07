================================================================================
 WiFi Wizard - Update 26 : no more list flicker, speed in the balloon,
                           disconnect support, + the Dell verdict
================================================================================

1) THE LIST FLICKER ("eyes feel bad")  -- FIXED

   The connected row's "Connected" mark was being re-applied AND the whole window
   repainted every single second. That constant repaint is the flicker you saw.

   FIX: the mark is now applied ONCE and only re-applied if the list is actually
   rebuilt - and even then it repaints just the list row, with no full-window
   erase. In steady state there's now no repaint at all, so the list sits still.


2) THE TRAY BALLOON NOW SHOWS SPEED (debit), XP-style  -- ADDED

   The balloon now reads:   "Connected to <SSID>"  +  "Speed: <N> Mbps"
   and the hover tooltip shows the speed too. (It reads the card's real link speed
   via OID_GEN_LINK_SPEED, the same source XP uses.)


3) DISCONNECT  -- ADDED (and I need one readable log to perfect it)

   Before, "Disconnect" did nothing on real hardware: the old disconnect only
   spoke to the virtual test adapter, never the real card. This build adds a REAL
   disconnect that disassociates your card through the helper (OID_802_11_DISASSOCIATE),
   and wires it to the Disconnect action.

   One catch: the Compaq log you sent was saved in "best"/PPMd compression, which I
   can't open here, so I couldn't see the EXACT signal your Disconnect button sends.
   I wired disconnect to the most likely signal. If it works - great. If Disconnect
   still doesn't react, please resend  C:\van\wzx.log  as a PLAIN .txt (or a NORMAL
   -compression zip) right after you click Disconnect, and I'll make it exact - the
   log now prints "-> DISCONNECT ..." when it fires, so we'll see immediately.


4) THE DELL N5050  -- the honest verdict

   Your Dell log was decisive. We tell the card to join the network, and its driver
   answers 0xC0010016 (NDIS_STATUS_NOT_ACCEPTED) - "I won't accept that." It did the
   same to the reset command too. It accepts settings (scan, security mode) but
   REFUSES the actual "associate" and "disassociate" commands.

   That means the Dell Wireless 1702's driver reserves association control for
   itself and won't let our helper drive it. There's no software trick around a flat
   refusal at the driver level - the card simply won't be driven this way. The
   Compaq's Ralink card accepts these commands; the Dell's Broadcom card doesn't.

   The practical fix: use the SAME USB Wi-Fi adapter that works on the Compaq, on
   the Dell. Plug that USB Ralink stick into the Dell and it should connect exactly
   like the Compaq does - because what matters is the card, not the PC. The Dell's
   built-in card isn't usable with this method.


WHAT TO DO
--------------------------------------------------------------------------------
   1. Install on the Compaq (and the Dell if you want to try the USB-adapter idea).
   2. Compaq: the list should no longer flicker; the balloon should show the speed;
      try Disconnect - if it doesn't react, send a PLAIN C:\van\wzx.log.
   3. Dell: try the Compaq's USB Wi-Fi adapter in it.

   Everything from updates 12-25 is included.
================================================================================
