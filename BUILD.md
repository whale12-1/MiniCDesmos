# Сборка Grapher

Проект собирается двумя равнозначными способами: **CMake + Ninja** (работает из
PowerShell/cmd, ничего кроме компилятора не требует) и **Make** (`mingw32-make`
из MSYS2/Git Bash, этот же путь использует CI). Результат одинаковый —
статический `build/grapher.exe` без внешних DLL.

## Что нужно

| Компонент | Проверено на этой машине | Обязателен |
|---|---|---|
| MinGW-w64 GCC x86_64 (UCRT) | GCC 14.2.0 (MSYS2 UCRT64), GCC 13.2.0 (WinLibs из Strawberry Perl) | да |
| `windres` (binutils) | 2.43.1 (из того же тулчейна, что и gcc) | да |
| CMake ≥ 3.21 | 3.29.2 | да для CMake-сборки |
| Ninja | 1.12.0 | да (или любой генератор CMake) |
| Python, `python-docx`, `Pillow`, `mpmath` | — | **нет**: только для `report/`, `tools/` и перегенерации эталонов |

Скачивать ничего не нужно, если `gcc`, `windres`, `cmake` и `ninja` уже есть в
`PATH`. Если компилятора нет: `winget install BrechtSanders.WinLibs.POSIX.UCRT`.

## Быстрый старт (PowerShell, рекомендуется)

```powershell
cmake --preset ucrt64                          # выбрать тулчейн (см. таблицу пресетов)
cmake --build --preset ucrt64                  # собрать grapher, test_core, bench
ctest --preset ucrt64 --output-on-failure      # модульные тесты ядра
build\grapher.exe                              # запустить программу
```

Пресеты (`CMakePresets.json`) отличаются только компилятором и `windres`:

| Пресет | Тулчейн | Когда использовать |
|---|---|---|
| `ucrt64` | `C:/msys64/ucrt64/bin` | как в CI, GCC 14 |
| `strawberry` | `C:/Strawberry/c/bin` | WinLibs GCC 13 (первый `gcc` в PATH) |
| `path` | первый `gcc`/`windres` из `PATH` | другие машины, WinLibs/WinGet |
| `qt` | `C:/Qt/6.10.0/mingw_64` + `C:/Qt/Tools/mingw1310_64` | Qt-версия: `build-qt\grapher-qt.exe` |

Каталог сборки у всех пресетов один — `build/`. При смене пресета добавьте
`--fresh` (иначе CMake сообщит о несовпадении кэша):

```powershell
cmake --preset strawberry --fresh
cmake --build --preset strawberry
```

Если пресеты не подходят, те же флаги задаются вручную:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe `
      -DCMAKE_RC_COMPILER=C:/msys64/ucrt64/bin/windres.exe
cmake --build build
```

## Артефакты

| Файл | Что это |
|---|---|
| `build/grapher.exe` | программа (GUI, `-mwindows`, точка входа `wWinMain`, 8 МБ стека, статическая) |
| `build/test_core.exe` | модульные тесты ядра; код возврата = число FAIL |
| `build/bench.exe` | замер скорости VM и построения сцены |
| `build/examples/*.svg` | SVG примеров, созданные целью `check-examples` |
| `build/nomanifest/default-manifest.o` | пустая заглушка штатного манифеста MinGW (см. ниже) |

## Полезные цели и команды

```powershell
build\test_core.exe                                   # подробный PASS/FAIL/WARN
cmake --build build --target bench-run                # бенчмарк
cmake --build build --target check-examples           # SVG примеров против tests/golden
cmake --build build --target golden                   # пересоздать эталоны (осознанно!)
cmake --build build --target clean                    # удалить объектные файлы
Remove-Item -Recurse -Force build                     # полный сброс (удалит и CMake-кэш)
```

Пакетный режим — проверка без графического интерфейса (PowerShell не ждёт
окончания GUI-программы, поэтому `-Wait`):

```powershell
Start-Process build\grapher.exe -Wait -ArgumentList `
  '--input','examples\03_roots.txt','--view','-4','4','-3','4',`
  '--size','1200','800','--no-ini','--svg','build\examples\03_roots.svg'
```

Из `cmd` то же самое: `build\grapher.exe --input examples\03_roots.txt --view -4 4 -3 4 --size 1200 800 --no-ini --svg build\examples\03_roots.svg`
(`cmd` ждёт завершения программы, PowerShell — нет).

Ожидаемый результат тестов: **358 passed, 0 failed, 3 warnings** (предупреждения
ожидаемые: у `gamma` и `n!` нет производной, `sign(0) = 0` считается корнем).
Тесты парсера на Catch2 v2 (`build\test_parser.exe`, 557 проверок в 32 кейсах)
запускаются тем же `ctest`; можно фильтровать по тегам:
`build\test_parser.exe "[parser]"`. Заголовок Catch2 лежит в репозитории
(`third_party/catch2/catch.hpp`), скачивать ничего не нужно.

### Qt-версия интерфейса

```powershell
cmake --preset qt
cmake --build --preset qt
scripts\run-qt.ps1                                  # exe + DLL Qt в PATH
scripts\package-qt.ps1 -Zip                         # dist\Grapher-Qt + архив (windeployqt)
```

