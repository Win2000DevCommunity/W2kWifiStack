@echo off
setlocal
cd /d "%~dp0"

set "CL_EXE=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.41.34120\bin\Hostx86\x86\cl.exe"
set "LINK_EXE=D:\WINDDK\3790.1830\bin\x86\link.exe"
set "PATH=D:\WINDDK\3790.1830\bin\x86;%PATH%"

if not exist "%CL_EXE%" (echo Missing VS2022 x86 cl.exe & exit /b 1)
if not exist "%LINK_EXE%" (echo Missing WDK 3790 x86 link.exe & exit /b 1)

set "CF=/nologo /c /O1 /Gs999999 /Zl /GS- /Oi- /W3"
set "LF_WIN=/nologo /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /safeseh:no /entry:start"
set "LF_CON=/nologo /machine:x86 /subsystem:console,5.00 /osversion:5.00 /nodefaultlib /safeseh:no /entry:start"
set "LF_DLL=/nologo /dll /machine:x86 /subsystem:windows,5.00 /osversion:5.00 /nodefaultlib /safeseh:no /entry:DllMain"

echo [*] Compiling freestanding intrinsics...
"%CL_EXE%" %CF% sdk\intrin.c /Fointrin.obj || exit /b 1

echo [*] Building wzx.dll...
"%CL_EXE%" %CF% shims\wzx.c /Fowzx.obj || exit /b 1
"%LINK_EXE%" %LF_DLL% /def:wzx_msvc.def /out:wzx.dll wzx.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_advapi32.lib sdk\imp_user32.lib || exit /b 1

echo [*] Building ChooseWirelessNetwork (vanq.exe)...
"%CL_EXE%" %CF% vanq.c /Fovanq.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:vanq.exe vanq.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Building wifisvc.exe (headless service)...
"%CL_EXE%" %CF% /DHEADLESS_SVC wifisvc.c /Fowifisvc.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:wifisvc.exe wifisvc.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Building wifitray.exe...
"%CL_EXE%" %CF% wifisvc.c /Fowifitray.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:wifitray.exe wifitray.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_shell32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Building wifidbg.exe (WiFiDebug.exe)...
"%CL_EXE%" %CF% wifidbg.c /Fowifidbg.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:wifidbg.exe wifidbg.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Building wizcpl.cpl...
"%CL_EXE%" %CF% wizcpl.c /Fowizcpl.obj || exit /b 1
"%LINK_EXE%" %LF_DLL% /export:CPlApplet=_CPlApplet@16 /out:wizcpl.cpl wizcpl.obj wifi.res intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib || exit /b 1

echo [*] Building uninst.exe...
"%CL_EXE%" %CF% uninst.c /Founinst.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:uninst.exe uninst.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Building installer_stub.exe...
"%CL_EXE%" %CF% installer.c /Foinstaller.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:installer_stub.exe installer.obj setupwiz.res intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_gdi32.lib sdk\imp_advapi32.lib || exit /b 1

echo [*] Packing WiFiWizardSetup.exe...
python pack_installer.py || exit /b 1

echo [*] Verifying helper/test binaries compile cleanly...
set "HTMP=%TEMP%\wfwz_helpers"
if not exist "%HTMP%" mkdir "%HTMP%"
"%CL_EXE%" %CF% traywifi.c /Fotraywifi.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:"%HTMP%\traywifi.exe" traywifi.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_shell32.lib sdk\imp_advapi32.lib || exit /b 1
"%CL_EXE%" %CF% catwatson.c /Focatwatson.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\catwatson.exe" catwatson.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% replacef.c /Foreplacef.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\replacef.exe" replacef.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% ndisq2.c /Fondisq2.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:"%HTMP%\ndisq2.exe" ndisq2.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_advapi32.lib || exit /b 1
"%CL_EXE%" %CF% reghelper.c /Foreghelper.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:"%HTMP%\reghelper.exe" reghelper.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_advapi32.lib || exit /b 1
"%CL_EXE%" %CF% fileport.c /Fofileport.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\fileport.exe" fileport.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% ndisq.c /Fondisq.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\ndisq.exe" ndisq.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_advapi32.lib || exit /b 1
"%CL_EXE%" %CF% vwdiag.c /Fovwdiag.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\vwdiag.exe" vwdiag.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_advapi32.lib || exit /b 1
"%CL_EXE%" %CF% catlog.c /Focatlog.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\catlog.exe" catlog.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% nspage.c /Fonspage.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\nspage.exe" nspage.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% nsenum.c /Fonsenum.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\nsenum.exe" nsenum.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% trayq.c /Fotrayq.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:"%HTMP%\trayq.exe" trayq.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_shell32.lib || exit /b 1
"%CL_EXE%" %CF% ..\driver\vwctl.c /Fovwctl.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\vwctl.exe" vwctl.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% ..\driver\install_vwifi.c /Foinstall_vwifi.obj || exit /b 1
"%LINK_EXE%" %LF_CON% /out:"%HTMP%\install_vwifi.exe" install_vwifi.obj intrin.obj sdk\imp_kernel32.lib || exit /b 1
"%CL_EXE%" %CF% ..\driver\wlsetup.c /Fowlsetup.obj || exit /b 1
"%LINK_EXE%" %LF_WIN% /out:"%HTMP%\wlsetup.exe" wlsetup.obj intrin.obj sdk\imp_kernel32.lib sdk\imp_user32.lib sdk\imp_advapi32.lib || exit /b 1

rmdir /s /q "%HTMP%" 2>nul
del /q *.obj *.exp *.lib 2>nul
echo [*] ALL TARGETS BUILT AND PACKED CLEANLY!
