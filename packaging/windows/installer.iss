; Inno Setup script for NorthwestcoderAudioPlugins (Windows VST3 + Standalone)

#define MyAppName "NorthwestcoderAudioPlugins"
#define MyAppVersion "1.1.0"
#define MyAppPublisher "NorthwestcoderAudioPlugins"
#define MyAppURL "https://github.com/northwestcoder/NorthwestcoderAudioPlugins"

[Setup]
AppId={{8F3B2E1A-4C9D-4A7E-9B12-7E5C3D8A1F04}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=NorthwestcoderAudioPlugins-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin

[Types]
Name: "full"; Description: "Full installation (VST3 Plugins + Standalone Apps)"
Name: "vst3"; Description: "VST3 Plugins only"
Name: "custom"; Description: "Custom installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 Plugins (installed to Common Files\VST3)"; Types: full vst3 custom
Name: "standalone"; Description: "Standalone Applications"; Types: full custom

[Files]
Source: "..\..\artifacts\VST3\*"; DestDir: "{commoncf64}\VST3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\..\artifacts\Standalone\*"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Arpeggiator in the Style of"; Filename: "{app}\Arpeggiator in the Style of.exe"; Components: standalone
Name: "{group}\DayInTheLife"; Filename: "{app}\DayInTheLife.exe"; Components: standalone
Name: "{group}\DopplerSpace"; Filename: "{app}\DopplerSpace.exe"; Components: standalone
Name: "{group}\PitchCraft"; Filename: "{app}\PitchCraft.exe"; Components: standalone
Name: "{group}\Syrinx"; Filename: "{app}\Syrinx.exe"; Components: standalone
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
