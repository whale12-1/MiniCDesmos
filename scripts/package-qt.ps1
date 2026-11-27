# package-qt.ps1 - "портативная" папка с Qt-версией: exe + DLL через windeployqt.
#
#   .\scripts\package-qt.ps1            # dist\Grapher-Qt\
#   .\scripts\package-qt.ps1 -Zip       # + dist\Grapher-Qt-win64.zip
param(
    [string]$OutDir = "",
    [switch]$Zip
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build-qt\grapher-qt.exe'
if (-not (Test-Path $exe)) {
    throw "Нет build-qt\grapher-qt.exe. Соберите: cmake --preset qt; cmake --build --preset qt"
}
if (-not $OutDir) { $OutDir = Join-Path $root 'dist\Grapher-Qt' }

Remove-Item -Recurse -Force $OutDir -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $OutDir | Out-Null
Copy-Item -LiteralPath $exe -Destination $OutDir
Copy-Item -LiteralPath (Join-Path $root 'res\app.ico') -Destination $OutDir -ErrorAction SilentlyContinue

$deploy = 'C:\Qt\6.10.0\mingw_64\bin\windeployqt.exe'
if (Test-Path $deploy) {
    & $deploy --release --no-translations --no-system-d3d-compiler --no-opengl-sw `
        (Join-Path $OutDir 'grapher-qt.exe')
    if ($LASTEXITCODE -ne 0) { Write-Warning "windeployqt вернул код $LASTEXITCODE" }
} else {
    Write-Warning "windeployqt не найден ($deploy): DLL Qt придётся положить рядом вручную."
}

$zipPath = Join-Path $root 'dist\Grapher-Qt-win64.zip'
if ($Zip) {
    Remove-Item -Force $zipPath -ErrorAction SilentlyContinue
    Compress-Archive -Path (Join-Path $OutDir '*') -DestinationPath $zipPath
    Write-Host "Архив: $zipPath" -ForegroundColor Green
}
Write-Host "Готово: $OutDir" -ForegroundColor Green
