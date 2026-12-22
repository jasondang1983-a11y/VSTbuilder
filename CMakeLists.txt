cmake_minimum_required(VERSION 3.22)

project(AetherAudioSuite VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /W3)
endif()

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.18-security
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

add_subdirectory(plugins/AetherChord)
add_subdirectory(plugins/SunoStemPolish)
add_subdirectory(plugins/AetherGuitar)
