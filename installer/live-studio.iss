; Livey Studio installer (exe and data folders keep the live.studio name, so updates and old settings carry over)
; (Inno Setup 6)
; Built by CI:  ISCC.exe /DSourceDir=<package folder> /DAppVersion=<x.y.z> live-studio.iss

#ifndef AppVersion
  #define AppVersion "0.2.3"
#endif
#ifndef SourceDir
  #define SourceDir "..\package"
#endif

#define AppName "Livey Studio"
#define AppExe "bin\64bit\live.studio.exe"

[Setup]
AppId={{6C1E2C55-6F2B-4B4E-9F0B-1F5A2E8C7D10}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Livey
DefaultDirName={autopf}\live.studio
DefaultGroupName=Livey Studio
DisableProgramGroupPage=yes
UsePreviousGroup=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputBaseFilename=LiveyStudio-{#AppVersion}-setup
OutputDir=output
SetupIconFile=..\resources\icons\app.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\LICENSE
CloseApplications=yes
; only our own programs: apps that merely load the virtual camera (Chrome…) are not asked to close
CloseApplicationsFilter=*.exe

[Languages]
Name: "arabic"; MessagesFile: "compiler:Languages\Arabic.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "أيقونة على سطح المكتب"; GroupDescription: "اختصارات:"
Name: "recordicon"; Description: "اختصار «تسجيل فوري» (Ctrl+Alt+R): يفتح البرنامج ويبلّش التسجيل"; GroupDescription: "اختصارات:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "obs-virtualcam-module*.dll"; Flags: ignoreversion recursesubdirs createallsubdirs
; the virtual camera is loaded by any app that lists cameras (Chrome, NVIDIA Broadcast…): if it is in use it is replaced at the next restart instead of stopping setup
Source: "{#SourceDir}\data\obs-plugins\win-dshow\obs-virtualcam-module*.dll"; DestDir: "{app}\data\obs-plugins\win-dshow"; Flags: ignoreversion restartreplace uninsrestartdelete skipifsourcedoesntexist
Source: "{#SourceDir}\..\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall skipifsourcedoesntexist

; shortcuts from versions before the Livey Studio name
[InstallDelete]
Type: files; Name: "{autoprograms}\live.studio\live.studio.lnk"
Type: files; Name: "{autoprograms}\live.studio\live.studio — تسجيل فوري.lnk"
Type: files; Name: "{autoprograms}\live.studio\إزالة live.studio.lnk"
Type: dirifempty; Name: "{autoprograms}\live.studio"
Type: files; Name: "{autodesktop}\live.studio.lnk"
Type: files; Name: "{autodesktop}\live.studio — تسجيل فوري.lnk"

[Icons]
Name: "{group}\Livey Studio"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}\bin\64bit"
Name: "{group}\Livey Studio — تسجيل فوري"; Filename: "{app}\{#AppExe}"; Parameters: "--record"; WorkingDir: "{app}\bin\64bit"
Name: "{group}\إزالة Livey Studio"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Livey Studio"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}\bin\64bit"; Tasks: desktopicon
Name: "{autodesktop}\Livey Studio — تسجيل فوري"; Filename: "{app}\{#AppExe}"; Parameters: "--record"; WorkingDir: "{app}\bin\64bit"; HotKey: ctrl+alt+r; Tasks: recordicon

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "تثبيت مكتبات Visual C++…"; Flags: waituntilterminated skipifdoesntexist
; virtual camera (DirectShow filter shipped with libobs' win-dshow plugin)
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module64.dll"""; Flags: runhidden skipifdoesntexist
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module32.dll"""; Flags: runhidden skipifdoesntexist
Filename: "{app}\{#AppExe}"; Description: "شغّل Livey Studio"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module64.dll"""; Flags: runhidden; RunOnceId: "vcam64"
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module32.dll"""; Flags: runhidden; RunOnceId: "vcam32"
