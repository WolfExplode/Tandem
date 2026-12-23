# Runs the tests hidden, against a throwaway folder in TEMP.
$work = Join-Path $env:TEMP 'tandem-tests'
Remove-Item -Recurse -Force "$work\out", "$work\data" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$work\out", "$work\data" | Out-Null
$env:TANDEM_FIXTURE = "$work\tandem-fixture"
$env:TANDEM_OUT = "$work\out"
python "$PSScriptRoot\fixture.py" $env:TANDEM_FIXTURE
# Each test has its own data folder, so they run side by side. The first three never show a window.
# The others draw a real one, on a hidden desktop (where Everything can't be reached).
$exe = "$PSScriptRoot\..\Tandem\Tandem.exe"
$jobs = @(
    foreach ($t in 'run', 'runaway', 'tools') { Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
    foreach ($t in 'resize', 'look', 'look2') { Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 55, "`"$exe`"", '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
)
$jobs | Wait-Process
Get-Content "$work\out\result.txt", "$work\out\runaway.txt", "$work\out\tools.txt"
Write-Output "Pictures to look over: $work\out"
