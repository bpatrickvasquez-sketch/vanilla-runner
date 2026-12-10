cmake_minimum_required(VERSION 3.16)

if(POLICY CMP0135)
	cmake_policy(SET CMP0135 NEW)
endif()

project(VanillaRunner LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

set(CMAKE_POLICY_VERSION_MINIMUM 3.10)

FetchContent_Declare(
	SFML
	URL https://github.com/SFML/SFML/archive/refs/tags/2.6.2.tar.gz
)
FetchContent_MakeAvailable(SFML)

add_executable(VanillaRunner VanillaRunner.cpp)
target_link_libraries(VanillaRunner PRIVATE sfml-graphics sfml-audio)