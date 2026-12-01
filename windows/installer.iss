#ifndef AppVersion
#define AppVersion "0.3.2"
#endif
[Setup]
AppId={{65E76C2D-86B3-4827-9092-5157EE0F4200}
AppName=Aether
AppVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\Aether
DefaultGroupName=Aether
PrivilegesRequired=lowest
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
MinVersion=10.0.19041
OutputDir=..\dist
OutputBaseFilename=Aether-v{#AppVersion}-Windows-x86_64
Compression=lzma2
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
UninstallDisplayIcon={app}\Aether.exe
[Files]
Source: "publish\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "MicrosoftEdgeWebview2Setup.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall
[Icons]
Name: "{autoprograms}\Aether"; Filename: "{app}\Aether.exe"
Name: "{autodesktop}\Aether"; Filename: "{app}\Aether.exe"
[Run]
Filename: "{tmp}\MicrosoftEdgeWebview2Setup.exe"; Parameters: "/silent /install"; StatusMsg: "Preparing Microsoft WebView2"; Flags: waituntilterminated; Check: NeedsRuntime
[Registry]
Root: HKCU; Subkey: "Software\Classes\AetherURL"; ValueType: string; ValueName: ""; ValueData: "Aether URL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\AetherURL"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\AetherURL\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Aether.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether"; ValueType: string; ValueName: ""; ValueData: "Aether"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Aether.exe"""
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Aether"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Aether browser"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "AetherURL"
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\Aether\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "AetherURL"
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "Aether"; ValueData: "Software\Clients\StartMenuInternet\Aether\Capabilities"; Flags: uninsdeletevalue
[Code]
function NeedsRuntime: Boolean;
var Version: String;
begin
  Result := True;
  if RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', Version) then
    Result := (Version = '') or (Version = '0.0.0.0')
  else if RegQueryStringValue(HKCU, 'SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}', 'pv', Version) then
    Result := (Version = '') or (Version = '0.0.0.0');
end;
