cmake_minimum_required(VERSION 3.16)
project(nadir VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(ENABLE_AVX2 "Enable AVX2 neural acceleration (_mm256_maddubs_epi16)" ON)
option(ENABLE_FATHOM_VERIFY "Build optional Fathom verification tools" OFF)
option(ENABLE_TRAINING_TOOLS "Build optional C++ training & packing tools (requires OpenMP)" OFF)

find_package(Threads REQUIRED)

file(GLOB DECODER_3P_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/decoders/3p/*/*.cpp")
file(GLOB DECODER_4P_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/decoders/4p/*/*.cpp")
file(GLOB DECODER_5P_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/decoders/5p/*/*.cpp")

add_library(nadir_core STATIC
    src/core/tables.cpp
    src/core/registry.cpp
    src/core/repair_codec.cpp
    src/nn/nndec_decoder.cpp
    src/nn/r50_overlay.cpp
)
target_include_directories(nadir_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(nadir_core PUBLIC Threads::Threads)
if(MSVC)
    target_compile_options(nadir_core PRIVATE /O2 /W4)
    if(ENABLE_AVX2)
        target_compile_options(nadir_core PRIVATE /arch:AVX2)
    endif()
else()
    target_compile_options(nadir_core PRIVATE -O3 -Wall -Wextra -Werror=return-type)
    if(ENABLE_AVX2)
        target_compile_options(nadir_core PRIVATE -mavx2 -mbmi2)
    endif()
endif()

add_library(nadir_decoders STATIC
    ${DECODER_3P_SRCS}
    ${DECODER_4P_SRCS}
    ${DECODER_5P_SRCS}
)
target_link_libraries(nadir_decoders PUBLIC nadir_core)
if(MSVC)
    target_compile_options(nadir_decoders PRIVATE /O1 /W3)
else()
    target_compile_options(nadir_decoders PRIVATE -Os -Wall -Wextra -Wno-misleading-indentation -Wno-unused-variable -Wno-unused-function -Wno-unused-parameter -Wno-unused-but-set-variable -Wno-sign-compare -Wno-parentheses -Werror=return-type)
endif()

add_library(nadir STATIC
    src/compat/tablebase.cpp
)
target_link_libraries(nadir PUBLIC nadir_decoders)
if(NOT MSVC)
    target_compile_options(nadir PRIVATE -O3 -Wall -Wextra -Werror=return-type)
endif()

# Separate drop-in Fathom C API library (keeps symbols separate from optional Fathom verifier)
add_library(nadir_fathom STATIC
    src/compat/fathom_compat.cpp
)
target_link_libraries(nadir_fathom PUBLIC nadir)
if(NOT MSVC)
    target_compile_options(nadir_fathom PRIVATE -O3 -Wall -Wextra -Werror=return-type)
endif()

add_executable(nadir_cli cli/nadir_cli.cpp)
target_link_libraries(nadir_cli PRIVATE nadir)

add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE nadir_fathom)

if(ENABLE_FATHOM_VERIFY OR ENABLE_TRAINING_TOOLS)
    add_library(fathom_oracle STATIC
        verify/third_party/fathom/tbprobe.c
        verify/oracle_fathom.cpp
    )
    target_include_directories(fathom_oracle PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/verify/third_party/fathom"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
    if(NOT MSVC)
        target_compile_options(fathom_oracle PRIVATE -O2 -Wno-unused-parameter)
    endif()
endif()

if(ENABLE_FATHOM_VERIFY)
    add_executable(verify_all verify/verify_all.cpp)
    target_link_libraries(verify_all PRIVATE nadir fathom_oracle)

    add_executable(bench_vs_fathom verify/bench_vs_fathom.cpp)
    target_link_libraries(bench_vs_fathom PRIVATE nadir fathom_oracle)
endif()

if(ENABLE_TRAINING_TOOLS)
    find_package(OpenMP REQUIRED)
    add_executable(enumerate_corpus training/enumerate_corpus.cpp)
    target_link_libraries(enumerate_corpus PRIVATE nadir_core fathom_oracle)

    add_executable(dump_features training/dump_features.cpp)
    target_link_libraries(dump_features PRIVATE nadir fathom_oracle)

    add_executable(pack_nndec training/pack_nndec.cpp)
    target_link_libraries(pack_nndec PRIVATE nadir fathom_oracle OpenMP::OpenMP_CXX)

    add_executable(pack_r50_overlay training/pack_r50_overlay.cpp)
    target_link_libraries(pack_r50_overlay PRIVATE nadir fathom_oracle OpenMP::OpenMP_CXX)

    add_executable(build_r50_tier2 training/build_r50_tier2.cpp)
    target_link_libraries(build_r50_tier2 PRIVATE nadir fathom_oracle)
endif()
