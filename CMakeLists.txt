cmake_minimum_required(VERSION 3.20)
project(numkit_os VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(NUMKIT_BUILD_TESTS "Build GoogleTest suite" ON)
option(NUMKIT_OS_BUILD_TESTS "Build numkit_os C++ unit tests" ON)

include(FetchContent)

foreach(_keel_pair
    "KEEL:keel"
    "KEEL_CRYPTO:crypto"
    "KEEL_REGEX:regex"
    "KEEL_HWINFO:hwinfo"
)
    string(REPLACE ":" ";" _keel_parts "${_keel_pair}")
    list(GET _keel_parts 0 _keel_var)
    list(GET _keel_parts 1 _keel_dir)
    if(NOT DEFINED FETCHCONTENT_SOURCE_DIR_${_keel_var})
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../../keelcpp/${_keel_dir}/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_${_keel_var}
                "${CMAKE_CURRENT_SOURCE_DIR}/../../../../keelcpp/${_keel_dir}" CACHE PATH "")
        elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../../keelcpp/${_keel_dir}/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_${_keel_var}
                "${CMAKE_CURRENT_SOURCE_DIR}/../../../keelcpp/${_keel_dir}" CACHE PATH "")
        elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../keelcpp/${_keel_dir}/CMakeLists.txt")
            set(FETCHCONTENT_SOURCE_DIR_${_keel_var}
                "${CMAKE_CURRENT_SOURCE_DIR}/../../keelcpp/${_keel_dir}" CACHE PATH "")
        endif()
    endif()
endforeach()