`grapher-qt.exe` использует Qt 6.10 и MinGW 13.1 из `C:\Qt` (Qt собран этим
компилятором, другой MinGW не подойдёт по ABI). Пакетный режим:

```powershell
build-qt\grapher-qt.exe --input examples\03_roots.txt --view -4 4 -3 4 `
  --size 1200 800 --no-ini --pi --svg build-qt\out.svg --png build-qt\out.png
```

### Режим «начальник» (шутка)

```powershell
tools\prank.ps1              # уровень 1
tools\prank.ps1 -Level 2     # хаос
tools\prank.ps1 -Off         # обычный запуск
```

Паник-клавиша **Ctrl+Shift+F12** возвращает обычное управление; переменные
окружения действуют только на запущенный процесс, поэтому «починить» —
значит просто запустить программу без скрипта. В интерфейсе пранк ничем не
выдаёт себя: ни кнопок, ни пунктов меню, ни подсказок — только поведение.

## Как устроена CMake-сборка

* Один `CMakeLists.txt` собирает статическую библиотеку `grapher_core`
  (`expr`, `numeric`, `scene`, `platform`) и цели `grapher` (Win32), `test_core`,
  `bench`, `test_parser` (Catch2 v2) и `grapher_qt` (Qt 6 Widgets, если найден).
* Тесты парсера берут заголовок из `third_party/catch2/catch.hpp`; глобальный
  `-D_UNICODE` отключается для них макросом `DO_NOT_USE_WMAIN`, иначе Catch2
  сделал бы точкой входа `wmain`.
* Ассемблер `src/expr/vm_x64.S` и `src/platform/fpu_x64.S` подключаются как язык
  **ASM** — CMake берёт в роли ассемблера тот же `gcc`, поэтому файлы проходят
  через препроцессор (`#if _WIN32` выбирает соглашение о вызовах).
* Флаги C (`-O2 -Wall -Wextra -Wno-unused-parameter -fno-math-errno`,
  `-std=c11`) применяются только к C-файлам через `$<COMPILE_LANGUAGE:C>`.
* `res/app.rc` компилируется `windres` (`-O coff`), каталог `res` добавлен в
  include — так находятся `app.ico` и `app.manifest`.
* Штатный `default-manifest.o` MinGW конфликтует с `res/app.manifest`. Поэтому
  из `res/empty_manifest.c` готовится пустой объект в
  `build/nomanifest/default-manifest.o` и линковка идёт с
  `-B build/nomanifest/` (тот же приём, что в Makefile).
* `check-examples`/`golden` реализованы скриптом `cmake/check_examples.cmake`,
  который запускается через `cmake -P` — без `sh`, `cmp` и циклов командной строки.

## Сборка через Make (MSYS2 / Git Bash)

```bash
mingw32-make            # build/grapher.exe
mingw32-make test       # тесты ядра
mingw32-make bench      # бенчмарк
mingw32-make check-examples
mingw32-make golden
mingw32-make clean
```

Рецепты Makefile написаны для POSIX-шелла (`mkdir -p`, `echo "" | …`, `cmp`,
`basename`, `rm -rf`). GNU Make под Windows по умолчанию вызывает `cmd.exe`,
поэтому:

* из MSYS2/Git Bash — работает как есть;
* из PowerShell/cmd — либо `C:\msys64\usr\bin\make.exe`, либо CMake-сборка выше;
* `mingw32-make` из `cmd`/PowerShell **не соберёт проект** (шаг
  `build/nomanifest/default-manifest.o` использует конвейер `sh`).

## Частые проблемы

| Симптом | Причина и что делать |
|---|---|
| `Нужен MinGW-w64 GCC (Windows x64)` | CMake нашёл MSVC/clang. Задайте `-DCMAKE_C_COMPILER=...gcc.exe` или используйте пресет |
| `CMake Error: ... CMAKE_C_COMPILER not found` | путь в пресете не существует; используйте пресет `path` |
| `The current CMakeCache.txt is different...` | в `build/` уже сконфигурирован другой компилятор: `cmake --preset <имя> --fresh` |
| `mkdir: invalid option -- p` / `syntax error` при `mingw32-make` | запуск из cmd; см. раздел про Make выше |
| `check-examples` печатает `DIFF` для всех примеров | размер холста зависит от DPI и метрик окна, поэтому координаты в SVG отличаются от эталонов, снятых на другой машине. Это не ошибка сборки; после осознанного изменения вывода эталоны пересоздаёт цель `golden` |
| `ctest` падает | код возврата `test_core` = число FAIL; запустите `build\test_core.exe` и найдите строки `FAIL:` |
| Предупреждения нового GCC | сборка не ломается; сообщите текст предупреждения — флаги заданы в одном месте (`CMakeLists.txt`) |

## Настройки и журнал

`grapher.ini` и `grapher.log` лежат в `%APPDATA%\Grapher`. Если рядом с
`grapher.exe` уже есть `grapher.ini`, программа работает в переносном режиме и
хранит оба файла рядом с собой (в `build/`). Журнал после 1 МБ
переименовывается в `grapher.log.1`.

