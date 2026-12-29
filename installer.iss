; One script, one installer per plugin:  ISCC /DName=Trismigistus installer.iss
#ifndef Name
  #define Name "Azoth"
#endif

[Setup]
AppName={#Name}
AppVersion=1.1.0
AppPublisher=Muircat
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
CreateAppDir=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename={#Name}-Setup
OutputDir=dist
Compression=lzma2
SolidCompression=yes
LicenseFile=LICENSE
UninstallDisplayName={#Name} (VST3)
UninstallFilesDir={autopf}\{#Name}

[Files]
Source: "dist\{#Name}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Name}.vst3"; Flags: recursesubdirs ignoreversion

[Messages]
FinishedLabel={#Name} is installed. In FL Studio, open the Plugin Manager and choose Find installed plugins.
