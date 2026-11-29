param(
    [string]$InstallerPath = 'out/JustTalkSetup.exe',
    [switch]$ComparePayload
)
$ErrorActionPreference = 'Stop'

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Win {
    [DllImport("user32")] public static extern IntPtr GetDlgItem(IntPtr w, int id);
    [DllImport("user32", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr w, uint m, IntPtr a, string b);
    [DllImport("user32", EntryPoint="SendMessageW")] public static extern IntPtr Send(IntPtr w, uint m, IntPtr a, IntPtr b);
    [DllImport("user32")] public static extern bool RegisterHotKey(IntPtr w, int id, uint mod, uint vk);
    [DllImport("user32")] public static extern bool UnregisterHotKey(IntPtr w, int id);
    [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr w);
}
'@
$installer = (Resolve-Path $InstallerPath).Path
$p = Start-Process -FilePath $installer -ArgumentList '/quiet' -PassThru -Wait
if ($p.ExitCode -ne 0) { throw "Setup exited with $($p.ExitCode)" }
$exe = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs/JustTalk/JustTalk.exe'
$link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Just Talk.lnk'
if (!(Test-Path $link) -or !(Test-Path $exe)) { throw 'Missing installed app or shortcut.' }
if ($ComparePayload -and (Get-FileHash $exe).Hash -ne (Get-FileHash out/JustTalk.exe).Hash) { throw 'Installed payload is different from the build.' }
if (!(Get-ItemProperty 'HKCU:/Software/Microsoft/Windows/CurrentVersion/Uninstall/JustTalk').UninstallString) { throw 'Missing uninstaller.' }

function Open-App {
    $app = Start-Process -FilePath $exe -PassThru
    for ($i=0; $i -lt 80; $i++) {
        Start-Sleep -Milliseconds 100
        $app.Refresh()
        if ($app.HasExited) { throw "App exited at startup: $($app.ExitCode)" }
        if ($app.MainWindowHandle -ne [IntPtr]::Zero -and
            [Win]::GetDlgItem($app.MainWindowHandle,5) -ne [IntPtr]::Zero) {
            $null=$app.WaitForInputIdle(3000)
            return $app
        }
    }
    throw 'Settings window did not open.'
}
function Close-App($app) {
    $null=$app.CloseMainWindow()
    if (!$app.WaitForExit(5000)) { $app.Kill(); throw 'App did not close.' }
}
function Assert-HotkeyReserved {
    if ([Win]::RegisterHotKey([IntPtr]::Zero,900,6,0x78)) {
        [Win]::UnregisterHotKey([IntPtr]::Zero,900) | Out-Null
        throw 'Ctrl+Shift+F9 was not registered.'
    }
}
$app = Open-App
try {
    $h = $app.MainWindowHandle
    $selector = [Win]::GetDlgItem($h,2)
    if ($selector -eq [IntPtr]::Zero -or [Win]::Send($selector,0x146,0,0).ToInt64() -ne 2) { throw 'Missing model choices.' }
    if ([Win]::Send($selector,0x147,0,0).ToInt64() -ne 0) { throw 'Default model should be ElevenLabs.' }
    $language = [Win]::GetDlgItem($h,6)
    if ($language -eq [IntPtr]::Zero -or [Win]::Send($language,0x146,0,0).ToInt64() -ne 3) { throw 'Missing language choices.' }
    if ([Win]::Send($language,0x147,0,0).ToInt64() -ne 0) { throw 'Default language should be automatic.' }
    if ([Win]::IsWindowEnabled($language)) { throw 'Language should be disabled for ElevenLabs.' }
    [Win]::Send($selector,0x14e,1,0) | Out-Null
    [Win]::Send($h,0x111,0x10002,0) | Out-Null
    if (![Win]::IsWindowEnabled($language)) { throw 'Language should be enabled for local Whisper.' }
    [Win]::Send($language,0x14e,1,0) | Out-Null
    [Win]::SendMessage([Win]::GetDlgItem($h,3),0x0c,0,'Ctrl+Shift+F9') | Out-Null
    [Win]::Send($h,0x111,4,0) | Out-Null
    Assert-HotkeyReserved
} finally { Close-App $app }
$app=Open-App
try {
    $h = $app.MainWindowHandle
    $selector = [Win]::GetDlgItem($h,2)
    if ([Win]::Send($selector,0x147,0,0).ToInt64() -ne 1) { throw 'Local model choice was not saved.' }
    if ([Win]::Send([Win]::GetDlgItem($h,6),0x147,0,0).ToInt64() -ne 1) { throw 'Portuguese language choice was not saved.' }
    Assert-HotkeyReserved
    [Win]::Send($selector,0x14e,0,0) | Out-Null
    [Win]::Send($h,0x111,0x10002,0) | Out-Null
    [Win]::SendMessage([Win]::GetDlgItem($h,1),0x0c,0,'ci-placeholder-key') | Out-Null
    [Win]::Send($h,0x111,4,0) | Out-Null
} finally { Close-App $app }
$app=Open-App
try {
    if ([Win]::Send([Win]::GetDlgItem($app.MainWindowHandle,2),0x147,0,0).ToInt64() -ne 0) { throw 'Could not switch back to ElevenLabs.' }
    Assert-HotkeyReserved
} finally { Close-App $app }
Write-Host 'Verified installer, installed payload, shortcut, uninstall registration, model and language switching, and saved global shortcut.'
