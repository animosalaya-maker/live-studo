; live.studio installer (Inno Setup 6)
; Built by CI:  ISCC.exe /DSourceDir=<package folder> /DAppVersion=<x.y.z> live-studio.iss

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\package"
#endif

#define AppName "live.studio"
#define AppExe "bin\64bit\live.studio.exe"

[Setup]
AppId={{6C1E2C55-6F2B-4B4E-9F0B-1F5A2E8C7D10}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=live.studio
DefaultDirName={autopf}\live.studio
DefaultGroupName=live.studio
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputBaseFilename=live.studio-{#AppVersion}-setup
OutputDir=output
SetupIconFile=..\resources\icons\app.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\LICENSE
CloseApplications=yes

[Languages]
Name: "arabic"; MessagesFile: "compiler:Languages\Arabic.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "أيقونة على سطح المكتب"; GroupDescription: "اختصارات:"
Name: "recordicon"; Description: "اختصار «تسجيل فوري» (Ctrl+Alt+R): يفتح البرنامج ويبلّش التسجيل"; GroupDescription: "اختصارات:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\..\vc_redist.x64.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall skipifsourcedoesntexist

[Icons]
Name: "{group}\live.studio"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}\bin\64bit"
Name: "{group}\live.studio — تسجيل فوري"; Filename: "{app}\{#AppExe}"; Parameters: "--record"; WorkingDir: "{app}\bin\64bit"
Name: "{group}\إزالة live.studio"; Filename: "{uninstallexe}"
Name: "{autodesktop}\live.studio"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}\bin\64bit"; Tasks: desktopicon
Name: "{autodesktop}\live.studio — تسجيل فوري"; Filename: "{app}\{#AppExe}"; Parameters: "--record"; WorkingDir: "{app}\bin\64bit"; HotKey: ctrl+alt+r; Tasks: recordicon

[Run]
Filename: "{tmp}\vc_redist.x64.exe"; Parameters: "/install /quiet /norestart"; StatusMsg: "تثبيت مكتبات Visual C++…"; Flags: waituntilterminated skipifdoesntexist
; virtual camera (DirectShow filter shipped with libobs' win-dshow plugin)
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module64.dll"""; Flags: runhidden skipifdoesntexist
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module32.dll"""; Flags: runhidden skipifdoesntexist
Filename: "{app}\{#AppExe}"; Description: "شغّل live.studio"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module64.dll"""; Flags: runhidden; RunOnceId: "vcam64"
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\data\obs-plugins\win-dshow\obs-virtualcam-module32.dll"""; Flags: runhidden; RunOnceId: "vcam32"
