# Builds Tandem.exe into the Tandem folder. Compiles in a short temp path to stay under Windows' path limit.
param([string]$Work = (Join-Path $env:TEMP 'tandem-build'))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force "$Work\in\src", "$PSScriptRoot\Tandem" | Out-Null
Copy-Item "$PSScriptRoot\CMakeLists.txt" "$Work\in\" -Force
Copy-Item "$PSScriptRoot\src\*" "$Work\in\src\" -Force
if (-not (Test-Path "$Work\out\Tandem.sln")) { cmake -S "$Work\in" -B "$Work\out" -G 'Visual Studio 17 2022' -A x64; if ($LASTEXITCODE) { exit 1 } }
cmake --build "$Work\out" --config Release
if ($LASTEXITCODE) { exit 1 }
Copy-Item "$Work\out\Release\Tandem.exe" "$PSScriptRoot\Tandem\" -Force
