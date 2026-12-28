[Setup]
AppName=Sample Manager
AppVersion=1.0.0
DefaultDirName={autopf}\Sample Manager
DefaultGroupName=Sample Manager
OutputDir=..\salida
OutputBaseFilename=SampleManager-Instalador
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
UninstallDisplayIcon={app}\Sample Manager.exe
SetupIconFile=..\assets\icono.ico

[Types]
Name: "full"; Description: "Programa y VST3"
Name: "custom"; Description: "Personalizada"; Flags: iscustom

[Components]
Name: "app"; Description: "Programa (.exe)"; Types: full custom
Name: "vst3"; Description: "Plugin VST3"; Types: full custom

[Files]
Source: "..\dist\Sample Manager.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "..\dist\Sample Manager.vst3\*"; DestDir: "{commoncf64}\VST3\Sample Manager.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Sample Manager"; Filename: "{app}\Sample Manager.exe"; Components: app
Name: "{autodesktop}\Sample Manager"; Filename: "{app}\Sample Manager.exe"; Components: app
