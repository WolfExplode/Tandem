# Builds Tandem.exe into the Tandem folder. Compiles in a short temp path to stay under Windows' path limit.
param([string]$Work = (Join-Path $env:TEMP 'tandem-build'))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force "$Work\in\src", "$PSScriptRoot\Tandem" | Out-Null
Copy-Item "$PSScriptRoot\CMakeLists.txt" "$Work\in\" -Force
Copy-Item "$PSScriptRoot\src\*" "$Work\in\src\" -Force
if (-not (Test-Path "$Work\out\Tandem.sln")) { cmake -S "$Work\in" -B "$Work\out" -G 'Visual Studio 17 2022' -A x64; if ($LASTEXITCODE) { exit 1 } }
# Always a full rebuild: Visual Studio does not notice changed headers in a folder under TEMP.
cmake --build "$Work\out" --config Release --clean-first
if ($LASTEXITCODE) { exit 1 }
# A running copy can't be overwritten, but it can be renamed; it keeps running until you close it.
$exe = "$PSScriptRoot\Tandem\Tandem.exe"
Remove-Item "$PSScriptRoot\Tandem\Tandem.old*.exe" -ErrorAction SilentlyContinue
try { Copy-Item "$Work\out\Release\Tandem.exe" $exe -Force -ErrorAction Stop }
catch { Rename-Item $exe "Tandem.old$(Get-Random).exe"; Copy-Item "$Work\out\Release\Tandem.exe" $exe; Write-Output 'Tandem is running: its Update button starts the new version.' }
