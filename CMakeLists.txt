# ============================================================================
#  Grapher — построение графиков функций (C11 + ассемблер x86-64, Win32)
#
#  Сборка через CMake + Ninja: не требует POSIX-шелла, работает из PowerShell
#  и cmd (Makefile остаётся для MSYS2/Git Bash и CI). Нужен MinGW-w64 GCC.
#
#  Быстрый старт (пресеты — CMakePresets.json):
#      cmake --preset ucrt64            # или strawberry / path
#      cmake --build --preset ucrt64
#      ctest --preset ucrt64 --output-on-failure
#
#  Цели:  grapher        — build/grapher.exe (основная программа)
#         test_core      — модульные тесты ядра (expr, numeric, scene)
#         bench          — замер скорости построения сцены
#         check-examples — SVG примеров против эталонов tests/golden (цель)
#         golden         — пересоздать эталоны (цель)
#         bench-run      — собрать и запустить бенчмарк (цель)
#         clean          — стандартная цель Ninja/Make
#
#  Слои исходного кода (зависимости только сверху вниз, см. README.md):
#      ui -> output -> scene -> numeric -> expr;  platform — служебный слой.
#  Ассемблер x86-64 (*.S, GNU as) — векторные ядра VM (expr/vm_x64.S) и
#  управляющее слово x87 (platform/fpu_x64.S); .S идут через препроцессор C,
#  поэтому собираются тем же gcc, что и C-файлы (язык ASM).
# ============================================================================
cmake_minimum_required(VERSION 3.21)

project(Grapher VERSION 1.0.0 LANGUAGES C CXX ASM RC)

# Проект использует -municode, -Wl,--stack, соглашения вызовов Windows x64 в
# *.S и синтаксис GNU as — MSVC/clang-cl не подходят.
if(NOT MINGW)
    message(FATAL_ERROR
        "Нужен MinGW-w64 GCC (Windows x64). Укажите компилятор, например:\n"
        "  cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe\n"
        "или используйте пресет: cmake --preset ucrt64")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Тип сборки (Release)" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Все исполняемые файлы — в каталог сборки (build/), как у Makefile,
# чтобы пути из README (build/grapher.exe) не менялись.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# Строгий IEEE 754: без -ffast-math (он ломает NaN-проверки и точность);
# -fno-math-errno лишь разрешает встраивать sqrt и т.п., на результат не влияет.
# Флаги ограничены языком C: ассемблер (*.S) не понимает -std=c11 и -Wall.
add_compile_options(
    $<$<COMPILE_LANGUAGE:C>:-O2>
    $<$<COMPILE_LANGUAGE:C>:-Wall>
    $<$<COMPILE_LANGUAGE:C>:-Wextra>
    $<$<COMPILE_LANGUAGE:C>:-Wno-unused-parameter>
    $<$<COMPILE_LANGUAGE:C>:-fno-math-errno>
    $<$<COMPILE_LANGUAGE:CXX>:-O2>
    $<$<COMPILE_LANGUAGE:CXX>:-Wall>
    $<$<COMPILE_LANGUAGE:CXX>:-Wextra>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-unused-parameter>)

add_compile_definitions(UNICODE _UNICODE _WIN32_WINNT=0x0A00 WINVER=0x0A00)

# ---------------------------------------------------------------- модули ----
# Ядро: переносимый C11 без windows.h (+ ассемблер и пул потоков).
set(EXPR_SOURCES
    src/expr/ast.c
    src/expr/builtins.c
    src/expr/compile.c
    src/expr/defs.c
    src/expr/deriv.c
    src/expr/document.c
    src/expr/lexer.c
    src/expr/libm.c
    src/expr/mathtab.c
    src/expr/parser.c
    src/expr/vm.c
    src/expr/vm_x64.S)

set(NUMERIC_SOURCES
    src/numeric/implicit.c
    src/numeric/polyset.c
    src/numeric/roots.c
    src/numeric/sample.c)

set(SCENE_SOURCES
    src/scene/format.c
    src/scene/scene.c
    src/scene/ticks.c
    src/scene/view.c)

set(PLATFORM_CORE_SOURCES
    src/platform/par_win32.c
    src/platform/fpu_x64.S)

set(CORE_SOURCES
    ${EXPR_SOURCES}
    ${NUMERIC_SOURCES}
    ${SCENE_SOURCES}
    ${PLATFORM_CORE_SOURCES})

# Приложение: вывод (растеризатор, кадр, SVG, PNG), журнал и интерфейс Win32.
set(OUTPUT_SOURCES
    src/output/png.c
    src/output/raster.c
    src/output/render.c
    src/output/svg.c)

set(UI_SOURCES
    src/ui/actions.c
    src/ui/app_main.c
    src/ui/batch.c
    src/ui/canvas.c
    src/ui/editor.c
    src/ui/help.c
    src/ui/panels.c
    src/ui/settings.c
    src/ui/theme.c
    src/ui/ui_util.c
    src/ui/widgets.c
    src/ui/window.c)

set(APP_SOURCES
    ${CORE_SOURCES}
    ${OUTPUT_SOURCES}
    src/platform/log_win32.c
    ${UI_SOURCES})

# ------------------------------------------ пустой манифест вместо штатного ----
# Штатный default-manifest.o MinGW конфликтует с res/app.manifest, который
# попадает в ресурсы через res/app.rc. Кладём в <build>/nomanifest/ пустой
# объект и линкуем с -B <build>/nomanifest/ — линковщик найдёт его раньше.
set(NOMANIFEST_DIR "${CMAKE_BINARY_DIR}/nomanifest")
set(NOMANIFEST_OBJ "${NOMANIFEST_DIR}/default-manifest.o")
file(MAKE_DIRECTORY "${NOMANIFEST_DIR}")
add_custom_command(
    OUTPUT "${NOMANIFEST_OBJ}"
    COMMAND "${CMAKE_C_COMPILER}" -x c -c "${CMAKE_CURRENT_SOURCE_DIR}/res/empty_manifest.c"
            -o "${NOMANIFEST_OBJ}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/empty_manifest.c"
    COMMENT "Пустой default-manifest.o (замена штатного манифеста MinGW)"
    VERBATIM)

