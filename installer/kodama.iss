; The Windows installer, built by make_installer.ps1 from a release build
; (README.md, "Building"). It installs for the current user only, so it
; needs no admin rights: into %LOCALAPPDATA%\Programs\Kodama, with a Start
; menu shortcut and an entry in Windows' installed apps to uninstall it.
;
; make_installer.ps1 passes these:
;   AppVersion   the version shown, e.g. 0.2.2-15-gf4c2c1a
;   FilesDir     the files to install next to kodama.exe
;   FallbackDir  files installed only where Windows has none of its own
;   OutputDir    where the installer goes

#ifndef AppVersion
  #error Run make_installer.ps1 rather than compiling this directly
#endif

[Setup]
; Keeps an update installing over the old version, and the same entry in
; installed apps. Never change it.
AppId={{BA0F6644-6435-4CEC-AE9C-D9ADA2729989}
AppName=Kodama
AppVersion={#AppVersion}
AppPublisher=Kodama
AppPublisherURL=https://github.com/babianoo/kodama
DefaultDirName={autopf}\Kodama
DefaultGroupName=Kodama
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
SetupIconFile=..\resources\logo\kit\icons\kodama.ico
UninstallDisplayIcon={app}\kodama.exe
UninstallDisplayName=Kodama
OutputDir={#OutputDir}
OutputBaseFilename=Kodama-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Closes a running Kodama before replacing or removing its files
CloseApplications=yes
RestartApplications=no

[Tasks]
Name: "startup"; Description: "Start Kodama when I sign in"; Flags: unchecked
Name: "desktopicon"; Description: "Make a desktop shortcut"; Flags: unchecked

[Files]
Source: "{#FilesDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
; The Vulkan loader, which the GPU build needs to start at all. GPU
; drivers put a newer one in System32, which is better kept; without one
; (no GPU driver, a VM) this copy lets the app start and transcribe on
; the CPU.
#ifdef HasFallback
Source: "{#FallbackDir}\*"; DestDir: "{app}"; Flags: ignoreversion; Check: NeedsVulkanLoader
#endif

[Icons]
Name: "{autoprograms}\Kodama"; Filename: "{app}\kodama.exe"
Name: "{autodesktop}\Kodama"; Filename: "{app}\kodama.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Kodama"; ValueData: """{app}\kodama.exe"""; Flags: uninsdeletevalue; Tasks: startup
; Unticked when installing again: stops starting it
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Kodama"; Flags: deletevalue; Tasks: not startup

[Run]
; Through Explorer, as from the Start menu, rather than from Setup itself. A
; Setup opened from Firefox's downloads inherits Firefox's rule that DLLs in
; System32 win over the ones next to the .exe, and would pass it on: Kodama
; would get the old onnxruntime.dll that Windows has there, and fail to start
; with error 0xc000007b.
Filename: "{win}\explorer.exe"; Parameters: """{app}\kodama.exe"""; Description: "Start Kodama now"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: dirifempty; Name: "{app}"

[Code]
function NeedsVulkanLoader: Boolean;
begin
  Result := not FileExists(ExpandConstant('{sys}\vulkan-1.dll'));
end;

// Quits a Kodama running from the install folder, whose files couldn't be
// replaced or removed otherwise: closing its main window quits it, saving
// what it has to; one that doesn't quit is stopped. The uninstaller has no
// other way to.
procedure CloseRunningApp;
var
  Script: String;
  ResultCode: Integer;
begin
  Script := ExpandConstant('{tmp}\close_kodama.ps1');
  SaveStringToFile(Script,
    'param($App)' + #13#10 +
    '$p = @(Get-Process kodama -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $App })' + #13#10 +
    'for ($i = 0; $i -lt 3; $i++) {' + #13#10 +
    '  foreach ($q in $p) { if (-not $q.HasExited) { $q.Refresh(); [void]$q.CloseMainWindow() } }' + #13#10 +
    '  $p | Wait-Process -Timeout 3 -ErrorAction SilentlyContinue' + #13#10 +
    '}' + #13#10 +
    '$p | Where-Object { -not $_.HasExited } | Stop-Process -Force -ErrorAction SilentlyContinue' + #13#10 +
    '$p | Wait-Process -Timeout 5 -ErrorAction SilentlyContinue' + #13#10, False);
  // The 64-bit one: Setup is a 32-bit program, and a 32-bit PowerShell
  // can't see where a 64-bit program runs from
  Exec(ExpandConstant('{sysnative}\WindowsPowerShell\v1.0\powershell.exe'),
       '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + Script + '" "' + ExpandConstant('{app}\kodama.exe') + '"',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  CloseRunningApp;
  Result := '';
end;

// The user's own files are kept unless they say otherwise: settings and
// history in %APPDATA%\Kodama, speech models and dictionary updates in
// %LOCALAPPDATA%\Kodama
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Roaming, Local: String;
begin
  if CurUninstallStep = usUninstall then CloseRunningApp;
  if (CurUninstallStep <> usPostUninstall) or UninstallSilent then Exit;
  Roaming := ExpandConstant('{userappdata}\Kodama');
  Local := ExpandConstant('{localappdata}\Kodama');
  if not DirExists(Roaming) and not DirExists(Local) then Exit;
  if MsgBox('Also delete your Kodama settings, history, stashed lines and downloaded speech models?' + #13#10#13#10 +
            'They are in ' + Roaming + ' and ' + Local + '.',
            mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
  begin
    DelTree(Roaming, True, True, True);
    DelTree(Local, True, True, True);
  end;
end;
