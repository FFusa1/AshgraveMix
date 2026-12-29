; Inno Setup script: builds AshgraveMix-Setup.exe, which installs the VST3 to the standard Windows VST3 folder.
[Setup]
AppName=AshgraveMix
AppVersion=0.1.0
AppPublisher=Ashgrave
DefaultDirName={commonpf64}\AshgraveMix
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename=AshgraveMix-Setup
Compression=lzma2
SolidCompression=yes

[Files]
Source: "..\build\AshgraveMix_artefacts\Release\VST3\AshgraveMix.vst3\*"; DestDir: "{commoncf64}\VST3\AshgraveMix.vst3"; Flags: recursesubdirs ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\AshgraveMix.vst3"