# ------------------------------------------------------------ программа ----
# Ядро — статическая библиотека: её используют Win32-программа, тесты и
# Qt-фронтенд (src/qt). Зависимости по-прежнему только вниз.
add_library(grapher_core STATIC ${CORE_SOURCES})
target_include_directories(grapher_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(grapher WIN32
    ${OUTPUT_SOURCES}
    src/platform/log_win32.c
    ${UI_SOURCES}
    res/app.rc
    "${NOMANIFEST_OBJ}")

set_source_files_properties("${NOMANIFEST_OBJ}" PROPERTIES
    EXTERNAL_OBJECT TRUE
    GENERATED TRUE)

# res — для windres: app.rc ссылается на app.ico и app.manifest по имени.
target_include_directories(grapher PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/res")

# 8 МБ стека главного потока: рекурсивный спуск и обход дерева выражения.
# -municode — точка входа wWinMain; -B — каталог с пустым манифестом.
target_link_options(grapher PRIVATE
    -municode
    -static
    -Wl,--stack,8388608
    "-B${NOMANIFEST_DIR}/")

target_link_libraries(grapher PRIVATE grapher_core
    comctl32 comdlg32 gdi32 user32 shell32 dwmapi uxtheme ole32 advapi32)

# ---------------------------------------------------------------- тесты ----
add_executable(test_core tests/test_core.c)
target_include_directories(test_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(test_core PRIVATE grapher_core)
target_link_options(test_core PRIVATE -static -Wl,--stack,8388608)

add_executable(bench tests/bench.c)
target_link_libraries(bench PRIVATE grapher_core)
target_link_options(bench PRIVATE -static -Wl,--stack,8388608)

# Catch2 v2 (single header third_party/catch2/catch.hpp) — тесты парсера и языка.
set(CATCH2_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/third_party/catch2/catch.hpp")
if(EXISTS "${CATCH2_HEADER}")
    add_executable(test_parser tests/test_parser_catch.cpp)
    target_include_directories(test_parser PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/catch2"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    target_link_libraries(test_parser PRIVATE grapher_core)
    target_link_options(test_parser PRIVATE -static -Wl,--stack,8388608)
    # Глобально задан -D_UNICODE; без этого флага Catch2 v2 сделал бы точкой
    # входа wmain, а консольный линк MinGW ждёт main.
    target_compile_definitions(test_parser PRIVATE DO_NOT_USE_WMAIN)
else()
    message(WARNING "third_party/catch2/catch.hpp не найден — цель test_parser пропущена")
endif()

# ------------------------------------------------------------ Qt-фронтенд ----
# Qt 6 Widgets: интерфейс без нативных Win32-контролов (редактор, холст на
# QPainter, меню, экспорт). Собирается, если найден Qt6 (пресет qt).
find_package(Qt6 QUIET COMPONENTS Widgets)
if(Qt6_FOUND)
    qt_standard_project_setup()
    qt_add_executable(grapher_qt WIN32
        src/qt/main.cpp
        src/qt/mainwindow.cpp src/qt/mainwindow.h
        src/qt/plotview.cpp   src/qt/plotview.h
        src/qt/highlighter.cpp src/qt/highlighter.h
        src/qt/prank.cpp      src/qt/prank.h
        src/output/png.c
        src/output/svg.c
        src/platform/log_win32.c)
    target_link_libraries(grapher_qt PRIVATE grapher_core Qt6::Widgets)
    target_link_options(grapher_qt PRIVATE -static -Wl,--stack,8388608)
    set_target_properties(grapher_qt PROPERTIES OUTPUT_NAME "grapher-qt")
    message(STATUS "Qt6 найден: ${Qt6_DIR} — цель grapher_qt включена")
else()
    message(STATUS "Qt6 Widgets не найден — цель grapher_qt пропущена (см. пресет qt)")
endif()

# Код возврата test_core — число FAIL, поэтому ctest покажет падение при ошибках.
enable_testing()
add_test(NAME core COMMAND $<TARGET_FILE:test_core>)
if(TARGET test_parser)
    add_test(NAME parser COMMAND $<TARGET_FILE:test_parser>)
endif()

# ------------------------------------------------------------ утилиты ------
# Проверка примеров (и пересоздание эталонов) — скрипт cmake, без шелла.
add_custom_target(check-examples
    COMMAND "${CMAKE_COMMAND}"
            "-DGRAPHER=$<TARGET_FILE:grapher>"
            "-DEXAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/examples"
            "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden"
            "-DOUT=${CMAKE_BINARY_DIR}/examples"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_examples.cmake"
    DEPENDS grapher
    COMMENT "SVG примеров против эталонов tests/golden"
    USES_TERMINAL)

add_custom_target(golden
    COMMAND "${CMAKE_COMMAND}"
            "-DGRAPHER=$<TARGET_FILE:grapher>"
            "-DEXAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/examples"
            "-DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden"
            "-DOUT=${CMAKE_BINARY_DIR}/examples"
            -DWRITE_GOLDEN=ON
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_examples.cmake"
    DEPENDS grapher
    COMMENT "Пересоздание эталонов tests/golden"
    USES_TERMINAL)

add_custom_target(bench-run
    COMMAND $<TARGET_FILE:bench>
    DEPENDS bench
    COMMENT "Замер скорости построения сцены"
    USES_TERMINAL)
