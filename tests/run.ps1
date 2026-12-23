# Runs the tests hidden, against a throwaway folder in TEMP.
$work = Join-Path $env:TEMP 'tandem-tests'
Remove-Item -Recurse -Force "$work\out", "$work\data" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$work\out", "$work\data" | Out-Null
$env:TANDEM_FIXTURE = "$work\tandem-fixture"
$env:TANDEM_OUT = "$work\out"
$env:OPUS_SETTINGS = "$work\tandem-fixture\Opus"
python "$PSScriptRoot\fixture.py" $env:TANDEM_FIXTURE
# Each test has its own data folder, so they run side by side. The first seven never show a window.
# The others draw a real one, on a hidden desktop (where Everything can't be reached).
$exe = "$PSScriptRoot\..\Tandem\Tandem.exe"
$jobs = @(
    foreach ($t in 'run', 'runaway', 'tools', 'meta', 'exif', 'bars', 'find') { Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
    foreach ($t in 'resize', 'look', 'look2', 'look3', 'look4', 'look5', 'look6', 'tray', 'menus') { Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 55, "`"$exe`"", '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
    # The console test comes in four parts that don't depend on each other.
    foreach ($i in 1..4) { $env:TANDEM_PART = $i; Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\console.js`"", '--data', "`"$work\data\console$i`"" }
    $env:TANDEM_PART = ''
    $was = $env:PATH; $env:PATH = "$env:TANDEM_FIXTURE\Path\shims;$env:TANDEM_FIXTURE\Path\late;$was"
    Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\path.js`"", '--data', "`"$work\data\path`""
    $env:PATH = $was
    # This one replaces its own copy of the program and presses the Update button.
    $app = "$work\data\app"; New-Item -ItemType Directory -Force $app | Out-Null; Copy-Item $exe "$app\Tandem.exe"
    Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 40, "`"$app\Tandem.exe`"", '--test', "`"$PSScriptRoot\update.js`"", '--data', "`"$work\data\update`""
)
$jobs | Wait-Process
foreach ($i in 1..100) { if (Test-Path "$work\out\update.txt") { break }; Start-Sleep -Milliseconds 200 }  # written by the second copy
Get-Content "$work\out\result.txt", "$work\out\runaway.txt", "$work\out\tools.txt", "$work\out\meta.txt", "$work\out\exif.txt", "$work\out\bars.txt", "$work\out\console*.txt", "$work\out\find.txt", "$work\out\path.txt", "$work\out\tray.txt", "$work\out\menus.txt", "$work\out\update.txt"
python "$PSScriptRoot\checkmeta.py" $env:TANDEM_FIXTURE
Write-Output "Pictures to look over: $work\out"
