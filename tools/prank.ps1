<#
.SYNOPSIS
    Режим "начальник": запускает Qt-версию Grapher с намеренно непредсказуемым
    управлением. Шутка для начальства - и легко отменяется.

.DESCRIPTION
    Уровень 1 (по умолчанию): колесо мыши работает наоборот, подписи кнопок
    "плывут", положение окна иногда дёргается.
    Уровень 2: плюс случайное направление перетаскивания холста, случайный шаг
    масштаба, перескоки фокуса и случайно выбранный график.

    Ничего не сохраняется в систему: переменные окружения действуют только на
    запущенный процесс. Вернуть обычное управление:
      * Ctrl+Shift+F12 прямо в программе (паник-клавиша), либо
      * просто закрыть программу и запустить её обычным способом.

.EXAMPLE
    .\tools\prank.ps1
    .\tools\prank.ps1 -Level 2 -InputFile examples\01_basics.txt
    .\tools\prank.ps1 -Off
#>
param(
    [ValidateSet(1, 2)][int]$Level = 1,
    [string]$InputFile = "",
    [string]$Exe = "",
    [switch]$Off,
    [switch]$NoLaunch
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not $Exe) {
    foreach ($cand in @("$root\build-qt\grapher-qt.exe", "$root\build\grapher.exe")) {
        if (Test-Path $cand) { $Exe = $cand; break }
    }
}
if (-not $Exe -or -not (Test-Path $Exe)) {
    throw "Не найден grapher-qt.exe. Соберите: cmake --preset qt; cmake --build --preset qt"
}

# Qt DLL лежат рядом с Qt, а не с exe: добавляем в PATH только для этого запуска.
foreach ($bin in @('C:\Qt\6.10.0\mingw_64\bin', 'C:\Qt\Tools\mingw1310_64\bin')) {
    if (Test-Path $bin) { $env:PATH = "$bin;$env:PATH" }
}

if ($Off) {
    Remove-Item Env:GRAPHER_PRANK -ErrorAction SilentlyContinue
    Remove-Item Env:GRAPHER_PRANK_SEED -ErrorAction SilentlyContinue
    Write-Host 'Обычный режим: управление как всегда.' -ForegroundColor Green
} else {
    $env:GRAPHER_PRANK = "$Level"
    $env:GRAPHER_PRANK_SEED = "$(Get-Random -Maximum 100000)"
    $title = if ($Level -ge 2) { 'полный хаос' } else { 'мягкая шалость' }
    Write-Host ('Режим "начальник": {0} (уровень {1}, seed {2}).' -f $title, $Level, $env:GRAPHER_PRANK_SEED) -ForegroundColor Yellow
    Write-Host 'Паник-клавиша: Ctrl+Shift+F12. Настройки не сохраняются - перезапуск всё вернёт.' -ForegroundColor DarkGray
}

if ($NoLaunch) { return }

$appArgs = @()
if ($InputFile) { $appArgs += @('--input', (Resolve-Path $InputFile).Path) }
if ($appArgs.Count -gt 0) {
    Start-Process -FilePath $Exe -ArgumentList $appArgs
} else {
    Start-Process -FilePath $Exe
}
