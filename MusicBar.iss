[Setup]
AppId=MusicBar.qonty27
AppName=MusicBar
AppVerName=MusicBar
UninstallDisplayName=MusicBar
AppVersion={#AppVersion}
VersionInfoVersion={#NumericVersion}.0
VersionInfoProductVersion={#NumericVersion}.0
VersionInfoProductTextVersion={#AppVersion}
VersionInfoProductName=MusicBar
DefaultDirName={localappdata}\Programs\MusicBar
DisableDirPage=no
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
OutputDir=dist
OutputBaseFilename=MusicBar-{#AppVersion}-x64-setup
UninstallDisplayIcon={app}\MusicBar.exe
SetupIconFile=MusicBar.ico
WizardStyle=modern
AppMutex=Local\MusicBar.Single
CloseApplications=yes
RestartApplications=no
Compression=lzma2

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Messages]
SetupWindowTitle=%1

[Tasks]
Name: "startmenu"; Description: "{cm:StartMenuShortcut}"
Name: "desktopicon"; Description: "{cm:DesktopShortcut}"; Flags: unchecked

[Files]
Source: "{#Stage}\MusicBar.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\MusicBar.defaults.ini"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\MusicBar.installed"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Stage}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{userprograms}\MusicBar"; Filename: "{app}\MusicBar.exe"; WorkingDir: "{app}"; Tasks: startmenu
Name: "{userdesktop}\MusicBar"; Filename: "{app}\MusicBar.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\MusicBar.exe"; Description: "{cm:LaunchProgram,MusicBar}"; Flags: nowait postinstall skipifsilent

[CustomMessages]
english.StartMenuShortcut=Create a shortcut in the Start menu
russian.StartMenuShortcut=Создать ярлык в меню «Пуск»
english.DesktopShortcut=Create a shortcut on the desktop
russian.DesktopShortcut=Создать ярлык на рабочем столе
english.Purge=Delete MusicBar local settings, shared registry preferences and timed dislikes for this Windows user? This affects other copies too. The saved account remains in Windows Credential Manager.
russian.Purge=Удалить локальные настройки MusicBar, общие параметры реестра и таймеры дизлайков этого пользователя Windows? Это затронет и другие копии. Аккаунт останется в диспетчере учётных данных Windows.

[Code]
procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  RunPath, Cmd: String;
begin
  if Step <> usPostUninstall then exit;
  RunPath := 'Software\Microsoft\Windows\CurrentVersion\Run';
  if RegQueryStringValue(HKCU, RunPath, 'MusicBar', Cmd) then
    if CompareText(Cmd, '"' + ExpandConstant('{app}\MusicBar.exe') + '"') = 0 then
      RegDeleteValue(HKCU, RunPath, 'MusicBar');
  if not UninstallSilent then
    if MsgBox(CustomMessage('Purge'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
      DeleteFile(ExpandConstant('{localappdata}\MusicBar\MusicBar.ini'));
      RemoveDir(ExpandConstant('{localappdata}\MusicBar'));
      RegDeleteKeyIncludingSubkeys(HKCU, 'Software\MusicBar');
    end;
end;
