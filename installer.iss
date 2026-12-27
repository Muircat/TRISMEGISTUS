[Setup]
AppName=Azoth
AppVersion=1.0.0
AppPublisher=Muircat
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
CreateAppDir=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=Azoth-Setup
OutputDir=dist
Compression=lzma2
SolidCompression=yes
LicenseFile=LICENSE
UninstallDisplayName=Azoth (VST3)
UninstallFilesDir={autopf}\Azoth

[Files]
Source: "dist\Azoth.vst3\*"; DestDir: "{commoncf64}\VST3\Azoth.vst3"; Flags: recursesubdirs ignoreversion

[Messages]
FinishedLabel=Azoth is installed. In FL Studio, open the Plugin Manager and choose Find installed plugins.
