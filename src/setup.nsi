Unicode true
!include x64.nsh
Name "REELKULT"
OutFile "REELKULT_Setup.exe"
RequestExecutionLevel admin
VIProductVersion 3.7.0.0
VIAddVersionKey CompanyName "Giadaa"
VIAddVersionKey FileDescription "REELKULT Setup"
VIAddVersionKey FileVersion 3.7.0
VIAddVersionKey LegalCopyright "Giadaa"
!define U "Software\Microsoft\Windows\CurrentVersion\Uninstall\REELKULT"
Page instfiles
Section
  SetRegView 64
  SetOutPath "$COMMONFILES64\VST3"
  Delete "$COMMONFILES64\VST3\BeatFrame916.vst3"
  ClearErrors
  Delete "$COMMONFILES64\VST3\RecordBoy.vst3"
  IfErrors 0 +3
    MessageBox MB_OK "Close FL Studio and run setup again."
    Abort
  RMDir /r "$PROGRAMFILES64\Record Boy"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\RecordBoy"
  File ..\REELKULT.vst3
  IfErrors 0 +3
    MessageBox MB_OK "Close FL Studio and run setup again."
    Abort
  SetOutPath "$PROGRAMFILES64\REELKULT"
  File VST3_LICENSE.txt
  File FONT_LICENSES.txt
  File zernio.ps1
  WriteUninstaller "$OUTDIR\Uninstall.exe"
  WriteRegStr HKLM "${U}" DisplayName "REELKULT"
  WriteRegStr HKLM "${U}" Publisher "Giadaa"
  WriteRegStr HKLM "${U}" UninstallString '"$OUTDIR\Uninstall.exe"'
SectionEnd
Section Uninstall
  SetRegView 64
  Delete "$COMMONFILES64\VST3\REELKULT.vst3"
  RMDir /r "$PROGRAMFILES64\REELKULT"
  DeleteRegKey HKLM "${U}"
SectionEnd
