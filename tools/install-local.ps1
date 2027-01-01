<#
 Puts the current build (dist-qt6) over the installed portable SciDAVis.

   pwsh tools/install-local.ps1 [-Target D:\Programs\SciDavIs] [-Source dist-qt6] [-Preview]

Settings and files of the user in the target (scidavis.ini, userdata with the console history, logs, crash reports,
desktop.ini) are never touched and nothing is deleted there. -Preview only lists what would be copied.
#>
param([string]$Target = 'D:\Programs\SciDavIs', [string]$Source = (Join-Path $PSScriptRoot '..\dist-qt6'), [switch]$Preview)
$ErrorActionPreference = 'Stop'
function Stop-Script([string]$Text) { Write-Host $Text -ForegroundColor Red; exit 1 }

if (-not (Test-Path "$Source\scidavis.exe")) { Stop-Script "No build in $Source - run build.cmd first." }
$Source = (Resolve-Path $Source).Path.TrimEnd('\')
$Target = [IO.Path]::GetFullPath($Target).TrimEnd('\')
if ($Source -eq $Target) { Stop-Script 'Source and target are the same folder.' }

# a build that was compiled but not packed, or is being packed right now, is not a whole one
$built = Join-Path (Split-Path $Source) 'build-qt6\scidavis\scidavis.exe'
if ((Split-Path $Source -Leaf) -eq 'dist-qt6' -and (Test-Path $built) -and
    (Get-FileHash $built).Hash -ne (Get-FileHash "$Source\scidavis.exe").Hash) {
    Stop-Script 'dist-qt6 is older than the last compilation - run build.cmd first.'
}
if (Get-CimInstance Win32_Process -Filter "Name='bash.exe'" | Where-Object CommandLine -Match 'bash(\.exe)?"?\s+\S*dist\.sh"?\s*$') {
    Stop-Script 'dist.sh is still packing the build - try again when it has finished.'
}
if (-not $Preview) {
    $running = @(Get-Process scidavis -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$Target\*" })
    if ($running) { Stop-Script "SciDAVis is running from $Target (PID $($running.Id -join ', ')). Save your work, close it and run this again." }
}

$skipFiles = 'scidavis.ini', 'desktop.ini', 'ipython-history.py', '*.log'
$skipDirs = '__pycache__', "$Source\crash", "$Source\update", "$Source\userdata"
$options = @('/E', '/XF') + $skipFiles + '/XD' + $skipDirs + '/R:2', '/W:1', '/NDL', '/NJH', '/NJS', '/NP', '/NC', '/NS', '/XX'
if ($Preview) {
    robocopy $Source $Target @options /L | Where-Object { $_.Trim() }
    if ($LASTEXITCODE -ge 8) { Stop-Script "robocopy failed with code $LASTEXITCODE." }
    exit 0
}
$ini = "$Target\scidavis.ini"
$before = if (Test-Path $ini) { (Get-FileHash $ini).Hash }
$copied = @(robocopy $Source $Target @options | Where-Object { $_.Trim() })
if ($LASTEXITCODE -ge 8) { $copied | Select-Object -Last 10; Stop-Script "robocopy failed with code $LASTEXITCODE. Run this again: the copy may be incomplete." }
if ((Get-FileHash "$Source\scidavis.exe").Hash -ne (Get-FileHash "$Target\scidavis.exe").Hash) { Stop-Script 'The program in the target is not the new one.' }
if ($before -and $before -ne (Get-FileHash $ini).Hash) { Stop-Script 'scidavis.ini has changed during the copy.' }
Write-Host "Done: $($copied.Count) files updated in $Target, the settings are as before." -ForegroundColor Green
exit 0
