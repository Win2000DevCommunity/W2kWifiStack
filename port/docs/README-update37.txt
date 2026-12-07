================================================================================
 WiFi Wizard - Update 37 : the two left-hand links are real dialogs now
                           (reverse-engineered from XP's wzcdlg + netshell)
================================================================================

Great news that disconnect is solid on the Compaq now. This update does the
other thing you asked for: the two links in the left-hand "Related Tasks" panel
of the wireless window --

      *  Change the order of preferred networks
      *  Change advanced settings

-- used to just pop a little "not available on Windows 2000" message. They now
open real, working dialogs, modelled exactly on what XP shows.


HOW XP DOES IT  (the reverse-engineering)
--------------------------------------------------------------------------------
   I pulled the symbols out of XP's wzcdlg.dll and netshell.dll and traced the
   clicks:

   * In wzcdlg.dll, the wireless window (class CWZCQuickCfg) handles the two
     links in OnTaskPreferredNetwork() and OnTaskProperties(). Each one simply
     closes the window with a code -- 0x1b63 for "preferred networks", 0x1b69
     for "advanced" -- and hands control back to whoever opened the window.

   * On XP that caller is netshell.dll, which then opens its "Wireless Networks"
     property sheet (class CWZeroConfPage): the list of preferred networks with
     Move Up / Move Down, and an Advanced button (class AdvancedDialogProc) with
     the "networks to access" choices and the auto-connect checkbox.

   The catch: that netshell property sheet is wired to XP's connection-manager
   COM, which Windows 2000 doesn't have -- that's the real reason it couldn't
   just be shown, and why it used to fall back to a message. So I rebuilt the
   two dialogs to look and behave like XP's, but driven directly by our own
   saved-network store instead of the missing COM.


WHAT YOU GET NOW
--------------------------------------------------------------------------------
   Change the order of preferred networks:
      A dialog listing your saved networks. Select one and use "Move up" /
      "Move down" to set the order, or "Remove" to forget a saved network.
      The order is the priority the background service uses when it decides
      which saved network to join at boot -- top of the list wins. (Matches
      XP's "connect to available networks in the order listed below".)

   Change advanced settings:
      XP's "Advanced" dialog -- "Networks to access":
         * Any available network (access point preferred)   [default]
         * Access point (infrastructure) networks only
         * Computer-to-computer (ad hoc) networks only
      plus "Automatically connect to non-preferred networks".
      These are saved and honored by the background service's auto-connect:
      with the checkbox on, it will also join an open network that isn't in
      your saved list; left off (the XP default) it sticks to your saved ones.


WHAT TO DO
--------------------------------------------------------------------------------
   Install update 37 on the Compaq (it replaces the files and restarts the
   service + tray). Then open the wireless window and try the two left-hand
   links:
      1. "Change the order of preferred networks" -> reorder / remove, OK.
      2. "Change advanced settings" -> pick a policy, OK.
   Neither should show the old "not available" message any more.

   If you reorder your saved networks, the background service picks up the new
   order within a few seconds (and at the next boot), so the top-most saved
   network that is in range is the one it connects to.

   The disconnect fix and everything else from update 36 is unchanged.

   Logs, as always:  C:\van\wzx.log  (the wireless UI + dialogs)
                     C:\van\wifisvc.log  (the service + auto-connect)


Files in this zip:
   WiFiWizardSetup.exe   the installer (run this on the Compaq)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
