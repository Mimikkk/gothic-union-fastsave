# The folders of the savegames, without the game: cmake -S tests/slots -B build-slots, then build and run it with an empty folder
cmake_minimum_required(VERSION 3.21)
project(slots_test LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
add_executable(slots_test slots_test.cpp)
target_compile_definitions(slots_test PRIVATE _CRT_SECURE_NO_WARNINGS)
