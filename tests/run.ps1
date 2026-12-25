# Runs the tests hidden, against a throwaway folder in TEMP. Give another -Work to run them twice at the same time.
param([string]$Work = (Join-Path $env:TEMP 'tandem-tests'))
Remove-Item -Recurse -Force "$work\out", "$work\data", "$work\temp" -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force "$work\out", "$work\data", "$work\temp" | Out-Null
$env:TANDEM_FIXTURE = "$work\tandem-fixture"
$env:TANDEM_OUT = "$work\out"
$env:SEVENZIP_KEY = 'HKCU\Software\TandemTests\7-Zip'  # instead of your own 7-Zip settings
python "$PSScriptRoot\fixture.py" $env:TANDEM_FIXTURE
if ($LASTEXITCODE) { exit 1 }  # without the sample files the tests would run in whatever folder Tandem opens
$temp = $env:TEMP, $env:TMP
$env:TANDEM_LOOK = "$PSScriptRoot\..\Tandem\look"
$env:TANDEM_VIEW3D = "$PSScriptRoot\..\Tandem\view3d.exe"  # beside Tandem, not beside the data of a test
$env:TEMP = $env:TMP = "$work\temp"  # what the addons leave there goes with the rest
# Each test has its own data folder, so they run side by side. The first eight never show a window.
# The others draw a real one, on a hidden desktop (where Everything can't be reached).
$exe = "$PSScriptRoot\..\Tandem\Tandem.exe"
$jobs = @(
    foreach ($t in 'run', 'runaway', 'tools', 'meta', 'exif', 'bars', 'find', 'quicklook') { Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
    foreach ($t in 'resize', 'look', 'look2', 'look3', 'look4', 'look5', 'look6', 'look7', 'tray', 'menus', 'projects', 'undock', 'docks', 'assets', 'library', 'pictures', 'view3d', 'alike', 'findpicture', 'hover') { Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 55, "`"$exe`"", '--test', "`"$PSScriptRoot\$t.js`"", '--data', "`"$work\data\$t`"" }
    # Starts from an older session, and restarts once.
    python "$PSScriptRoot\oldsession.py" $env:TANDEM_FIXTURE "$work\data\session"
    Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 55, "`"$exe`"", '--test', "`"$PSScriptRoot\session.js`"", '--data', "`"$work\data\session`""
    # The apps, from Tandem's side.
    $env:TANDEM_APPS = "$PSScriptRoot\..\Tandem\apps"; Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\apps.js`"", '--data', "`"$work\data\apps`""; $env:TANDEM_APPS = ''
    # The Git test comes in six parts, on repositories it makes itself.
    foreach ($i in 1..6) { $env:TANDEM_PART = $i; Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 75, "`"$exe`"", '--test', "`"$PSScriptRoot\git.js`"", '--data', "`"$work\data\git$i`"" }
    # The console test comes in four parts that don't depend on each other.
    foreach ($i in 1..4) { $env:TANDEM_PART = $i; Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\console.js`"", '--data', "`"$work\data\console$i`"" }
    $env:TANDEM_PART = ''
    $was = $env:PATH; $env:PATH = "$env:TANDEM_FIXTURE\Path\shims;$env:TANDEM_FIXTURE\Path\late;$was"
    Start-Process $exe -PassThru -ArgumentList '--test', "`"$PSScriptRoot\path.js`"", '--data', "`"$work\data\path`""
    $env:PATH = $was
    # This one replaces its own copy of the program and presses the Update button.
    $app = "$work\data\app"; New-Item -ItemType Directory -Force $app | Out-Null; Copy-Item $exe "$app\Tandem.exe"; Copy-Item "$PSScriptRoot\..\Tandem\addons" $app -Recurse -Force -Exclude 'my-*'
    Start-Process python -PassThru -NoNewWindow -ArgumentList "`"$PSScriptRoot\hidden.py`"", 40, "`"$app\Tandem.exe`"", '--test', "`"$PSScriptRoot\update.js`"", '--data', "`"$work\data\update`""
)
$env:TEMP, $env:TMP = $temp
$jobs | Wait-Process -Timeout 90 -ErrorAction SilentlyContinue
foreach ($j in $jobs) { if (-not $j.HasExited) { Write-Output "FAIL  didn't close: $((Get-CimInstance Win32_Process -Filter "ProcessId=$($j.Id)").CommandLine)"; $j.Kill() } }
foreach ($i in 1..100) { if ((Test-Path "$work\out\update.txt") -and (Test-Path "$work\out\session.txt")) { break }; Start-Sleep -Milliseconds 200 }  # written by their second copies
Get-Content "$work\out\result.txt", "$work\out\runaway.txt", "$work\out\tools.txt", "$work\out\meta.txt", "$work\out\exif.txt", "$work\out\bars.txt", "$work\out\console*.txt", "$work\out\find.txt", "$work\out\quicklook.txt", "$work\out\path.txt", "$work\out\tray.txt", "$work\out\menus.txt", "$work\out\projects.txt", "$work\out\undock.txt", "$work\out\docks.txt", "$work\out\session.txt", "$work\out\assets.txt", "$work\out\library.txt", "$work\out\pictures.txt", "$work\out\view3d.txt", "$work\out\alike.txt", "$work\out\findpicture.txt", "$work\out\hover.txt", "$work\out\apps.txt", "$work\out\git*.txt", "$work\out\update.txt"
python "$PSScriptRoot\checkmeta.py" $env:TANDEM_FIXTURE
python -B "$PSScriptRoot\apps.py" "$work\apps"  # the apps by themselves. After the rest, as encoding keeps the PC busy. Needs what is in apps\requirements.txt
Write-Output "Pictures to look over: $work\out"
