if(WINDOWS_SPEECH_BUILD_TESTS AND BUILD_TESTING)
    add_subdirectory(unit)
endif()

if(WINDOWS_SPEECH_BUILD_MANUAL_TESTS)
    add_subdirectory(manual)
endif()
