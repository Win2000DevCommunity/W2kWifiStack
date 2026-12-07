================================================================================
 WiFi Wizard - Update 38 : Wireless Network Setup Wizard in Control Panel,
                           with the real XP icon
================================================================================

You asked for the setup to show up in Control Panel with an icon like XP's --
and you pointed me straight at it (resource #298 in xpsp2res.dll). That's
exactly what I used.


WHAT'S NEW
--------------------------------------------------------------------------------
   Control Panel now has a "Wireless Network Setup Wizard" item, just like XP:

      * Name:  Wireless Network Setup Wizard
      * Below it: "Set up a wireless network for a home or small office"
      * Icon:  the GENUINE XP wireless icon -- the little USB wireless adapter
               with the green signal waves. It's not a look-alike I drew; it's
               the actual icon (RT_ICON #297/#298/#299) pulled out of
               xpsp2res.dll, which already ships with WiFi Wizard, so Control
               Panel shows the 16/32/48-pixel sizes exactly like XP does.

   Double-clicking it opens the Wireless Network Setup Wizard -- the same
   "Welcome to the Wireless Network Setup Wizard" screen XP shows.


HOW IT WORKS (so you know it's honest)
--------------------------------------------------------------------------------
   * The icon is embedded as a normal icon resource inside wizcpl.cpl and loaded
     the standard Control Panel way (LoadIcon). My first attempt built the icon a
     different way that Windows 2000 quietly rejected (it fell back to the generic
     page icon) -- I caught that in the VM and switched to the resource method,
     which renders correctly.
   * Double-click launches ChooseWirelessNetwork.exe with a "/setup" switch, and
     the program then runs wzcdlg's wizard (FlashConfigRunWizard) -- the exact
     same wizard the "Set up a wireless network for a home or small office" link
     in the wireless window already opens.


TESTED IN THE WINDOWS 2000 VM
--------------------------------------------------------------------------------
   I verified this end to end in the W2K VM before sending it:
      1. Control Panel shows "Wireless Network Setup Wizard" with the real XP
         wireless-adapter icon and the correct description. (PROOF-cpl-icon-name)
      2. Launching it opens the Wireless Network Setup Wizard. (PROOF-setup-wizard)


WHAT TO DO
--------------------------------------------------------------------------------
   Install update 38 on the Compaq. Then open Control Panel -- you should see
   "Wireless Network Setup Wizard" with the green wireless icon, and
   double-clicking it opens the wizard.

   Everything from update 37 (the two left-panel dialogs) and update 36 (the
   disconnect fix) is unchanged.


Files in this zip:
   WiFiWizardSetup.exe   the installer (run this on the Compaq)
   wlset.sys             kernel helper (also inside the installer; here spare)
   vwifi.sys             virtual adapter -- ONLY for the test VM, not the Compaq
   README.txt            this file
================================================================================
