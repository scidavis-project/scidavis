<#
 Runs the script tests of SciDAVis (tests/py/test_*.py) with a built program.

   pwsh tests/run-tests.ps1 [-Exe path\to\scidavis.exe] [-Filter formulas]

Each file runs in its own program start (python scidavis.exe -x file). scidavis.ini next to the exe
is saved and put back. Exit code 0 = everything passed.
#>
param([string]$Exe = (Join-Path $PSScriptRoot '..\dist\scidavis.exe'), [string]$Filter = '*')
$Exe = (Resolve-Path $Exe).Path
$dir = Split-Path $Exe
$ini = Join-Path $dir 'scidavis.ini'
$bak = Join-Path ([IO.Path]::GetTempPath()) 'scidavis-ini.bak'
if (Test-Path $ini) { Copy-Item $ini $bak -Force }
$env:SCIDAVIS_TESTS_DIR = Join-Path $PSScriptRoot 'py'
$failed = 0; $total = 0
try {
    foreach ($f in Get-ChildItem (Join-Path $PSScriptRoot 'py') -Filter "test_$Filter.py") {
        $out = Join-Path ([IO.Path]::GetTempPath()) ("scidavis-test-" + $f.BaseName + ".txt")
        Remove-Item $out -ErrorAction SilentlyContinue
        $env:SCIDAVIS_TEST_OUT = $out
        $p = Start-Process $Exe -ArgumentList '-x', $f.FullName -PassThru
        if (-not $p.WaitForExit(180000)) { Stop-Process -Id $p.Id -Force; Write-Host "TIMEOUT $($f.Name)"; $failed++; continue }
        if (-not (Test-Path $out)) { Write-Host "NO RESULT $($f.Name) (exit $($p.ExitCode))"; $failed++; continue }
        $lines = Get-Content $out
        $bad = $lines | Where-Object { $_ -like 'FAIL *' }
        Write-Host ("{0}: {1}" -f $f.Name, ($lines | Select-Object -Last 1))
        $bad | ForEach-Object { Write-Host "  $_" }
        $total += ($lines | Where-Object { $_ -like 'PASS *' -or $_ -like 'FAIL *' }).Count
        $failed += @($bad).Count
    }
} finally {
    if (Test-Path $bak) { Copy-Item $bak $ini -Force }
}
Write-Host "TOTAL $total checks, $failed failed"
exit ([int]($failed -gt 0))