if(NOT TARGET numkit_value)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../value/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../value" _deps/numkit_value)
    else()
        FetchContent_Declare(numkit_value GIT_REPOSITORY https://github.com/numkit/value.git GIT_TAG main)
        FetchContent_MakeAvailable(numkit_value)
    endif()
endif()

if(NOT TARGET numkit_sys)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../sys/CMakeLists.txt")
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../sys" _deps/numkit_sys)
    else()
        FetchContent_Declare(numkit_sys GIT_REPOSITORY https://github.com/numkit/sys.git GIT_TAG main)
        FetchContent_MakeAvailable(numkit_sys)
    endif()
endif()

set(KEEL_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(KEEL_CRYPTO_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(KEEL_REGEX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(KEEL_HWINFO_BUILD_TESTS OFF CACHE BOOL "" FORCE)

if(NOT TARGET keel::keel)
    if(DEFINED FETCHCONTENT_SOURCE_DIR_KEEL AND EXISTS "${FETCHCONTENT_SOURCE_DIR_KEEL}/CMakeLists.txt")
        add_subdirectory("${FETCHCONTENT_SOURCE_DIR_KEEL}" _deps/keel EXCLUDE_FROM_ALL)
    else()
        find_package(keel QUIET CONFIG)
    endif()
endif()
if(NOT TARGET keel::keel)
    FetchContent_Declare(keel GIT_REPOSITORY https://github.com/keelcpp/keel.git GIT_TAG main)
    FetchContent_MakeAvailable(keel)
endif()

if(NOT TARGET keel::crypto)
    if(DEFINED FETCHCONTENT_SOURCE_DIR_KEEL_CRYPTO AND EXISTS "${FETCHCONTENT_SOURCE_DIR_KEEL_CRYPTO}/CMakeLists.txt")
        add_subdirectory("${FETCHCONTENT_SOURCE_DIR_KEEL_CRYPTO}" _deps/keel_crypto EXCLUDE_FROM_ALL)
    else()
        find_package(keel_crypto QUIET CONFIG)
        if(TARGET keel::keel_crypto AND NOT TARGET keel::crypto)
            add_library(keel::crypto ALIAS keel::keel_crypto)
        endif()
    endif()
endif()
if(NOT TARGET keel::crypto)
    FetchContent_Declare(keel_crypto GIT_REPOSITORY https://github.com/keelcpp/crypto.git GIT_TAG main)
    FetchContent_MakeAvailable(keel_crypto)
endif()

if(NOT TARGET keel::regex)
    if(DEFINED FETCHCONTENT_SOURCE_DIR_KEEL_REGEX AND EXISTS "${FETCHCONTENT_SOURCE_DIR_KEEL_REGEX}/CMakeLists.txt")
        add_subdirectory("${FETCHCONTENT_SOURCE_DIR_KEEL_REGEX}" _deps/keel_regex EXCLUDE_FROM_ALL)
    else()
        find_package(keel_regex QUIET CONFIG)
        if(TARGET keel::keel_regex AND NOT TARGET keel::regex)
            add_library(keel::regex ALIAS keel::keel_regex)
        endif()
    endif()
endif()
if(NOT TARGET keel::regex)
    FetchContent_Declare(keel_regex GIT_REPOSITORY https://github.com/keelcpp/regex.git GIT_TAG main)
    FetchContent_MakeAvailable(keel_regex)
endif()

if(NOT TARGET keel::hwinfo)
    if(DEFINED FETCHCONTENT_SOURCE_DIR_KEEL_HWINFO AND EXISTS "${FETCHCONTENT_SOURCE_DIR_KEEL_HWINFO}/CMakeLists.txt")
        add_subdirectory("${FETCHCONTENT_SOURCE_DIR_KEEL_HWINFO}" _deps/keel_hwinfo EXCLUDE_FROM_ALL)
    else()
        find_package(keel_hwinfo QUIET CONFIG)
        if(TARGET keel::keel_hwinfo AND NOT TARGET keel::hwinfo)
            add_library(keel::hwinfo ALIAS keel::keel_hwinfo)
        endif()
    endif()
endif()
if(NOT TARGET keel::hwinfo)
    FetchContent_Declare(keel_hwinfo GIT_REPOSITORY https://github.com/keelcpp/hwinfo.git GIT_TAG main)
    FetchContent_MakeAvailable(keel_hwinfo)
endif()

add_library(numkit_os STATIC
    src/native_provider.cpp
    src/table_format.cpp
    src/paths.cpp
    src/fs_nav.cpp
    src/fs_ops.cpp
    src/fs_space.cpp
    src/text_search_hash.cpp
    src/sys_proc.cpp
    src/hw_net.cpp
    src/module.cpp
)
add_library(numkit::os ALIAS numkit_os)

target_compile_definitions(numkit_os PUBLIC NUMKIT_OS_STATIC=1)

target_include_directories(numkit_os
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(numkit_os
    PUBLIC
        numkit_value
        numkit_sys
    PRIVATE
        keel::keel
        keel::crypto
        keel::regex
        keel::hwinfo
)

if(MSVC)
    target_compile_options(numkit_os PRIVATE /W4 /MP /bigobj)
else()
    target_compile_options(numkit_os PRIVATE -Wall -Wextra -fPIC)
endif()

if(COMMAND keel_enforce_guidelines)
    set(_NK_OS_GUIDELINE_DEFS "")
    if(MSVC)
        set(_NK_OS_GUIDELINE_DEFS COMPILE_DEFINITIONS "__EXCEPTIONS=1")
    endif()
    keel_enforce_guidelines(numkit_os
        SCOPE ALL
        BAN_RAW_INTS ALL
        ALLOW_STDEXCEPT OFF
        ALLOW_STDEXCEPT_IN_HEADERS OFF
        HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include"
        SCAN_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/src"
        ALLOWED_ANGLE_PREFIXES "numkit/" "keel/"
        STANDALONE_HEADERS ${NUMKIT_OS_BUILD_TESTS}
        ${_NK_OS_GUIDELINE_DEFS}
        WARNINGS OFF
    )
endif()

if(NUMKIT_OS_BUILD_TESTS AND NUMKIT_BUILD_TESTS)
    enable_testing()
    if(NOT TARGET GTest::gtest_main)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.14.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(numkit_os_test tests/cpp_api_test.cpp)
    target_link_libraries(numkit_os_test PRIVATE numkit_os GTest::gtest_main)
    if(MSVC)
        target_compile_options(numkit_os_test PRIVATE /W4 /MP /bigobj)
    endif()
    add_test(NAME numkit_os_test COMMAND numkit_os_test)
endif()
