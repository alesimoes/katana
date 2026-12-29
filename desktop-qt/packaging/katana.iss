; Instalador do Katana para Windows (Inno Setup 6): por usuario, sem administrador. Chamado por windows.sh.
; Silencioso: katana-studio-setup-x64.exe /VERYSILENT /SUPPRESSMSGBOXES [/DIR=...] [/TASKS="mcp,path"]. Nesse modo nenhum modelo e baixado.
[Setup]
AppId={{6C1D3B0E-6E0B-4A57-9B0D-7C2F5A9E41D3}
AppName=Katana Studio
AppVersion={#KtVer}
AppPublisher=Katana
AppPublisherURL=https://github.com/alesimoes/katana
DefaultDirName={localappdata}\Programs\Katana
DefaultGroupName=Katana
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
LicenseFile={#KtSrc}\licenses\LICENSE
SetupIconFile={#KtIco}
UninstallDisplayIcon={app}\katana-desktop.exe
OutputBaseFilename=katana-studio-setup-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ChangesEnvironment=yes
SetupLogging=yes

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[CustomMessages]
en.Mcp=Register the studio in the assistants found on this computer (Claude, Codex, Grok, Gemini) as a local MCP server
pt.Mcp=Registrar o estúdio nos assistentes deste computador (Claude, Codex, Grok, Gemini) como servidor MCP local
en.Path=Make the katana command available in the terminal
pt.Path=Deixar o comando katana disponível no terminal
en.Prep=Preparing the studio folder, the guide and what it needs...
pt.Prep=Preparando a pasta do estúdio, o guia e o que ele precisa...
en.Models=Download the models now (shows the total size and the free space, and asks before starting)
pt.Models=Baixar os modelos agora (mostra o tamanho total e o espaço livre, e pergunta antes de começar)
en.Open=Open Katana
pt.Open=Abrir o Katana
en.DirTitle=Folder of the models
pt.DirTitle=Pasta dos modelos
en.DirText=The models take tens of GB. Choose a disk with room; nothing is downloaded at this step.
pt.DirText=Os modelos ocupam dezenas de GB. Escolha um disco com espaço; nada é baixado nesta etapa.
en.Finish=Finish setting up Katana (models)
pt.Finish=Completar o Katana (modelos)

[Tasks]
Name: "mcp"; Description: "{cm:Mcp}"
Name: "path"; Description: "{cm:Path}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[InstallDelete]
; versao nova por cima: nada da antiga fica misturado
Type: filesandordirs; Name: "{app}\qml"
Type: filesandordirs; Name: "{app}\data"
Type: filesandordirs; Name: "{app}\plugins"

[Files]
Source: "{#KtSrc}\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{autoprograms}\Katana"; Filename: "{app}\katana-desktop.exe"
Name: "{autoprograms}\{cm:Finish}"; Filename: "{cmd}"; Parameters: "/c """"{app}\katana.exe"" setup --studio & pause"""; IconFilename: "{app}\katana-desktop.exe"
Name: "{autodesktop}\Katana"; Filename: "{app}\katana-desktop.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\katana.exe"; Parameters: "setup {code:ModelsArg}--studio --no-models --yes{code:McpArg}"; StatusMsg: "{cm:Prep}"; Flags: runhidden
Filename: "{cmd}"; Parameters: "/c """"{app}\katana.exe"" setup --studio & pause"""; Description: "{cm:Models}"; Flags: postinstall skipifsilent nowait
Filename: "{app}\katana-desktop.exe"; Description: "{cm:Open}"; Flags: postinstall skipifsilent nowait unchecked

[UninstallRun]
Filename: "{app}\katana.exe"; Parameters: "setup --remove-mcp"; Flags: runhidden; RunOnceId: "mcp"

[UninstallDelete]
Type: filesandordirs; Name: "{app}\plugins"

[Code]
var
  DirPage: TInputDirWizardPage;

function DefModels: String;
begin
  Result := ExpandConstant('{%USERPROFILE}\.katana\models');
end;

procedure InitializeWizard;
begin
  DirPage := CreateInputDirPage(wpSelectDir, CustomMessage('DirTitle'), '', CustomMessage('DirText'), False, 'Katana models');
  DirPage.Add('');
  DirPage.Values[0] := GetPreviousData('Models', DefModels);
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  SetPreviousData(PreviousDataKey, 'Models', DirPage.Values[0]);
end;

{ a pasta padrao o katana ja conhece; outra vai como argumento e ele grava em katana.cfg }
function ModelsArg(Param: String): String;
begin
  if (DirPage.Values[0] = '') or (CompareText(DirPage.Values[0], DefModels) = 0) then Result := ''
  else Result := '"' + RemoveBackslashUnlessRoot(DirPage.Values[0]) + '" ';
end;

function McpArg(Param: String): String;
begin
  if WizardIsTaskSelected('mcp') then Result := ' --mcp' else Result := '';
end;

{ PATH do usuario: acrescenta e tira so a pasta do programa }
procedure EditPath(Add: Boolean);
var
  P, D: String;
  I: Integer;
begin
  D := ExpandConstant('{app}');
  if not RegQueryStringValue(HKCU, 'Environment', 'Path', P) then P := '';
  I := Pos(';' + Lowercase(D) + ';', ';' + Lowercase(P) + ';');
  if Add and (I = 0) then begin
    if (P <> '') and (P[Length(P)] <> ';') then P := P + ';';
    RegWriteExpandStringValue(HKCU, 'Environment', 'Path', P + D);
  end;
  if (not Add) and (I > 0) then begin
    Delete(P, I, Length(D) + 1);
    if (P <> '') and (P[Length(P)] = ';') then SetLength(P, Length(P) - 1);
    RegWriteExpandStringValue(HKCU, 'Environment', 'Path', P);
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('path') then EditPath(True);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then EditPath(False);
end;
