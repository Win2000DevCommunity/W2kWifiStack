WiFi Wizard - update 2  (security detection + honest connect) + diagnostic
===========================================================================

WHAT I FIXED
------------
1. Correct password was refused / wrong password "worked":
   The key dialog was validating EVERY secured network as WEP (5 or 13 characters),
   because the port only read the beacon's "privacy" bit. It now parses the real
   WPA / WPA2 (RSN) information elements from the beacon, so a WPA2 network asks for
   and accepts an 8-63 character passphrase - your correct password will go through.

2. Fake "Connected":
   The status was being flipped to "Connected" on a timer, without the adapter ever
   associating. It is now gated on a REAL association check (it reads the adapter's
   actual current network via OID_802_11_SSID) - it will not say Connected unless the
   card is genuinely on that network.

3. Wrong OID bug:
   The "current network" read was using 0x0D010204 (that OID is NETWORK_TYPE_IN_USE),
   not the real OID_802_11_SSID = 0x0D010102. Fixed - so the real association state is
   actually read now.

TO INSTALL
----------
   Run WiFiWizardSetup.exe. On the finish page tick "Do not restart now" if you don't
   want it to reboot. (If a previous version is installed, remove it first from
   Control Panel > Add/Remove Programs, or just install over it.)

PLEASE RUN THE DIAGNOSTIC AND SEND ME THE FILE
----------------------------------------------
   Run ndisq2.exe.  It writes  C:\wifidiag.txt  and pops a message box when done.
   Send me that file.

   It reports what YOUR adapter actually exposes: the beacon security info for each
   network (so I can confirm the new WPA2 detection matches your real networks), and
   the full list of OIDs the driver supports (the association + key OIDs). I need that
   to build the real "join a network" step the right way for your specific card.

HONEST NOTE ON "JOIN A NETWORK"
-------------------------------
   This build makes the UI tell the truth and fixes the password dialog. Actually
   joining a new network (making the card associate + do the WPA2 handshake) has to
   drive the adapter at a level Windows 2000 does not expose to normal programs - that
   is the next milestone, and the diagnostic above tells me exactly how to do it on
   your hardware. I would rather it honestly say "not connected" than lie.
