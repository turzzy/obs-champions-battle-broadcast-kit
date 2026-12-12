[Setup]
AppId={#PluginId}
AppName={#ProductName}
AppVersion={#ProductVersion}
AppPublisher={#Publisher}
AppPublisherURL={#ProjectUrl}
DefaultDirName={commonappdata}\obs-studio\plugins\{#PluginId}
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=no
WizardStyle=modern
PrivilegesRequired=admin
MinVersion=10.0
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
CloseApplications=yes
RestartApplications=no
LanguageDetectionMethod=uilanguage
ShowLanguageDialog=no
UsePreviousLanguage=no
Compression=lzma2
SolidCompression=yes

[Languages]
; English is the fallback when neither language matches the Windows display language.
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "ja"; MessagesFile: "compiler:Languages\Japanese.isl"

[Files]
; OBS 33+ looks in the plugin root. OBS 31 and 32 look in bin\64bit.
; OBS 33+ skips the legacy DLL when the new layout loads successfully.
Source: "{#StagedPlugin}\bin\64bit\{#PluginId}.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StagedPlugin}\bin\64bit\{#PluginId}.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#StagedPlugin}\data\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs
