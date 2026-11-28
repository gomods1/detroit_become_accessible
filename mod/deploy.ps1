# Copies the mod into the game folder: dinput8.dll (+pdb) next to the exe; prism.dll and lang\ into dbh_access\.
# Adds files only; never replaces game files. Undo: delete dinput8.dll and dbh_access\ from the game folder.
param([string]$Game = "S:\steam\steamapps\common\Detroit Become Human")
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$dir = Join-Path $Game "dbh_access"
New-Item -ItemType Directory -Force (Join-Path $dir "lang") | Out-Null
Copy-Item "$root\build\dinput8.dll" $Game -Force
Copy-Item "$root\build\dinput8.pdb" $dir -Force -ErrorAction SilentlyContinue
$prism = "C:\Users\Nitropc\code\libs\prism\prism-windows-x64\dynamic\release\bin"
foreach ($f in "prism.dll") { Copy-Item "$prism\$f" $dir -Force }
Copy-Item "$root\lang\*.txt" (Join-Path $dir "lang") -Force
New-Item -ItemType Directory -Force (Join-Path $dir "scenes") | Out-Null
Copy-Item "$root\scenes\*.txt" (Join-Path $dir "scenes") -Force
# Keep every deployed build's DLL + PDB (dumps\builds\<dll write time>) so crash dumps from
# %LOCALAPPDATA%\CrashDumps can be symbolized later (the log's first line names the build time).
$build = Join-Path $root "build"
$stamp = (Get-Item (Join-Path $build "dinput8.dll")).LastWriteTime.ToString("yyyyMMdd-HHmmss")
$arch = Join-Path $root "..\dumps\builds\$stamp"
if (-not (Test-Path $arch)) {
    New-Item -ItemType Directory -Force $arch | Out-Null
    Copy-Item (Join-Path $build "dinput8.dll"), (Join-Path $build "dinput8.pdb") $arch -Force
}
Write-Host "Deployed to $Game (build $stamp)"
