cmake_minimum_required(VERSION 3.20)

project(windows_speech_synthesis_package_consumer LANGUAGES CXX)

find_package(windows_speech_synthesis CONFIG REQUIRED)

add_executable(windows_speech_synthesis_package_consumer main.cpp)
target_link_libraries(windows_speech_synthesis_package_consumer
    PRIVATE windows_speech_synthesis::windows_speech_synthesis
)

enable_testing()
add_test(
    NAME InstalledWindowsSpeechSynthesisPackage
    COMMAND windows_speech_synthesis_package_consumer
)
