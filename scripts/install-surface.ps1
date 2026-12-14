# Surface installer - no dependencies, no admin rights needed.
#
# Copies Surface.exe into %LOCALAPPDATA%\Programs\Surface, creates Start Menu and
# Desktop shortcuts, and registers an entry under "Apps & features" so it can be
# removed cleanly.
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
    $link.Save()
}

$startMenu = Join-Path $env:APPDATA 'Microsoft\Windows\Start Menu\Programs'
New-Shortcut (Join-Path $startMenu 'Surface.lnk') $exeTarget $installDir

if (-not $NoDesktopShortcut) {
    $desktop = [Environment]::GetFolderPath('Desktop')
    if ($desktop) { New-Shortcut (Join-Path $desktop 'Surface.lnk') $exeTarget $installDir }
}

# uninstaller
$uninstallScript = Join-Path $installDir 'uninstall-surface.ps1'
@"
`$ErrorActionPreference = 'SilentlyContinue'
Get-Process Surface | ForEach-Object { `$_.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 400; if (-not `$_.HasExited) { `$_.Kill() } }
Remove-Item (Join-Path `$env:APPDATA 'Microsoft\Windows\Start Menu\Programs\Surface.lnk') -Force
Remove-Item (Join-Path ([Environment]::GetFolderPath('Desktop')) 'Surface.lnk') -Force
Remove-Item 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Surface' -Recurse -Force
Remove-Item '$installDir' -Recurse -Force
Write-Host 'Surface removed. Your sessions and settings in %APPDATA%\Surface were left in place.'
"@ | Set-Content -Path $uninstallScript -Encoding UTF8

$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Surface'
New-Item -Path $uninstallKey -Force | Out-Null
Set-ItemProperty -Path $uninstallKey -Name DisplayName     -Value 'Surface'
Set-ItemProperty -Path $uninstallKey -Name DisplayVersion  -Value '0.1.0'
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
