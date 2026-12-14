cmake_minimum_required(VERSION 3.20)

project(windows-speech-synthesis
    VERSION 0.1.0
    LANGUAGES CXX
    DESCRIPTION "Native Windows SAPI speech synthesis component"
)

if(NOT WIN32)
    message(FATAL_ERROR "windows-speech-synthesis requires Windows.")
endif()

include(CTest)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(WINDOWS_SPEECH_BUILD_EXAMPLES "Build speech synthesis examples" OFF)
option(WINDOWS_SPEECH_BUILD_TESTS "Build speech synthesis tests" OFF)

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
target_link_libraries(windows_speech_synthesis PUBLIC ole32 sapi)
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
endif()

if(WINDOWS_SPEECH_BUILD_TESTS AND BUILD_TESTING)
    add_executable(windows_speech_synthesis_tests tests/speech_synthesizer_test.cpp)
    target_link_libraries(windows_speech_synthesis_tests
        PRIVATE windows_speech_synthesis::windows_speech_synthesis
    )
    windows_speech_enable_warnings(windows_speech_synthesis_tests)
    add_test(NAME WindowsSpeechSynthesisTests COMMAND windows_speech_synthesis_tests)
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
