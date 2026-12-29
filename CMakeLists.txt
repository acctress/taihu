cmake_minimum_required(VERSION 4.5)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(taihu VERSION 0.1.0 LANGUAGES CXX)

if (MSVC)
    add_compile_options(/MP)
endif ()

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    add_compile_options(-Wno-include-angled-in-module-purview)
endif ()

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(TAIHU_XIAO_TAG "v0.5.0" CACHE STRING "xiao tag")
set(TAIHU_XIAO_DIR "" CACHE PATH "use this xiao checkout instead of fetching")

include(FetchContent)

if (TAIHU_XIAO_DIR)
    add_subdirectory("${TAIHU_XIAO_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/xiao")
    message(STATUS "taihu: using xiao from ${TAIHU_XIAO_DIR}")
else ()
    FetchContent_Declare(xiao
            GIT_REPOSITORY https://github.com/acctress/xiao.git
            GIT_TAG ${TAIHU_XIAO_TAG}
            GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(xiao)
    message(STATUS "taihu: using xiao ${TAIHU_XIAO_TAG} from GitHub")
endif ()

FetchContent_Declare(clapp
        GIT_REPOSITORY https://github.com/acctress/clapp.git
        GIT_TAG cb12966aa45bd738edd40acef08892d3b28169bb
)
FetchContent_MakeAvailable(clapp)

file(GLOB_RECURSE TAIHU_MODULES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cppm")

add_library(taihu_core STATIC)
target_sources(taihu_core PUBLIC
        FILE_SET CXX_MODULES BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/source" FILES ${TAIHU_MODULES})
target_link_libraries(taihu_core PUBLIC xiao::xiao)

add_executable(taihu source/entry.cpp)
target_link_libraries(taihu PRIVATE taihu_core clapp::clapp)

target_compile_definitions(taihu PRIVATE TAIHU_VERSION="${PROJECT_VERSION}")

set_target_properties(taihu PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/exe"
        ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/lib"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bin/lib"
)

option(TAIHU_TESTS "build tests" ${PROJECT_IS_TOP_LEVEL})
if (TAIHU_TESTS)
    FetchContent_Declare(catch2
            URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.7.1.tar.gz
            URL_HASH SHA256=c991b247a1a0d7bb9c39aa35faf0fe9e19764213f28ffba3109388e62ee0269c)
    FetchContent_MakeAvailable(catch2)

    file(GLOB TAIHU_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    add_executable(taihu_tests ${TAIHU_TEST_SOURCES})
    target_link_libraries(taihu_tests PRIVATE taihu_core Catch2::Catch2WithMain)
    target_compile_definitions(taihu_tests PRIVATE TAIHU_EXE="$<TARGET_FILE:taihu>")
    add_dependencies(taihu_tests taihu)

    enable_testing()
    include("${catch2_SOURCE_DIR}/extras/Catch.cmake")
    catch_discover_tests(taihu_tests)

    add_test(NAME driver.preprocess
            COMMAND taihu -E -DLEVEL=3 -DNAME=name "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/macros.c")
    set_tests_properties(driver.preprocess PROPERTIES PASS_REGULAR_EXPRESSION
            "# 7 \"[^\"]*macros.c\"\r?\nint area = 640 \\* 480.\r?\nint level = 3.\r?\nint self = 0.\r?\n\r?\n\r?\nint width = WIDTH.\r?\nconst char\\* name = name.")

    function(taihu_cli_test name expected)
        add_test(NAME cli.${name} COMMAND taihu ${ARGN})
        set_tests_properties(cli.${name} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
    endfunction()

    set(TAIHU_MACROS_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/macros.c")
    taihu_cli_test(version "^taihu ${PROJECT_VERSION} \\(xiao [0-9.]+\\)" --version)
    taihu_cli_test(help "Usage: taihu \\[options\\] <files>\\.\\.\\." --help)
    taihu_cli_test(no_input "error: missing <files>" -E)
    taihu_cli_test(typo "did you mean '--dt'" --dtt "${TAIHU_MACROS_C}")
    taihu_cli_test(missing_value "'-D <name\\[=value\\]>' needs a value" "${TAIHU_MACROS_C}" -D)
    taihu_cli_test(define_forms "int level = 5.*name = 6" -EP -D LEVEL=5 -D=NAME=6 "${TAIHU_MACROS_C}")
    set(TAIHU_STANDARD_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/standard.c")
    taihu_cli_test(std_default "version = 202311L" -E "${TAIHU_STANDARD_C}")
    taihu_cli_test(std_c23 "version = 202311L" -E -std=c23 "${TAIHU_STANDARD_C}")
    taihu_cli_test(std_c11 "version = 201112L" -E -std=c11 "${TAIHU_STANDARD_C}")
    taihu_cli_test(std_two_dashes "version = 201112L" -E --std=c11 "${TAIHU_STANDARD_C}")
    taihu_cli_test(std_unknown "expected one of c11, c23" -E -std=c99 "${TAIHU_STANDARD_C}")
    set(TAIHU_RETURNS_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/returns.c")
    set(TAIHU_BROKEN_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/broken.c")
    set(TAIHU_NL "\r?\n")
    string(CONCAT TAIHU_AST
            "^FunctionDecl first 'int [(]void[)]'${TAIHU_NL}"
            "[|]-ReturnStmt <3:5>${TAIHU_NL}"
            "[|] `-IntegerLiteral <3:12> 'int' 1${TAIHU_NL}"
            "`-ReturnStmt <4:5>${TAIHU_NL}"
            "  `-IntegerLiteral <4:12> 'int' 2${TAIHU_NL}"
            "FunctionDecl main 'int [(]void[)]'${TAIHU_NL}"
            "`-ReturnStmt <9:5>${TAIHU_NL}"
            "  `-IntegerLiteral <9:12> 'int' 42${TAIHU_NL}$")
    taihu_cli_test(dump_ast "${TAIHU_AST}" --dump-ast "${TAIHU_RETURNS_C}")
    taihu_cli_test(dump_ir "^define @first.*return 1${TAIHU_NL}.*define @main.*return 42${TAIHU_NL}" --dump-ir "${TAIHU_RETURNS_C}")
    set(TAIHU_ARITHMETIC_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/arithmetic.c")
    taihu_cli_test(dump_ir_O0 "imul.*brif" --dump-ir "${TAIHU_ARITHMETIC_C}")
    taihu_cli_test(dump_ir_O1 "block0:${TAIHU_NL}    jump .*[(]42[)]" -O1 --dump-ir "${TAIHU_ARITHMETIC_C}")
    taihu_cli_test(opt_unknown "expected one of 0, 1" -O2 "${TAIHU_ARITHMETIC_C}")
    taihu_cli_test(verbose "^linking with [a-z-]+${TAIHU_NL}[^\n]*[.]exe[^\n]*verbose.exe.*Build Summary: 4/4 steps succeeded${TAIHU_NL}link verbose.exe success [0-9.]+[mu]?s${TAIHU_NL}[+]- compile [^\n]*returns.c success .*   [+]- parse success .*   [+]- codegen success "
            --verbose "${TAIHU_RETURNS_C}" -o verbose.exe)
    taihu_cli_test(no_linker "E0402" "${TAIHU_RETURNS_C}" -o no_linker.exe)
    set_tests_properties(cli.no_linker PROPERTIES ENVIRONMENT "PATH=")
    taihu_cli_test(run_without_linker "^Build Summary: 4/4 steps succeeded${TAIHU_NL}load program success " run --verbose "${TAIHU_RETURNS_C}")
    set_tests_properties(cli.run_without_linker PROPERTIES ENVIRONMENT "PATH=")
    taihu_cli_test(run_help "Usage: taihu run \\[options\\] <files>\\.\\.\\." run --help)
    taihu_cli_test(run_no_main "the program has no `main` function" run "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/no_main.c")
    set(TAIHU_CALLS_C "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/calls.c")
    taihu_cli_test(run_two_files "^1${TAIHU_NL}$" run "${TAIHU_CALLS_C}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/no_main.c")
    taihu_cli_test(run_not_defined "`helper` is called but not defined" run "${TAIHU_CALLS_C}")
    taihu_cli_test(run_defined_twice "cannot define `first`" run "${TAIHU_RETURNS_C}" "${TAIHU_RETURNS_C}")
    taihu_cli_test(verbose_failure "E0300.*Build Summary: 0/3 steps succeeded. 1 failed${TAIHU_NL}link broken.exe transitive failure${TAIHU_NL}[+]- compile [^\n]*broken.c transitive failure${TAIHU_NL}   [+]- parse failure "
            --verbose "${TAIHU_BROKEN_C}" -o broken.exe)
    taihu_cli_test(compile_only "^Build Summary: 3/3 steps succeeded${TAIHU_NL}compile [^\n]*returns.c success " --verbose -c "${TAIHU_RETURNS_C}" -o compile_only.obj)
    taihu_cli_test(compile_only_output "error: -c with -o takes one file" -c "${TAIHU_RETURNS_C}" "${TAIHU_MACROS_C}" -o two.obj)
    taihu_cli_test(double_dash "cannot open `-missing.c`" -E -- -missing.c)
endif ()