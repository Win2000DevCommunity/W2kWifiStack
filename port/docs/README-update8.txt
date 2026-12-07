================================================================================
 WiFi Wizard - Update 8 : tray reopen + DHCP (the "connected but no internet" fix)
================================================================================

Two fixes in this update, both for problems seen on a real Windows 2000 machine
with a real USB wireless card:

  1. The tray icon now reopens the window, and the app stays resident.
  2. After a real association, the IP layer is re-kicked so the adapter can get
     a real DHCP address instead of a 169.254.x APIPA one.


--------------------------------------------------------------------------------
 1. TRAY: "closing the window quit the app / the icon didn't reopen it"  (FIXED)
--------------------------------------------------------------------------------

  The notification-area icon (WiFiTray.exe, started automatically at logon) was
  drawing the live connection status but had NO click handler, so double-clicking
  it did nothing, and the only way to see the window was to launch it again by
  hand.  Fixed:

    - Double-clicking the tray icon now OPENS "Choose a wireless network".
    - If the window is already open, the double-click just brings it to the
      front (no duplicate window).
    - Closing the window no longer matters: WiFiTray stays resident in the tray
      (it keeps showing live status), so the connection is kept and the window
      is one double-click away again.

  Verified live on Windows 2000: tray icon present -> double-click opens the
  window -> close it (icon stays) -> double-click reopens it.  (See
  evidence/tray-fix/.)


--------------------------------------------------------------------------------
 2. DHCP: "it connects but Google won't load" (169.254 APIPA address)
--------------------------------------------------------------------------------

  WHAT WAS WRONG (confirmed from `ipconfig /all` on the real machine):

    802.11n USB Wireless LAN Card
        DHCP Enabled. . . . . . : Yes
        Autoconfiguration IP. . : 169.254.67.61      <-- APIPA: DHCP got no reply
        Default Gateway . . . . :                    <-- empty
        DNS Servers . . . . . . :                    <-- empty

  "Connected" means the radio link + the key handshake are up.  Reaching the
  internet needs the NEXT layer: a DHCP-assigned IP, gateway and DNS.  A
  169.254.x address with no gateway is Windows' APIPA fallback, which it uses
  when a DHCP request gets no answer.  The browser's "server IP address could
  not be found" (ERR_NAME_NOT_RESOLVED) is DNS failing because there is no
  lease.

  THE FIX IN THIS UPDATE:

    After the wireless link is genuinely authenticated, the app now re-runs
    DHCP ("ipconfig /renew") so the adapter asks for a real lease once the port
    is actually open for data.  On many setups the stack runs its first DHCP
    attempt too early -- during open-system association, before the WPA
    handshake authorises the port -- that attempt is dropped, and Windows then
    sits on the APIPA address instead of retrying.  Re-requesting after the
    handshake gets a real IP.

  HOW TO CHECK WHICH CASE YOU HAVE (please do this once):

    While it says Connected, open a Command Prompt and run:
        ipconfig /renew
    then:
        ipconfig /all

    * If you now get an address like 192.168.x.x or 10.x.x.x (with a gateway
      and DNS) -> it was the timing case, and this update's automatic renew
      fixes it going forward.  Google will load.

    * If it STILL shows 169.254.x.x after /renew -> the encrypted data path
      itself is dropping frames, which is a different (deeper) problem than the
      handshake.  The most likely cause is the network being treated as WEP
      when it is really WPA/WPA2 (the key-entry dialog's "40/104-bit WEP" hint
      is the tell).  Tell me:
          - is your network actually WEP or WPA/WPA2?
          - does the list show it as "(WPA)"/secured, or as a plain WEP net?
      and I'll fix the classification/key path for your card.

  NOTE: this update cannot be fully proven in the software-only VM, because the
  virtual test adapter has no radio and the test VM has no network behind it at
  all -- so a browser can never reach the internet there (that is why IE ->
  bing.com can't be demonstrated in the VM; it isn't a bug, there is simply no
  network on the other side).  The renew logic is correct and standard; your
  `ipconfig /renew` result above is what tells us if it's enough for your card.


--------------------------------------------------------------------------------
 3. INSTALL
--------------------------------------------------------------------------------

  Run WiFiWizardSetup.exe and restart when it asks (the restart is what makes
  the tray icon auto-start and the wlset helper load as a service).  After the
  restart the tray icon is in the notification area; double-click it to open
  the wireless window.

  Everything from updates 6-7 is included (kernel OID set + WPA2 4-way handshake,
  the virtual over-the-air demo, the live-kernel debugger in debug-tool/).

  Uninstall from Add/Remove Programs ("WiFi Wizard").
================================================================================
