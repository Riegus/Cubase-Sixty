; Cubase-Sixty installer (Inno Setup 7 or 6). Built by build-installer.ps1, which passes the version and the folders:
;   ISCC /DAppVersion=0.1.0 /DBuildDir=..\bridge\build\Release /DOutDir=..\dist CubaseSixty.iss
;
; Per user, no administrator rights: the program goes into %LOCALAPPDATA%\Programs\Cubase-Sixty (its settings, favourites
; and logs live beside it, as in the repo), the MIDI Remote scripts into the user's Documents (also when Documents is
; redirected, e.g. to OneDrive), Start with Windows into the user's Run key (the same entry the tray app's menu sets).

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\bridge\build\Release"
#endif
#ifndef OutDir
  #define OutDir "..\dist"
#endif
#define ScriptsDir "{userdocs}\Steinberg\Cubase\MIDI Remote\Driver Scripts\Local\CubaseSixty"

[Setup]
AppId={{6F0C1B7E-5A0B-4D0E-9C55-3B1B5C6D60A1}
AppName=Cubase-Sixty
AppVersion={#AppVersion}
AppPublisher=Geir Sveen
AppPublisherURL=https://github.com/Riegus/Cubase-Sixty
DefaultDirName={localappdata}\Programs\Cubase-Sixty
DefaultGroupName=Cubase-Sixty
DisableProgramGroupPage=yes
DisableDirPage=yes
PrivilegesRequired=lowest
; Cubase-Sixty is closed by PrepareToInstall (--quit, then whatever still runs from {app} ended): Windows' own check
; (the Restart Manager page listing "Cubase-Sixty" twice) came first and only confused (20.11.2026).
CloseApplications=no
RestartApplications=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutDir}
OutputBaseFilename=CubaseSixty-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Cubase-Sixty
UninstallDisplayIcon={app}\CubaseSixty.exe
; The installer's own icon: the app's (19.11.2026).
SetupIconFile=..\bridge\src\tray\CubaseSixty.ico
; Cubase-Sixty's own licence is shown; Rea-Sixty's (whose code the bridge uses) is installed beside it, as MIT asks.
LicenseFile=..\LICENSE
; What the installer changes, and that Cubase-Sixty is not SSL's or Steinberg's: shown after the licence.
InfoBeforeFile=before-you-install.txt

[Tasks]
Name: "autostart"; Description: "Start Cubase-Sixty with Windows"; GroupDescription: "Start:"
; Ticked by the code below when a connected controller is not on the driver yet, or none is connected.
; Cubase's own two settings (19.11.2026): CubaseSixty.exe --setup-cubase shows what it would change and asks first.
Name: "cubasesetup"; Description: "Set up Cubase for Cubase-Sixty: take its ports out of ""All MIDI Inputs"" and add the Mackie Control device for SCRUB (shows the changes and asks first)"; GroupDescription: "Cubase:"
Name: "usbdriver"; Description: "Install the USB driver for the SSL controllers (asks for administrator permission; SSL 360 will no longer see them)"; GroupDescription: "USB driver (have the controllers plugged in and switched on):"; Flags: unchecked

[Files]
Source: "{#BuildDir}\CubaseSixty.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\cubase_sixty_bridge.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\libusb-1.0.dll"; DestDir: "{app}"; Flags: ignoreversion
; Microsoft's C++ runtime beside the program (app-local, as Microsoft allows): nothing to install separately
; (19.11.2026). The build copies them there (CMakeLists.txt).
Source: "{#BuildDir}\msvcp140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\vcruntime140.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\vcruntime140_1.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE-Rea-Sixty.txt"; Flags: ignoreversion
Source: "..\docs\user-guide.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\user-guide.html"; DestDir: "{app}"; Flags: ignoreversion
; The WinUSB driver binding for the controllers (Rea-Sixty's scripts): run by the task below and by the tray app's menu.
Source: "driver\install-driver.ps1"; DestDir: "{app}\driver"; Flags: ignoreversion
Source: "driver\uninstall-driver.ps1"; DestDir: "{app}\driver"; Flags: ignoreversion
Source: "driver\rea_sixty_winusb.inf"; DestDir: "{app}\driver"; Flags: ignoreversion
; The MIDI Remote scripts, where Cubase looks for them.
Source: "..\midi-remote\UF8\CubaseSixty_UF8.js"; DestDir: "{#ScriptsDir}\UF8"; Flags: ignoreversion
Source: "..\midi-remote\UF1\CubaseSixty_UF1.js"; DestDir: "{#ScriptsDir}\UF1"; Flags: ignoreversion
Source: "..\midi-remote\UC1\CubaseSixty_UC1.js"; DestDir: "{#ScriptsDir}\UC1"; Flags: ignoreversion
Source: "..\midi-remote\Helper\CubaseSixty_Helper.js"; DestDir: "{#ScriptsDir}\Helper"; Flags: ignoreversion

[Icons]
Name: "{group}\Cubase-Sixty"; Filename: "{app}\CubaseSixty.exe"
Name: "{group}\Cubase-Sixty user guide"; Filename: "{app}\user-guide.html"
Name: "{group}\Uninstall Cubase-Sixty"; Filename: "{uninstallexe}"

[Registry]
; The same value the tray app's "Start with Windows" writes (it shows as ticked there).
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Cubase-Sixty"; \
  ValueData: """{app}\CubaseSixty.exe"""; Tasks: autostart; Flags: uninsdeletevalue

[Run]
; Elevated (one administrator prompt). The tray app is started after it, so the bridge finds the controllers on the driver.
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -File ""{app}\driver\install-driver.ps1"""; \
  Verb: runas; Flags: shellexec waituntilterminated runhidden; StatusMsg: "Installing the USB driver for the controllers..."; Tasks: usbdriver
; Cubase's settings: the program shows what it would change in Cubase's preferences and changes them only on Yes.
Filename: "{app}\CubaseSixty.exe"; Parameters: "--setup-cubase"; Flags: waituntilterminated skipifsilent; StatusMsg: "Setting up Cubase..."; Tasks: cubasesetup
Filename: "{app}\CubaseSixty.exe"; Description: "Start Cubase-Sixty now"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; What the program wrote beside itself. (settings.txt and favourites.txt are the user's: kept unless they say so, see below.)
Type: filesandordirs; Name: "{app}\logs"
Type: files; Name: "{app}\level-curve.txt"
Type: files; Name: "{app}\fader-0db.txt"
Type: files; Name: "{app}\uf8-*-last-view.txt"
; (The *.old files: CurUninstallStepChanged, as they may still be held.)

[Code]
// The virtual MIDI driver (teVirtualMIDI) makes the bridge's ports. It comes with loopMIDI, and with SSL 360.
function VirtualMidiInstalled(): Boolean;
begin
  Result := FileExists(ExpandConstant('{sys}\teVirtualMIDI64.dll')) or FileExists(ExpandConstant('{sys}\teVirtualMIDI.dll'))
    or FileExists(ExpandConstant('{win}\System32\teVirtualMIDI64.dll'));
end;

// The USB driver task is ticked when it looks needed: a controller Windows knows that is not on WinUSB, or no
// controller known at all (a first install). All known ones on WinUSB already: left unticked.
function ControllerDriver(pid: String; var known: Boolean): Boolean;   // True = on WinUSB
var names: TArrayOfString; i: Integer; service, key: String;
begin
  Result := False;
  key := 'SYSTEM\CurrentControlSet\Enum\USB\VID_31E9&PID_' + pid;
  if not RegGetSubkeyNames(HKLM64, key, names) then exit;
  for i := 0 to GetArrayLength(names) - 1 do begin
    known := True;
    if RegQueryStringValue(HKLM64, key + '\' + names[i], 'Service', service) and (CompareText(service, 'WinUSB') = 0) then Result := True;
  end;
end;

function UsbDriverNeeded(): Boolean;
var known, k: Boolean; pids: array[0..2] of String; i: Integer;
begin
  pids[0] := '0021'; pids[1] := '0023'; pids[2] := '0025';
  known := False;
  Result := False;
  for i := 0 to 2 do begin
    k := False;
    if (not ControllerDriver(pids[i], k)) and k then Result := True;
    if k then known := True;
  end;
  if not known then Result := True;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpSelectTasks) and UsbDriverNeeded() then WizardSelectTasks('usbdriver');
end;

// Cubase running (19.11.2026): installing replaces Cubase-Sixty's MIDI ports under it, and Cubase only half
// reconnects: its scripts were switched off a few seconds after a project opened, the surfaces dead until Cubase was
// restarted. So Cubase has to be closed first. Cubase's program is Cubase.exe, Cubase<digits>.exe or "Cubase <digits>.exe"
// (Cubase 16, 23.12.2026; as the bridge looks for it); not known (no WMI): taken as not running.
function CubaseRunning(): Boolean;
var locator, service, list, item: Variant; i, j: Integer; n, rest: String; digits: Boolean;
begin
  Result := False;
  try
    locator := CreateOleObject('WbemScripting.SWbemLocator');
    service := locator.ConnectServer('.', 'root\CIMV2');
    list := service.ExecQuery('SELECT Name FROM Win32_Process WHERE Name LIKE ''Cubase%.exe''');
    for i := 0 to list.Count - 1 do begin
      item := list.ItemIndex(i);
      n := Lowercase(item.Name);
      rest := Copy(n, 7, Length(n) - 10);   // between "cubase" and ".exe"
      if (Length(rest) > 0) and (rest[1] = ' ') then Delete(rest, 1, 1);
      digits := True;
      for j := 1 to Length(rest) do
        if (rest[j] < '0') or (rest[j] > '9') then digits := False;
      if digits then Result := True;
    end;
  except
  end;
end;

// Asks until Cubase is closed; False = the user gave up (Cancel), or a silent install with Cubase running.
function CubaseClosed(what: String; silent: Boolean): Boolean;
begin
  Result := True;
  while CubaseRunning() do begin
    if silent then begin Result := False; exit; end;
    if MsgBox('Cubase is running. Please close it before ' + what + ' Cubase-Sixty.' + #13#10 + #13#10 +
              'Cubase-Sixty''s MIDI ports are replaced while ' + what + ', and a running Cubase does not connect to the ' +
              'new ones properly (the controllers stop responding until Cubase is restarted).' + #13#10 + #13#10 +
              'Close Cubase, then click Retry.', mbError, MB_RETRYCANCEL) = IDCANCEL then begin
      Result := False;
      exit;
    end;
  end;
end;

// What still runs from folder dir (20.11.2026: after --quit, Windows still found files in use): its process ids.
function StringChange2(s, from, into: String): String;
begin
  Result := s;
  StringChangeEx(Result, from, into, True);
end;

function ProgramsIn(dir: String): Variant;
var locator, service: Variant;
begin
  locator := CreateOleObject('WbemScripting.SWbemLocator');
  service := locator.ConnectServer('.', 'root\CIMV2');
  Result := service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE ExecutablePath LIKE ''' +
                              StringChange2(AddBackslash(dir), '\', '\\') + '%''');
end;

// Waits up to 10 s for them to go by themselves, then ends them.
procedure EndProgramsIn(dir: String);
var i, code: Integer; list, item: Variant;
begin
  try
    for i := 1 to 20 do begin
      list := ProgramsIn(dir);
      if list.Count = 0 then exit;
      Sleep(500);
    end;
    list := ProgramsIn(dir);
    for i := 0 to list.Count - 1 do begin
      item := list.ItemIndex(i);
      Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /PID ' + IntToStr(item.ProcessId), '', SW_HIDE, ewWaitUntilTerminated, code);
    end;
    Sleep(500);
  except
  end;
end;

// True when a program file cannot be opened for writing: a copy of the program still has it loaded.
function FileInUse(path: String): Boolean;
var f: TFileStream;
begin
  Result := False;
  try
    f := TFileStream.Create(path, $42);   // (fmOpenReadWrite or fmShareDenyNone)
    f.Free;
  except
    Result := True;
  end;
end;

// A copy stuck while exiting keeps its program files loaded (20.11.2026: one thread left inside Windows, which nothing
// could end before a restart, not even taskkill). Such files cannot be replaced or deleted, but they can be renamed:
// they are moved aside ("<name>.old"), the new ones are installed, and the tray app removes the old ones once they are
// free. Set-aside files from an earlier time are removed here first.
procedure MoveInUseAside(dir: String);
var rec: TFindRec; path, aside, ext: String; n: Integer;
begin
  dir := AddBackslash(dir);
  if FindFirst(dir + '*.old', rec) then
    try
      repeat DeleteFile(dir + rec.Name); until not FindNext(rec);
    finally
      FindClose(rec);
    end;
  if FindFirst(dir + '*.*', rec) then
    try
      repeat
        path := dir + rec.Name;
        ext := Lowercase(ExtractFileExt(path));
        if ((rec.Attributes and $10) = 0) and ((ext = '.exe') or (ext = '.dll')) and FileInUse(path) then begin
          aside := path + '.old';
          n := 1;
          while FileExists(aside) do begin
            aside := path + '.' + IntToStr(n) + '.old';
            n := n + 1;
          end;
          if RenameFile(path, aside) then Log('In use, moved aside: ' + path + ' -> ' + aside)
          else Log('In use, could not be moved aside: ' + path);
        end;
      until not FindNext(rec);
    finally
      FindClose(rec);
    end;
end;

// A running copy is asked to quit (it stops the bridge, which blanks the surfaces) before files are replaced.
function PrepareToInstall(var NeedsRestart: Boolean): String;
var code: Integer; exe: String;
begin
  Result := '';
  if not CubaseClosed('installing', WizardSilent()) then begin
    Result := 'Cubase is running. Close Cubase, then run the installer again.';
    exit;
  end;
  // The virtual MIDI driver cannot be installed from here (its maker licenses it separately): the official page is
  // offered, and the install goes on meanwhile (19.11.2026).
  if (not VirtualMidiInstalled()) and (not WizardSilent()) then
    if MsgBox('Cubase-Sixty needs a virtual MIDI driver (teVirtualMIDI) for its MIDI ports, and it was not found on this PC.' + #13#10 + #13#10 +
              'It comes with loopMIDI, which is free. Open loopMIDI''s download page now? Install loopMIDI from there (you do not ' +
              'need to create any ports in it); this installation goes on meanwhile.', mbConfirmation, MB_YESNO) = IDYES then
      ShellExec('open', 'https://www.tobias-erichsen.de/software/loopmidi.html', '', '', SW_SHOWNORMAL, ewNoWait, code);
  exe := ExpandConstant('{app}\CubaseSixty.exe');
  if FileExists(exe) then Exec(exe, '--quit', '', SW_HIDE, ewWaitUntilTerminated, code);
  EndProgramsIn(ExpandConstant('{app}'));   // (whatever still runs from the program folder)
  MoveInUseAside(ExpandConstant('{app}'));   // (what a copy stuck while exiting still holds)
end;

procedure CurStepChanged(CurStep: TSetupStep);
var text: String;
begin
  if CurStep <> ssPostInstall then exit;
  text := '';
  if not VirtualMidiInstalled() then
    text := text + 'The virtual MIDI driver was not found. Cubase-Sixty needs it for its MIDI ports. Install loopMIDI (free, by Tobias Erichsen), which brings the driver:' + #13#10 +
      'https://www.tobias-erichsen.de/software/loopmidi.html' + #13#10 + #13#10;
  if text <> '' then MsgBox(text + 'See the user guide for the remaining setup steps.', mbInformation, MB_OK);
end;

// Uninstalling with Cubase running takes its ports and scripts away under it: closed first, as for installing.
function InitializeUninstall(): Boolean;
begin
  Result := CubaseClosed('uninstalling', UninstallSilent());
end;

// Deletes the set-aside files that are free; True if any is still held.
function DeleteSetAside(dir: String): Boolean;
var rec: TFindRec;
begin
  Result := False;
  dir := AddBackslash(dir);
  if FindFirst(dir + '*.old', rec) then
    try
      repeat if not DeleteFile(dir + rec.Name) then Result := True; until not FindNext(rec);
    finally
      FindClose(rec);
    end;
end;

// Uninstall: the user's settings and favourites are kept unless they say otherwise; the scripts are removed.
// Before the files go, the tray app and the bridge are stopped (the bridge blanks the surfaces), and what a copy stuck
// while exiting still holds is moved aside (26.11.2026: such files were left with "Some elements could not be
// removed"). Set-aside files still held at the end are deleted at the next sign-in (RunOnce), with the folder if it is
// empty then.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var code: Integer; app, exe: String;
begin
  app := ExpandConstant('{app}');
  if CurUninstallStep = usUninstall then begin
    exe := app + '\CubaseSixty.exe';
    if FileExists(exe) then Exec(exe, '--quit', '', SW_HIDE, ewWaitUntilTerminated, code);
    EndProgramsIn(app);
    MoveInUseAside(app);
    exit;
  end;
  if CurUninstallStep <> usPostUninstall then exit;
  if FileExists(app + '\settings.txt') or FileExists(app + '\favourites.txt') then
    if MsgBox('Remove your Cubase-Sixty settings and favourites too?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
      DeleteFile(app + '\settings.txt');
      DeleteFile(app + '\favourites.txt');
    end;
  if DeleteSetAside(app) then begin
    Log('Set-aside files still held: deleted at the next sign-in');
    RegWriteStringValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\RunOnce', 'Cubase-Sixty cleanup',
      '"' + ExpandConstant('{cmd}') + '" /c del /f /q "' + app + '\*.old" & rd "' + app + '"');
  end;
  RemoveDir(app);
end;
