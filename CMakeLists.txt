cmake_minimum_required(VERSION 3.20)
project(adi_cog VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ADI_COG_ENABLE_SANITIZERS "Enable ASan and UBSan for host verification" OFF)

add_library(adi_cog_core STATIC
    src/sha256.cpp
    src/json.cpp
    src/operators.cpp
    src/sim_env.cpp
    src/math_faculties.cpp
)

target_include_directories(adi_cog_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(adi_cog_core
    PRIVATE
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

add_executable(adi-cog
    src/adi_cog_cli.cpp
)

target_link_libraries(adi-cog
    PRIVATE
        adi_cog_core
)

target_compile_options(adi-cog
    PRIVATE
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

enable_testing()

add_executable(test_adi_cog
    tests/test_adi_cog.cpp
)

target_link_libraries(test_adi_cog
    PRIVATE
        adi_cog_core
)

target_compile_options(test_adi_cog
    PRIVATE
        -Wall
        -Wextra
        -Werror
        -Wpedantic
)

if(ADI_COG_ENABLE_SANITIZERS)
    foreach(tgt adi_cog_core adi-cog test_adi_cog)
        target_compile_options(${tgt} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
        target_link_options(${tgt} PRIVATE -fsanitize=address,undefined)
    endforeach()
endif()

add_test(NAME adi_cog_unit_and_adversarial COMMAND test_adi_cog)
add_test(NAME adi_cog_cli_self_test COMMAND adi-cog self-test)
