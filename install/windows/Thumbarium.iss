; SPDX-License-Identifier: GPL-3.0-or-later
; Copyright (C) 2026 Ronny Krueger
;
; Windows-Installer für Thumbarium (Inno Setup 7). Nicht direkt aufrufen:
; make_setup.sh stellt die Dateien zusammen und übergibt
;   AppVer   Version (aus CMakeLists.txt)
;   Stage    Ordner mit app/ und licenses/

#ifndef AppVer
  #error AppVer fehlt -- bitte make_setup.sh benutzen
#endif
#ifndef Stage
  #error Stage fehlt -- bitte make_setup.sh benutzen
#endif

[Setup]
; Die AppId nie ändern: daran erkennt Setup eine vorhandene Installation
AppId={{B87827AB-C150-4700-9356-09387D5EB561}
AppName=Thumbarium
AppVersion={#AppVer}
AppVerName=Thumbarium {#AppVer} (Alpha)
AppPublisher=Ronny Krueger
AppPublisherURL=https://github.com/dangelrk/Thumbarium
AppSupportURL=https://github.com/dangelrk/Thumbarium/issues
AppCopyright=Copyright (C) 2015-2026 Ronny Krueger
VersionInfoVersion={#AppVer}
DefaultDirName={autopf}\Thumbarium
DisableProgramGroupPage=yes
DisableDirPage=no
DisableWelcomePage=no
LicenseFile={#Stage}\licenses\LICENSE.txt
; ohne Adminrechte für den aktuellen Benutzer, auf Wunsch für alle
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
ChangesAssociations=yes
; Ein laufendes Thumbarium liest vielleicht gerade eine CD ein. Deshalb
; schließt Setup es nicht selbst, sondern bittet darum (PrepareToInstall).
CloseApplications=no
UninstallDisplayName=Thumbarium
UninstallDisplayIcon={app}\thumbarium.exe
SetupIconFile=..\..\icons\thumbarium.ico
WizardStyle=modern dynamic
Compression=lzma2/max
SolidCompression=yes
OutputBaseFilename=Thumbarium-Setup-{#AppVer}

[Languages]
Name: "de"; MessagesFile: "compiler:Languages\German.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
de.TaskStart=Eintrag im Startmenü
en.TaskStart=Start menu entry
de.TaskDesktop=Symbol auf dem Desktop
en.TaskDesktop=Desktop icon
de.TaskAssoc=Kataloge (*.thumbarium) mit Doppelklick öffnen
en.TaskAssoc=Open catalogs (*.thumbarium) with a double-click
de.FileTypeName=Thumbarium-Katalog
en.FileTypeName=Thumbarium catalog
de.StillRunning=Thumbarium läuft noch. Bitte das Programm beenden und dann auf „Wiederholen“ klicken.
en.StillRunning=Thumbarium is still running. Please quit it, then click "Retry".
de.StillRunningAbort=Thumbarium läuft noch. Bitte das Programm beenden und Setup erneut starten.
en.StillRunningAbort=Thumbarium is still running. Please quit it and start Setup again.
de.DeleteSettings=Sollen auch die Programmeinstellungen von Thumbarium gelöscht werden (Fenstergröße, zuletzt geöffneter Katalog)?%n%nDeine Kataloge (*.thumbarium) bleiben in jedem Fall erhalten.
en.DeleteSettings=Also delete the program settings of Thumbarium (window size, last opened catalog)?%n%nYour catalogs (*.thumbarium) are kept in any case.

[Tasks]
Name: "startmenu"; Description: "{cm:TaskStart}"
Name: "desktop"; Description: "{cm:TaskDesktop}"; Flags: unchecked
Name: "assoc"; Description: "{cm:TaskAssoc}"

; Beim Aktualisieren: Plugins einer älteren Qt-Version und abgewählte
; Verknüpfungen entfernen. Nur eigene Dateien, der Ordner kann vom Benutzer sein.
[InstallDelete]
#define FindHandle
#define FindResult
#sub EmitPluginDelete
  #if (FindGetFileName(FindHandle) != ".") && (FindGetFileName(FindHandle) != "..")
Type: files; Name: "{app}\{#FindGetFileName(FindHandle)}\q*.dll"
  #endif
#endsub
#for {FindHandle = FindResult = FindFirst(Stage + "\app\*", faDirectory); FindResult; FindResult = FindNext(FindHandle)} EmitPluginDelete
Type: files; Name: "{autoprograms}\Thumbarium.lnk"; Tasks: not startmenu
Type: files; Name: "{autodesktop}\Thumbarium.lnk"; Tasks: not desktop

[Files]
Source: "{#Stage}\app\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
Source: "{#Stage}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\Thumbarium"; Filename: "{app}\thumbarium.exe"; Tasks: startmenu
Name: "{autodesktop}\Thumbarium"; Filename: "{app}\thumbarium.exe"; Tasks: desktop

[Registry]
Root: HKA; Subkey: "Software\Classes\.thumbarium"; ValueType: string; ValueName: ""; ValueData: "Thumbarium.Catalog"; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\.thumbarium\OpenWithProgids"; ValueType: string; ValueName: "Thumbarium.Catalog"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Thumbarium.Catalog"; ValueType: string; ValueName: ""; ValueData: "{cm:FileTypeName}"; Flags: uninsdeletekey; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Thumbarium.Catalog\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\thumbarium.exe,0"; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Thumbarium.Catalog\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\thumbarium.exe"" ""%1"""; Tasks: assoc
; beim Aktualisieren abgewählt
Root: HKA; Subkey: "Software\Classes\Thumbarium.Catalog"; ValueType: none; Flags: deletekey; Tasks: not assoc
Root: HKA; Subkey: "Software\Classes\.thumbarium"; ValueType: none; Flags: deletekey; Tasks: not assoc

[Run]
Filename: "{app}\thumbarium.exe"; Description: "{cm:LaunchProgram,Thumbarium}"; Flags: nowait postinstall skipifsilent

[Code]
{ eine laufende .exe lässt sich nicht zum Schreiben öffnen }
function InUse(const FileName: String): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  if not FileExists(FileName) then exit;
  try
    F := TFileStream.Create(FileName, fmOpenReadWrite);
    F.Free;
  except
    Result := True;
  end;
end;

function WaitClosed: Boolean;
begin
  Result := True;
  while InUse(ExpandConstant('{app}\thumbarium.exe')) do
    if SuppressibleMsgBox(CustomMessage('StillRunning'), mbError, MB_RETRYCANCEL, IDCANCEL) <> IDRETRY then begin
      Result := False;
      exit;
    end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  if WaitClosed then Result := ''
  else Result := CustomMessage('StillRunningAbort');
end;

function InitializeUninstall: Boolean;
begin
  Result := WaitClosed;
end;

{ Einstellungen: nur auf Nachfrage, still nie. Bei einer Installation für alle
  ist der Benutzer hier vielleicht ein anderer: dann gar nicht. Gelöscht wird
  nur die eine Datei; jemand könnte einen Katalog daneben gelegt haben. }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Dir: String;
begin
  if (CurUninstallStep = usPostUninstall) and not IsAdminInstallMode then begin
    Dir := ExpandConstant('{localappdata}\Thumbarium');
    if FileExists(Dir + '\thumbarium.ini') and
       (SuppressibleMsgBox(CustomMessage('DeleteSettings'), mbConfirmation,
                           MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES) then begin
      DeleteFile(Dir + '\thumbarium.ini');
      RemoveDir(Dir);
    end;
  end;
end;
