cmake_minimum_required(VERSION 3.20)
project(adi_cog VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ADI_COG_ENABLE_SANITIZERS "Enable ASan and UBSan for host verification" OFF)
option(COGNITIVE_SDK_ENABLE_CUDA "Enable optional CUDA C++ kernels" OFF)
option(COGNITIVE_SDK_BUILD_SIM_FIXTURES "Build synthetic sim_env fixtures" ON)
option(COGNITIVE_SDK_BUILD_TESTS "Build unit tests" ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(adi_cog_core STATIC
    src/sha256.cpp
    src/json.cpp
    src/operators.cpp
    src/ptah.cpp
    src/sim_env.cpp
    src/math_faculties.cpp
)
add_library(CognitiveSDK::core ALIAS adi_cog_core)
set_target_properties(adi_cog_core PROPERTIES EXPORT_NAME core)

target_include_directories(adi_cog_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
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

add_executable(ptah-verify src/ptah_cli.cpp)
target_link_libraries(ptah-verify PRIVATE adi_cog_core)
target_compile_options(ptah-verify PRIVATE -Wall -Wextra -Werror -Wpedantic)

add_executable(adi-cog-checkpoint src/checkpoint_cli.cpp)
target_link_libraries(adi-cog-checkpoint PRIVATE CognitiveSDK::core)
target_compile_options(adi-cog-checkpoint PRIVATE -Wall -Wextra -Werror -Wpedantic)

if(COGNITIVE_SDK_BUILD_TESTS)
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

    add_executable(test_receipt_delta tests/test_receipt_delta.cpp)
    target_link_libraries(test_receipt_delta PRIVATE adi_cog_core)
    target_compile_options(test_receipt_delta PRIVATE -Wall -Wextra -Werror -Wpedantic)
    add_test(NAME ptah_receipt_delta COMMAND test_receipt_delta)

    add_executable(test_ptah tests/test_ptah.cpp)
    target_link_libraries(test_ptah PRIVATE adi_cog_core)
    target_compile_options(test_ptah PRIVATE -Wall -Wextra -Werror -Wpedantic)
    add_test(NAME ptah_typed_evidence COMMAND test_ptah)
    add_test(NAME cognitive_checkpoint_export COMMAND ${CMAKE_COMMAND} -Dbinary=$<TARGET_FILE:adi-cog-checkpoint> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/checkpoint.cmake)

    add_test(NAME adi_cog_unit_and_adversarial COMMAND test_adi_cog)
    add_test(NAME adi_cog_cli_self_test COMMAND adi-cog self-test)
endif()

if(ADI_COG_ENABLE_SANITIZERS)
    set(_adi_cog_san_targets adi_cog_core adi-cog ptah-verify adi-cog-checkpoint)
    if(TARGET test_adi_cog)
        list(APPEND _adi_cog_san_targets test_adi_cog test_ptah test_receipt_delta)
    endif()
    foreach(tgt IN LISTS _adi_cog_san_targets)
        target_compile_options(${tgt} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
        target_link_options(${tgt} PRIVATE -fsanitize=address,undefined)
    endforeach()
endif()

install(TARGETS adi_cog_core adi-cog ptah-verify adi-cog-checkpoint
    EXPORT CognitiveSDKTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT CognitiveSDKTargets
    FILE CognitiveSDKTargets.cmake
    NAMESPACE CognitiveSDK::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CognitiveSDK
)

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CognitiveSDKConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/CognitiveSDKConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CognitiveSDK
)

write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/CognitiveSDKConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/CognitiveSDKConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/CognitiveSDKConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CognitiveSDK
)
