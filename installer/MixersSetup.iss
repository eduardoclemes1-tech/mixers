; Script oficial do instalador do Mixers (Inno Setup 6+)
; Compilado automaticamente pelo GitHub Actions em windows-latest:
;   ISCC.exe /DMyAppVersion=3.0.0 installer\MixersSetup.iss

#ifndef MyAppVersion
  #define MyAppVersion "3.0.0"
#endif

[Setup]
AppId=MixersAudioApp
AppName=Mixers
AppVersion={#MyAppVersion}
AppVerName=Mixers {#MyAppVersion}
AppPublisher=Eduardo Clemes
AppPublisherURL=https://github.com/eduardoclemes1-tech/mixers
AppSupportURL=https://github.com/eduardoclemes1-tech/mixers/releases
AppUpdatesURL=https://github.com/eduardoclemes1-tech/mixers/releases
DefaultDirName={localappdata}\Programs\Mixers
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=Mixers-Setup
SetupIconFile=..\MixersWpf\Assets\Mixers.ico
UninstallDisplayIcon={app}\Mixers.exe
UninstallDisplayName=Mixers
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=Mixers.exe
RestartApplications=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Tasks]
Name: "desktopicon"; Description: "Criar atalho na Área de Trabalho"; GroupDescription: "Atalhos adicionais:"
Name: "autostart"; Description: "Iniciar o Mixers automaticamente com o Windows (na bandeja)"; GroupDescription: "Inicialização:"; Flags: unchecked

[Files]
Source: "..\dist\Mixers.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Mixers"; Filename: "{app}\Mixers.exe"; Comment: "Mixers — Gerenciador de Volume por Aplicativo para Windows"
Name: "{autodesktop}\Mixers"; Filename: "{app}\Mixers.exe"; Comment: "Mixers — Gerenciador de Volume por Aplicativo para Windows"; Tasks: desktopicon

[Registry]
; Remove eventual chave de instalação nativa portátil antiga para evitar duplicata no Painel de Controle
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Uninstall\MixersAudioApp"; Flags: deletekey
; Autostart opcional (mesma chave usada dentro dos Ajustes do Mixers — removida automaticamente ao desinstalar)
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "MixersAudioApp"; ValueData: """{app}\Mixers.exe"" --minimized"; Flags: uninsdeletevalue; Tasks: autostart
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "MixersAudioApp"; Flags: uninsdeletevalue; Tasks: not autostart

[Run]
Filename: "{app}\Mixers.exe"; Description: "Iniciar o Mixers agora"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}"

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  UserDataDir: string;
begin
  if CurUninstallStep = usPostUninstall then
  begin
    UserDataDir := ExpandConstant('{userappdata}\Mixers');
    if DirExists(UserDataDir) then
    begin
      if not UninstallSilent then
      begin
        if MsgBox('Deseja apagar também seus volumes salvos, atalhos e logs do Mixers?' + #13#10 + '(' + UserDataDir + ')',
                  mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        begin
          DelTree(UserDataDir, True, True, True);
        end;
      end;
    end;
  end;
end;
