cmake_minimum_required(VERSION 3.20)

project(windows-speech-synthesis
    VERSION 0.1.0
    LANGUAGES CXX
    DESCRIPTION "Windows speech synthesis library"
)

if(NOT WIN32)
    message(FATAL_ERROR "windows-speech-synthesis requires Windows.")
endif()

include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(WINDOWS_SPEECH_BUILD_EXAMPLES "Build speech synthesis examples" ON)
option(WINDOWS_SPEECH_BUILD_TESTS "Build speech synthesis tests" ON)
option(WINDOWS_SPEECH_BUILD_MANUAL_TESTS "Build interactive manual tests" OFF)

set(WINDOWS_SPEECH_ARCHITECTURE "" CACHE STRING "Target architecture")
set_property(CACHE WINDOWS_SPEECH_ARCHITECTURE PROPERTY STRINGS x86 x64 arm64)

if(NOT WINDOWS_SPEECH_ARCHITECTURE)
    if(CMAKE_VS_PLATFORM_NAME)
        set(_windows_speech_architecture "${CMAKE_VS_PLATFORM_NAME}")
    else()
        set(_windows_speech_architecture "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
else()
    set(_windows_speech_architecture "${WINDOWS_SPEECH_ARCHITECTURE}")
endif()

string(TOLOWER "${_windows_speech_architecture}" _windows_speech_architecture)
if(_windows_speech_architecture STREQUAL "win32" OR
   _windows_speech_architecture MATCHES "^(x86|i[3-6]86)$")
    set(WINDOWS_SPEECH_ARCHITECTURE "x86")
elseif(_windows_speech_architecture MATCHES "^(x64|amd64|x86_64)$")
    set(WINDOWS_SPEECH_ARCHITECTURE "x64")
elseif(_windows_speech_architecture MATCHES "^(arm64|aarch64)$")
    set(WINDOWS_SPEECH_ARCHITECTURE "arm64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(WINDOWS_SPEECH_ARCHITECTURE "x64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(WINDOWS_SPEECH_ARCHITECTURE "x86")
else()
    message(FATAL_ERROR
        "Unable to determine target architecture. Set WINDOWS_SPEECH_ARCHITECTURE to x86, x64, or arm64.")
endif()

if(CMAKE_VS_PLATFORM_NAME)
    string(TOLOWER "${CMAKE_VS_PLATFORM_NAME}" _windows_speech_vs_platform)
    if(_windows_speech_vs_platform STREQUAL "win32")
        set(_windows_speech_vs_platform "x86")
    elseif(_windows_speech_vs_platform STREQUAL "amd64")
        set(_windows_speech_vs_platform "x64")
    endif()
    if(NOT _windows_speech_vs_platform STREQUAL WINDOWS_SPEECH_ARCHITECTURE)
        message(FATAL_ERROR
            "WINDOWS_SPEECH_ARCHITECTURE (${WINDOWS_SPEECH_ARCHITECTURE}) does not match the Visual Studio platform (${CMAKE_VS_PLATFORM_NAME}).")
    endif()
endif()

add_library(windows_speech_synthesis STATIC
    src/speech_synthesizer.cpp
)
add_library(windows_speech_synthesis::windows_speech_synthesis
    ALIAS windows_speech_synthesis
)

target_compile_features(windows_speech_synthesis PUBLIC cxx_std_20)
target_include_directories(windows_speech_synthesis
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_definitions(windows_speech_synthesis
    PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
)
target_link_libraries(windows_speech_synthesis PUBLIC ole32 sapi windowsapp)
set_target_properties(windows_speech_synthesis PROPERTIES
    CXX_EXTENSIONS OFF
    EXPORT_NAME windows_speech_synthesis
)

function(windows_speech_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /permissive- /Zc:__cplusplus /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
endfunction()

windows_speech_enable_warnings(windows_speech_synthesis)

if(WINDOWS_SPEECH_BUILD_EXAMPLES)
    add_executable(windows_speech_speak_example examples/speak.cpp)
    target_link_libraries(windows_speech_speak_example
        PRIVATE windows_speech_synthesis::windows_speech_synthesis
    )
    windows_speech_enable_warnings(windows_speech_speak_example)

    add_executable(windows_speech_synthesize_waves examples/synthesize_waves.cpp)
    target_link_libraries(windows_speech_synthesize_waves
        PRIVATE windows_speech_synthesis::windows_speech_synthesis
    )
    windows_speech_enable_warnings(windows_speech_synthesize_waves)
endif()

if(WINDOWS_SPEECH_BUILD_TESTS AND BUILD_TESTING)
    add_subdirectory(tests)
endif()

install(TARGETS windows_speech_synthesis
    EXPORT windows_speech_synthesis-targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(FILES LICENSE README.md CHANGELOG.md
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/windows-speech-synthesis"
)

set(package_directory "${CMAKE_INSTALL_LIBDIR}/cmake/windows_speech_synthesis")
install(EXPORT windows_speech_synthesis-targets
    FILE windows_speech_synthesis-targets.cmake
    NAMESPACE windows_speech_synthesis::
    DESTINATION "${package_directory}"
)

configure_package_config_file(
    cmake/windows_speech_synthesis-config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/windows_speech_synthesis-config.cmake"
    INSTALL_DESTINATION "${package_directory}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/windows_speech_synthesis-config-version.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/windows_speech_synthesis-config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/windows_speech_synthesis-config-version.cmake"
    DESTINATION "${package_directory}"
)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME "windows-speech-synthesis")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME
    "windows-speech-synthesis-${PROJECT_VERSION}-${WINDOWS_SPEECH_ARCHITECTURE}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
set(CPACK_ARCHIVE_COMPONENT_INSTALL OFF)
include(CPack)
