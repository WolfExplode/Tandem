# Runs the tests hidden, against a throwaway folder in TEMP.
$work = Join-Path $env:TEMP 'tandem-tests'
Remove-Item -Recurse -Force "$work\out", "$work\data" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$work\out", "$work\data" | Out-Null
$env:TANDEM_FIXTURE = "$work\tandem-fixture"
$env:TANDEM_OUT = "$work\out"
python "$PSScriptRoot\fixture.py" $env:TANDEM_FIXTURE
foreach ($t in 'run', 'runaway') { Start-Process "$PSScriptRoot\..\Tandem\Tandem.exe" -ArgumentList '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data`"" -Wait }
Get-Content "$work\out\result.txt", "$work\out\runaway.txt"
