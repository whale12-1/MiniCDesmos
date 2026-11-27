# ============================================================================
#  check_examples.cmake — SVG примеров против эталонов tests/golden.
#
#  Запуск (из CMakeLists.txt, цели check-examples / golden):
#     cmake -DGRAPHER=<grapher.exe> -DEXAMPLES=<examples/> -DGOLDEN=<tests/golden/>
#           -DOUT=<build/examples/> [-DWRITE_GOLDEN=ON] -P cmake/check_examples.cmake
#
#  Без WRITE_GOLDEN — сравнение байт с эталонами (код возврата 1 при расхождении),
#  с WRITE_GOLDEN — пересоздание эталонов. Никаких внешних утилит и шелла:
#  только cmake -E compare_files / copy и execute_process.
# ============================================================================

foreach(var GRAPHER EXAMPLES GOLDEN OUT)
    if(NOT DEFINED ${var})
        message(FATAL_ERROR "check_examples.cmake: не задана переменная ${var}")
    endif()
endforeach()

# Те же аргументы, что в Makefile (GOLDEN_ARGS).
set(VIEW_ARGS --view -6 6 -4.5 4.5 --size 1200 800 --no-ini)

file(MAKE_DIRECTORY "${OUT}")
file(GLOB example_files "${EXAMPLES}/*.txt")
list(SORT example_files)

if(NOT example_files)
    message(FATAL_ERROR "check_examples.cmake: в ${EXAMPLES} нет *.txt")
endif()

set(bad 0)
foreach(src ${example_files})
    get_filename_component(name "${src}" NAME_WE)
    set(svg "${OUT}/${name}.svg")

    execute_process(
        COMMAND "${GRAPHER}" --input "${src}" ${VIEW_ARGS} --svg "${svg}"
        RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(STATUS "FAIL ${name}: grapher завершился с кодом ${rc}")
        math(EXPR bad "${bad} + 1")
        continue()
    endif()

    if(WRITE_GOLDEN)
        file(MAKE_DIRECTORY "${GOLDEN}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E copy "${svg}" "${GOLDEN}/${name}.svg"
                        RESULT_VARIABLE rc)
        if(NOT rc EQUAL 0)
            message(STATUS "FAIL ${name}: не удалось записать эталон")
            math(EXPR bad "${bad} + 1")
        else()
            message(STATUS "golden ${name}")
        endif()
    elseif(NOT EXISTS "${GOLDEN}/${name}.svg")
        message(STATUS "NEW  ${name}: эталона нет (создайте цель golden)")
        math(EXPR bad "${bad} + 1")
    else()
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E compare_files "${svg}" "${GOLDEN}/${name}.svg"
            RESULT_VARIABLE rc)
        if(rc EQUAL 0)
            message(STATUS "OK   ${name}")
        else()
            message(STATUS "DIFF ${name}: ${svg} отличается от ${GOLDEN}/${name}.svg")
            math(EXPR bad "${bad} + 1")
        endif()
    endif()
endforeach()

if(bad GREATER 0)
    message(FATAL_ERROR "несовпадающих примеров: ${bad} (эталоны можно пересоздать целью golden)")
endif()
if(WRITE_GOLDEN)
    message(STATUS "эталоны записаны: ${GOLDEN}")
else()
    message(STATUS "все примеры совпадают с эталонами (${GOLDEN})")
endif()
