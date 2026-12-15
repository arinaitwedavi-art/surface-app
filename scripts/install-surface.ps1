# Surface installer - no dependencies, no admin rights needed.
#
# Copies Surface.exe into %LOCALAPPDATA%\Programs\Surface, creates Start Menu and
# Desktop shortcuts, registers the .srf session file for the current user and
# registers an entry under "Apps & features" so it can be removed cleanly.
#
# Usage:  powershell -ExecutionPolicy Bypass -File install-surface.ps1 [-ExePath <path>] [-NoDesktopShortcut]

param(
    [string] $ExePath = (Join-Path $PSScriptRoot 'Surface.exe'),
    [switch] $NoDesktopShortcut
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $ExePath)) {
    throw "Surface.exe not found at $ExePath. Pass -ExePath <path to Surface.exe>."
}

$installDir = Join-Path $env:LOCALAPPDATA 'Programs\Surface'
$exeTarget  = Join-Path $installDir 'Surface.exe'
$progId     = 'Surface.srf'

New-Item -ItemType Directory -Force -Path $installDir | Out-Null

# stop a running copy so the file can be replaced
Get-Process Surface -ErrorAction SilentlyContinue | ForEach-Object {
    $_.CloseMainWindow() | Out-Null
    if (-not $_.WaitForExit(8000)) { $_.Kill() }   # give a save time to finish
}

Copy-Item $ExePath $exeTarget -Force
Write-Host "Installed to $exeTarget"

function New-Shortcut([string] $linkPath, [string] $target, [string] $workDir) {
    $shell = New-Object -ComObject WScript.Shell
    $link = $shell.CreateShortcut($linkPath)
    $link.TargetPath = $target
    $link.WorkingDirectory = $workDir
    $link.Description = 'Surface live keyboard host'
    $link.IconLocation = "$target,0"
    $link.Save()
}

$startMenu = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
New-Shortcut (Join-Path $startMenu 'Surface.lnk') $exeTarget $installDir

if (-not $NoDesktopShortcut) {
    $desktop = [Environment]::GetFolderPath('Desktop')
    if ($desktop) { New-Shortcut (Join-Path $desktop 'Surface.lnk') $exeTarget $installDir }
}

# .srf session files: per-user registration (HKCU), no admin needed
$srfClaim = (Get-ItemProperty -Path 'Registry::HKEY_CLASSES_ROOT\.srf' -ErrorAction SilentlyContinue).'(default)'
if ($srfClaim -and $srfClaim -ne $progId -and $srfClaim -ne 'Surface') {
    Write-Host "Note: .srf is already claimed by '$srfClaim' on this machine; Surface's own open action is still registered under $progId."
}

New-Item -Path 'HKCU:\Software\Classes\.srf' -Force | Out-Null
Set-ItemProperty -Path 'HKCU:\Software\Classes\.srf' -Name '(default)' -Value $progId
New-Item -Path 'HKCU:\Software\Classes\.srf\OpenWithProgids' -Force | Out-Null
New-ItemProperty -Path 'HKCU:\Software\Classes\.srf\OpenWithProgids' -Name $progId -Value '' -PropertyType String -Force | Out-Null

New-Item -Path "HKCU:\Software\Classes\$progId" -Force | Out-Null
Set-ItemProperty -Path "HKCU:\Software\Classes\$progId" -Name '(default)' -Value 'Surface session'
Set-ItemProperty -Path "HKCU:\Software\Classes\$progId" -Name 'FriendlyTypeName' -Value 'Surface session'
New-Item -Path "HKCU:\Software\Classes\$progId\DefaultIcon" -Force | Out-Null
Set-ItemProperty -Path "HKCU:\Software\Classes\$progId\DefaultIcon" -Name '(default)' -Value "$exeTarget,0"
New-Item -Path "HKCU:\Software\Classes\$progId\shell\open\command" -Force | Out-Null
Set-ItemProperty -Path "HKCU:\Software\Classes\$progId\shell\open\command" -Name '(default)' -Value "`"$exeTarget`" `"%1`""

# uninstaller
$uninstallScript = Join-Path $installDir 'uninstall-surface.ps1'
@"
`$ErrorActionPreference = 'SilentlyContinue'
Get-Process Surface -ErrorAction SilentlyContinue | ForEach-Object { `$_.CloseMainWindow() | Out-Null; if (-not `$_.WaitForExit(8000)) { `$_.Kill() } }
Remove-Item (Join-Path `$env:APPDATA 'Microsoft\Windows\Start Menu\Programs\Surface.lnk') -Force
Remove-Item (Join-Path ([Environment]::GetFolderPath('Desktop')) 'Surface.lnk') -Force
Remove-Item 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Surface' -Recurse -Force
Remove-Item 'HKCU:\Software\Classes\Surface.srf' -Recurse -Force
`$claim = (Get-ItemProperty -Path 'HKCU:\Software\Classes\.srf' -ErrorAction SilentlyContinue).'(default)'
if (`$claim -eq 'Surface.srf') {
    Remove-Item 'HKCU:\Software\Classes\.srf\OpenWithProgids' -Recurse -Force
    Remove-Item 'HKCU:\Software\Classes\.srf' -Recurse -Force
}
Remove-Item '$installDir' -Recurse -Force
Write-Host 'Surface removed. Your sessions and settings in %APPDATA%\Surface were left in place.'
"@ | Set-Content -Path $uninstallScript -Encoding UTF8

$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Surface'
New-Item -Path $uninstallKey -Force | Out-Null
Set-ItemProperty -Path $uninstallKey -Name DisplayName     -Value 'Surface'
Set-ItemProperty -Path $uninstallKey -Name DisplayVersion  -Value '1.0.0'
Set-ItemProperty -Path $uninstallKey -Name Publisher       -Value 'Surface'
Set-ItemProperty -Path $uninstallKey -Name InstallLocation -Value $installDir
Set-ItemProperty -Path $uninstallKey -Name DisplayIcon     -Value $exeTarget
Set-ItemProperty -Path $uninstallKey -Name NoModify        -Value 1 -Type DWord
Set-ItemProperty -Path $uninstallKey -Name NoRepair        -Value 1 -Type DWord
Set-ItemProperty -Path $uninstallKey -Name UninstallString `
    -Value "powershell -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$uninstallScript`""

Write-Host 'Start Menu shortcut created.'
Write-Host 'Uninstall from Settings > Apps, or run:'
Write-Host "  $uninstallScript"
Write-Host ''
Write-Host 'Done.'
