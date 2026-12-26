## Build, test, list lines and branches missed by unit tests
get_filename_component(project_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

find_program(llvm_profdata llvm-profdata REQUIRED)
find_program(llvm_cov llvm-cov REQUIRED)
find_program(awk awk REQUIRED)
find_program(jq jq REQUIRED)

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(preset macos-clang-coverage)
else()
    set(preset linux-clang-coverage)
endif()

set(build_dir "${project_root}/.build/${preset}")
set(coverage_dir "${build_dir}/coverage")
file(REMOVE_RECURSE "${coverage_dir}")

execute_process(
    COMMAND ${CMAKE_COMMAND} --workflow --preset ${preset}
    WORKING_DIRECTORY "${project_root}"
    RESULT_VARIABLE result
)
if(result)
    message(FATAL_ERROR "cmake --workflow --preset ${preset} failed")
endif()

function(coverage_report name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "TEST;SCOPE" "SOURCES")

    set(output "${coverage_dir}/${name}")
    set(data
        "${build_dir}/${arg_TEST}"
        "-instr-profile=${output}.profdata"
        "-ignore-filename-regex=.*(test|bench)\\.(cpp|hpp)$"
        "${arg_SCOPE}"
    )

    execute_process(
        COMMAND ${llvm_profdata} merge -sparse "${coverage_dir}/${arg_TEST}.profraw" -o "${output}.profdata"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${llvm_cov} export ${data}
        COMMAND ${jq} -r -f "${project_root}/cmake/coverage-lines.jq"
        WORKING_DIRECTORY "${project_root}"
        OUTPUT_FILE "${output}.uncovered"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${llvm_cov} show ${data} -show-branches=count -show-instantiations=false -use-color=false
        COMMAND ${awk}
            -v "root=${project_root}"
            -f "${project_root}/cmake/coverage-misses.awk"
            "${output}.uncovered" -
        WORKING_DIRECTORY "${project_root}"
        OUTPUT_VARIABLE misses
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${llvm_cov} export ${data} --format=lcov
        COMMAND ${awk} -f "${project_root}/cmake/coverage-lcov.awk"
        WORKING_DIRECTORY "${project_root}"
        OUTPUT_FILE "${output}.lcov"
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND ${llvm_cov} show ${data}
            -format=html
            "-output-dir=${output}"
            -show-branches=count
            -show-instantiation-summary
            --Xdemangler=c++filt
            --Xdemangler=-n
        WORKING_DIRECTORY "${project_root}"
        COMMAND_ERROR_IS_FATAL ANY
    )

    if(NOT misses)
        set(misses "no misses\n")
    endif()

    file(REMOVE "${output}.uncovered")
    file(STRINGS "${output}.lcov" seen REGEX "^SF:" ENCODING UTF-8)
    string(REPLACE "SF:${project_root}/" "" seen "${seen}")
    set(unseen ${arg_SOURCES})
    list(REMOVE_ITEM unseen ${seen})
    list(FILTER unseen EXCLUDE REGEX "\\.cpp$")
    if(unseen)
        list(JOIN unseen " " unseen)
        string(APPEND misses "no coverage data: ${unseen}\n")
    endif()

    file(WRITE "${output}.txt" "${misses}")
    message(STATUS
        "Coverage ${name}: .build/${preset}/coverage/${name}{.txt,.lcov,.profdata,/index.html}\n"
        "${misses}"
    )
endfunction()

include("${project_root}/pal/list.cmake")

coverage_report(unit
    TEST pal_test
    SCOPE pal/
    SOURCES ${pal_sources}
)
