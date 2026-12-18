; Overlay for Gamer — Windows installer (Inno Setup 6)
; Copyright (C) 2026 Overlay for Gamer
;
; This program is free software; you can redistribute it and/or modify
; it under the terms of the GNU General Public License as published by
; the Free Software Foundation; either version 2 of the License, or
; (at your option) any later version.
;
; This program is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY; without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
;
; You should have received a copy of the GNU General Public License along
; with this program; if not, write to the Free Software Foundation, Inc.,
; 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
;
; このファイルは packaging/package-windows.ps1 から ISCC.exe で呼ばれる。
; 単体でビルドするときは、次の値を /D で渡すこと。
;   /DAppVersion=0.1.0
;   /DStagingDir=<OBS の plugins\overlay-for-gamer-legacy に入れる中身のフォルダ>
;   /DOutputDir=<setup.exe の出力先>

#ifndef AppVersion
  #error "AppVersion が指定されていません（/DAppVersion=x.y.z）"
#endif
#ifndef StagingDir
  #error "StagingDir が指定されていません（/DStagingDir=...）"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif
; Legacy: プラグイン名を overlay-for-gamer-legacy にする
#ifndef PluginName
  #define PluginName "overlay-for-gamer-legacy"
#endif

; Legacy: 表示名を Overlay for Gamer Legacy にする
#define AppName "Overlay for Gamer Legacy"
#define AppPublisher "Overlay for Gamer"
#define AppURL "https://github.com/Bansho0000/OverlayforGamer_Release"

[Setup]
; AppId はアップデート・アンインストールで同じアプリと判定するための ID。変更しないこと。
; Legacy: 本家とは別の AppId（本家と別のアプリとして入る）
AppId={{4CC77C23-CA5A-4843-9AA6-9EE49F9AB68B}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
VersionInfoVersion={#AppVersion}

; OBS Studio がプラグインを探す場所に固定する（ユーザーに選ばせない）
; Legacy: DLL は {app}\bin\64bit に入る（OBS 32 以前の形式）。古い {app}\bin と {app}\data は [InstallDelete] で消してから入れ直す
DefaultDirName={commonappdata}\obs-studio\plugins\{#PluginName}
DisableDirPage=yes
UsePreviousAppDir=no
DisableProgramGroupPage=yes
CreateAppDir=yes
UninstallFilesDir={app}\uninstall
UninstallDisplayName={#AppName}

PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

OutputDir={#OutputDir}
OutputBaseFilename={#PluginName}-{#AppVersion}-windows-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage

[Languages]
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
japanese.ObsRunning=OBS Studio が起動しています。%n%nOBS Studio を終了してから「再試行」を押してください。
english.ObsRunning=OBS Studio is running.%n%nPlease close OBS Studio and then click "Retry".
japanese.ReadyNote=インストール先（OBS Studio のプラグインフォルダ）：
english.ReadyNote=Install location (OBS Studio plugin folder):
japanese.FinishNote=OBS Studio を起動し、「ソース」の「＋」から「Overlay for Gamer」を追加してください。
english.FinishNote=Start OBS Studio and add "Overlay for Gamer" from the "+" button in the Sources dock.

[InstallDelete]
; 古いバージョン（手でコピーしたものも含む）のファイルを消してから入れ直す。
; ユーザーが追加したスキン（%APPDATA% 側）はここに含まれないので消えない。
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\data"

[Files]
Source: "{#StagingDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
; プラグインのフォルダだけを消す。%APPDATA% のユーザー用スキンには触れない。
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\data"
Type: dirifempty; Name: "{app}"

[Code]
function IsProcessRunning(const FileName: String): Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.ExecQuery(Format('SELECT ProcessId FROM Win32_Process WHERE Name = ''%s''', [FileName]));
    Result := (Found.Count > 0);
  except
    // 調べられない環境では「起動していない」として進める
    Result := False;
  end;
end;

// OBS が起動している間は「再試行／キャンセル」を出し続ける。
// キャンセルされたら False を返す。
function WaitForObsClosed(): Boolean;
begin
  Result := True;
  while IsProcessRunning('obs64.exe') do
  begin
    if SuppressibleMsgBox(CustomMessage('ObsRunning'), mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then
    begin
      Result := False;
      Exit;
    end;
  end;
end;

function InitializeSetup(): Boolean;
begin
  Result := WaitForObsClosed();
end;

function InitializeUninstall(): Boolean;
begin
  Result := WaitForObsClosed();
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := CustomMessage('ReadyNote') + NewLine + Space + ExpandConstant('{app}');
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if CurPageID = wpFinished then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + CustomMessage('FinishNote');
end;
