; Inno Setup 6.3+ script. Produces Installer\Output\KENE_Setup.exe
; Build the plugin first (build_windows.bat does both steps).

#define AppName "KENE Scratch Generator"
#define Publisher "KENE Audio"
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef Vst3Dir
  #define Vst3Dir "..\build\KeneScratchGenerator_artefacts\Release\VST3\KENE Scratch Generator.vst3"
#endif

[Setup]
AppId={{8F3C6E1A-5B7D-4C2E-9A41-2D6F0B9E7C13}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#Publisher}
DefaultDirName={autopf}\KENE Audio\Scratch Generator
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=Output
OutputBaseFilename=KENE_Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName}

[Languages]
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[InstallDelete]
; Remove files from an older version before copying the new bundle.
Type: filesandordirs; Name: "{commoncf64}\VST3\KENE Scratch Generator.vst3"

[Files]
Source: "{#Vst3Dir}\*"; DestDir: "{commoncf64}\VST3\KENE Scratch Generator.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\Resources\Inter-LICENSE.txt"; DestDir: "{app}\licenses"; Flags: ignoreversion

[UninstallDelete]
Type: dirifempty; Name: "{commoncf64}\VST3\KENE Scratch Generator.vst3"
