; DarkFront HD 安装程序（NSIS 3）。用法：makensis -DVERSION=1.3.0 packaging/windows/setup.nsi
; 只为当前用户安装，不需要管理员权限；Windows 7 SP1 起、64 位
Unicode true
!ifndef VERSION
  !error "请加上 -DVERSION=版本号"
!endif
!include MUI2.nsh
!include x64.nsh
!include WinVer.nsh
!include FileFunc.nsh
!define APP "DarkFront HD"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\DarkFrontHD"
!cd "../.."  ; makensis 先进入脚本所在的目录，这里回到项目根目录
Name "${APP}"
OutFile "build\windows\DarkFront-HD-${VERSION}-Windows-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\${APP}"
InstallDirRegKey HKCU "${KEY}" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
ManifestSupportedOS all
BrandingText "${APP} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "${APP} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "MIT licence"

!define MUI_ICON "packaging\windows\DarkFrontHD.ico"
!define MUI_UNICON "packaging\windows\DarkFrontHD.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "packaging\windows\side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "packaging\windows\side.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TEXT "$(TXT_WELCOME)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\DarkFrontHD.exe"
!define MUI_FINISHPAGE_TEXT "$(TXT_FINISH)"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\Manual.html"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(TXT_MANUAL)"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"

LangString TXT_WELCOME ${LANG_ENGLISH} "This installs the HD player for the 1998 strategy game Metal Knight: Dark Front.$\r$\n$\r$\nThe game itself is not included. At the first start the program asks for your own copy (the installed game folder, a folder with disc images, or an archive) and prepares it on this computer.$\r$\n$\r$\nNo administrator rights are needed."
LangString TXT_WELCOME ${LANG_SIMPCHINESE} "将安装 1998 年即时战略游戏《铁甲风暴：黑色战线》的高清版播放程序。$\r$\n$\r$\n本程序不含游戏本身。第一次启动时请选择您自己的那份游戏：游戏文件夹、光盘映像或压缩包都可以。$\r$\n$\r$\n不需要管理员权限。"
LangString TXT_FINISH ${LANG_ENGLISH} "DarkFront HD is installed. Have your copy of the game ready for the first start.$\r$\n$\r$\nFull screen / window: Alt+Enter. Quit: Alt+F4."
LangString TXT_FINISH ${LANG_SIMPCHINESE} "DarkFront HD 已经装好。第一次启动时请准备好您自己的那份游戏。$\r$\n$\r$\n全屏 / 窗口：Alt+Enter。退出：Alt+F4。"
LangString TXT_MANUAL ${LANG_ENGLISH} "Open the manual (first start, keys, settings)"
LangString TXT_MANUAL ${LANG_SIMPCHINESE} "打开使用说明（第一次启动、按键、设置）"
LangString LNK_MANUAL ${LANG_ENGLISH} "${APP} Manual"
LangString LNK_MANUAL ${LANG_SIMPCHINESE} "${APP} 使用说明"
LangString TXT_OLDWIN ${LANG_ENGLISH} "DarkFront HD needs a 64-bit Windows 7 (Service Pack 1) or newer."
LangString TXT_OLDWIN ${LANG_SIMPCHINESE} "DarkFront HD 需要 64 位的 Windows 7（Service Pack 1）或更新的系统。"
LangString TXT_RUNNING ${LANG_ENGLISH} "DarkFront HD is still running. Please quit it first, then click Retry."
LangString TXT_RUNNING ${LANG_SIMPCHINESE} "DarkFront HD 还在运行。请先退出，再点“重试”。"
LangString TXT_DATA ${LANG_ENGLISH} "Also delete the prepared game files and your saved games?$\r$\n$\r$\nFolder: $LOCALAPPDATA\DarkFront HD$\r$\n$\r$\nChoose No to keep them."
LangString TXT_DATA ${LANG_SIMPCHINESE} "是否同时删除已准备好的游戏文件和您的存档？$\r$\n$\r$\n文件夹：$LOCALAPPDATA\DarkFront HD$\r$\n$\r$\n选“否”则保留。"

Function .onInit
  ${IfNot} ${AtLeastWin7}
  ${OrIfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "$(TXT_OLDWIN)" /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section
  SetOutPath "$INSTDIR"
retry:
  ClearErrors
  Delete "$INSTDIR\DarkFrontHD.exe"
  ${If} ${Errors}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(TXT_RUNNING)" /SD IDCANCEL IDRETRY retry
    Abort
  ${EndIf}
  File "build\windows\app\DarkFrontHD.exe"
  File "build\windows\app\SDL2.dll"
  File "build\windows\app\assets.pak"
  File "build\windows\app\Manual.html"
  File "build\windows\app\README.txt"
  File "build\windows\app\LICENSE.txt"
  File "build\windows\app\THIRD_PARTY_NOTICES.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\DarkFrontHD.exe"
  CreateShortcut "$SMPROGRAMS\$(LNK_MANUAL).lnk" "$INSTDIR\Manual.html"
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\DarkFrontHD.exe"
  WriteRegStr HKCU "${KEY}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\DarkFrontHD.exe"
  WriteRegStr HKCU "${KEY}" "Publisher" "DarkFront HD contributors"
  WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKCU "${KEY}" "EstimatedSize" "$0"
SectionEnd

Section "Uninstall"
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(TXT_DATA)" /SD IDNO IDNO keep
  RMDir /r "$LOCALAPPDATA\DarkFront HD"
keep:
  Delete "$INSTDIR\DarkFrontHD.exe"
  Delete "$INSTDIR\SDL2.dll"
  Delete "$INSTDIR\assets.pak"
  Delete "$INSTDIR\Manual.html"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP} Manual.lnk"  ; 卸载时的语言可能和安装时不同，两个名字都删
  Delete "$SMPROGRAMS\${APP} 使用说明.lnk"
  Delete "$DESKTOP\${APP}.lnk"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
