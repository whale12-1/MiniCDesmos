# run-qt.ps1 - запуск Qt-версии с DLL Qt в PATH (без windeployqt).
#
#   .\scripts\run-qt.ps1
#   .\scripts\run-qt.ps1 --input examples\03_roots.txt
param(
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$AppArgs
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build-qt\grapher-qt.exe'
if (-not (Test-Path $exe)) {
    throw "Нет build-qt\grapher-qt.exe. Соберите: cmake --preset qt; cmake --build --preset qt"
}
foreach ($bin in @('C:\Qt\6.10.0\mingw_64\bin', 'C:\Qt\Tools\mingw1310_64\bin')) {
    if (Test-Path $bin) { $env:PATH = "$bin;$env:PATH" }
}
if ($AppArgs -and $AppArgs.Count -gt 0) {
    Start-Process -FilePath $exe -ArgumentList $AppArgs
} else {
    Start-Process -FilePath $exe
}
