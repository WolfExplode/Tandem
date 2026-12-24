# Builds Tandem.exe into the Tandem folder. Compiles in a short temp path to stay under Windows' path limit.
param([string]$Work = (Join-Path $env:TEMP 'tandem-build'))
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force "$Work\in\src", "$PSScriptRoot\Tandem" | Out-Null
Copy-Item "$PSScriptRoot\CMakeLists.txt" "$Work\in\" -Force
Copy-Item "$PSScriptRoot\src\*" "$Work\in\src\" -Recurse -Force
# F3D, for the 3D view: the folder its thumbnails in Windows come from, Program Files, or the PATH. Without it the view is left out.
$f3d = @((Get-ItemProperty 'Registry::HKEY_CLASSES_ROOT\CLSID\{F3D0F3D0-7D37-4CCC-8999-4FDDDEBC5BE6}\InprocServer32' -ErrorAction SilentlyContinue).'(default)', "$env:ProgramFiles\F3D\bin\f3d.dll", (Get-Command f3d-console -ErrorAction SilentlyContinue).Source) |
    Where-Object { $_ } | ForEach-Object { Split-Path (Split-Path $_) } | Where-Object { (Test-Path "$_\lib\f3d.lib") -and (Test-Path "$_\include\f3d") } | Select-Object -First 1
cmake -S "$Work\in" -B "$Work\out" -G 'Visual Studio 17 2022' -A x64 "-DF3D_DIR=$("$f3d".Replace('\', '/'))"; if ($LASTEXITCODE) { exit 1 }
# Always a full rebuild: Visual Studio does not notice changed headers in a folder under TEMP.
cmake --build "$Work\out" --config Release --clean-first -- /m
if ($LASTEXITCODE) { exit 1 }
# A running copy can't be overwritten, but it can be renamed; it keeps running until you close it.
foreach ($name in 'Tandem', 'view3d') {
    $exe = "$PSScriptRoot\Tandem\$name.exe"
    Remove-Item "$PSScriptRoot\Tandem\$name.old*.exe" -ErrorAction SilentlyContinue
    if (-not (Test-Path "$Work\out\Release\$name.exe")) { continue }
    try { Copy-Item "$Work\out\Release\$name.exe" $exe -Force -ErrorAction Stop }
    catch { Rename-Item $exe "$name.old$(Get-Random).exe"; Copy-Item "$Work\out\Release\$name.exe" $exe; if ($name -eq 'Tandem') { Write-Output 'Tandem is running: its Update button starts the new version.' } }
}
if (-not $f3d) { Write-Output 'F3D was not found, so the 3D view was left out.' }
