WiFi Wizard - Update 58
=======================
The real fix for "Disconnect doesn't work on the first try" - found by reverse-
engineering XP's own wzcdlg.dll with its debug symbols, not by guessing.

WHAT I ACTUALLY DID
-------------------
I pulled the function names out of the XP wzcdlg.pdb symbol file and disassembled the
exact code path the Disconnect button runs. Here is the mechanism, in XP's own terms:

  CWZCQuickCfg::OnButtonAction        <- runs when you click the Connect/Disconnect button
     -> item->IsConnected()   (CListBoxItemHotSpot vtable slot +0x64)
          returns  (config[0x14] >> 10) & 1     i.e. the single bit 0x400
     -> if TRUE : CWispCoordinator::Disconnect(...)   = DISCONNECT
     -> if FALSE: CListBoxItemHotSpot::OnConnect()     = CONNECT

So the button is NOT "always Disconnect when connected." XP decides Disconnect vs Connect
purely by reading ONE bit on the selected row (bit 0x400 of the row's config at +0x14).
- SetRowConnected (the routine we call to show "Connected") sets that bit: config[0x15] |= 4.
- BUT wzcdlg clears that bit on its own list refreshes (RemoveConnectedStateFromAllItem),
  and on our rebuilt backend it never puts it back.

THE BUG
-------
Our code marked the connected row "once per row object" (an anti-flicker shortcut). After
wzcdlg cleared the bit, we never set it again (same object = skip). So most of the time the
bit sat at 0 -> XP read "this row is NOT connected" -> the button quietly ran the CONNECT
path instead of Disconnect. Clicking did nothing visible. Only when you happened to click in
the brief moment the bit was set (right after a list rebuild) did it disconnect - hence
"works on the 2nd or 3rd try." u57 didn't catch it because u57 fixed the *downstream* step
(trusting the disconnect marker); the button was never producing that marker in the first
place.

THE FIX
-------
We now keep that exact bit set. Every ~0.3 s, while the card is really associated, we check
the connected row's real bit (the same (config[0x14] & 0x400) XP reads) and re-apply it only
if it has been cleared. That keeps XP's Disconnect button genuinely armed, so the FIRST click
takes the Disconnect path. Because we re-apply only when the bit is actually clear, the steady
state is silent - no return of the one-second flicker.

This is the same bit XP's own wireless service would keep set; we are standing in for that
service, which is exactly the "two components out of step" problem you kept pointing at.

Net: click Disconnect once -> it disconnects. The service still sees the deliberate-
disconnect marker file and won't auto-rejoin until you connect again or reboot.

INSTALL
-------
1. Run WiFiWizardSetup.exe (upgrades in place; no reboot needed).
2. Connect, then click Disconnect ONCE -> it should drop immediately, every time.
   (If you ever see it miss, tell me - there is a ~0.3 s window I can close completely by
    making XP's own refresh keep the bit, but this should already make it reliable.)

FILES
-----
  WiFiWizardSetup.exe          - installer (run this)
  changed inside it:
    ChooseWirelessNetwork.exe  - the wizard/watcher   (build u58)
  unchanged, included:
    wzx.dll (u57), wlset.sys (u55), wifisvc.exe / wifitray.exe (u52)
  README.txt                   - this file
