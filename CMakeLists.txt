cmake_minimum_required(VERSION 3.9...4.2) # 3.9 is the lowest version to support `CheckIPOSupported`

project(
    lia-prime-sieve
    VERSION 1.0.0
    DESCRIPTION "High-Performance Parallel Segmented Prime Sieve"
    LANGUAGES C
)


set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)


find_package(OpenMP REQUIRED)
link_libraries(OpenMP::OpenMP_C)

link_libraries(m)


include(CheckIPOSupported)
check_ipo_supported(
    RESULT ipo_supported
    LANGUAGES C
)

if(ipo_supported)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()


# These options are compatible with GCC/Clang/MinGW
# Those using MSVC on Windows should install MSYS2 and with it one of the above compilers
add_compile_options(
    -O3
    -fomit-frame-pointer
    -funroll-loops
    -march=native
    -Wall
    -Wextra
    -Wpedantic
)


function(new_executable target_name compile_definition)
    add_executable(${target_name}
        src/main.c
        src/sieve.c
    )

    if(compile_definition)
        target_compile_definitions(${target_name}
            PRIVATE
                ${compile_definition}
        )
    endif()

    set_target_properties(${target_name} 
        PROPERTIES
            OUTPUT_NAME lia-prime-sieve-${target_name}
            RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin
    )
endfunction()

new_executable(benchmark IGNORE) # `IGNORE` evaluates to `FALSE` in an `if`
new_executable(print PRINT)
new_executable(count COUNT)
new_executable(print-count PRINT_COUNT)


message(STATUS "--------------------------------------------------")
message(STATUS " Project     : ${PROJECT_NAME} ${PROJECT_VERSION}")
message(STATUS " Generator   : ${CMAKE_GENERATOR}")
message(STATUS " Compiler    : ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}")
message(STATUS " Executables : ${PROJECT_BINARY_DIR}/bin/")
message(STATUS "--------------------------------------------------")