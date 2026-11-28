# SimTest: the game's plain C++ (Source/DeadIron/Sim and the plain parts of Net), built and tested
# without Unreal. Each area has its own folder with its own CMakeLists.txt, picked up here by itself,
# so threads working on different areas never edit the same file:
#
#   SimTest/Harness   the shared check helpers (simtest.h) and a smoke test
#   SimTest/Net       UPnP messages and parsing (Source/DeadIron/Net/Upnp.h)
#   SimTest/Vehicle   the truck sim (Source/DeadIron/Sim/Vehicle)          [truck thread]
#   SimTest/Ground    the dig map and ruts (Source/DeadIron/Sim/Ground)    [ground thread]
#
# Build and run (from the repository root):
#   cmake -S SimTest -B build/simtest
#   cmake --build build/simtest --config Release
#   ctest --test-dir build/simtest -C Release --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(dead_iron_sim_test CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
enable_testing()

# Paths every area uses.
set(DI_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../Source/DeadIron)
set(DI_SIM ${DI_SOURCE}/Sim)
set(DI_HARNESS ${CMAKE_CURRENT_SOURCE_DIR}/Harness)
set(DI_REPO ${CMAKE_CURRENT_SOURCE_DIR}/..)

# di_sim_test(name source...): an executable with the shared warnings and include paths, registered
# with ctest and run from the repository root (so tests can read Data/ and SimTest/data/).
function(di_sim_test NAME)
  add_executable(${NAME} ${ARGN})
  target_include_directories(${NAME} PRIVATE ${DI_HARNESS} ${DI_SIM} ${DI_SOURCE})
  if(MSVC)
    target_compile_options(${NAME} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${NAME} PRIVATE -Wall -Wextra -Wshadow)
  endif()
  add_test(NAME ${NAME} COMMAND ${NAME} WORKING_DIRECTORY ${DI_REPO})
endfunction()

file(GLOB DI_AREAS LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/*)
list(SORT DI_AREAS)
foreach(AREA ${DI_AREAS})
  if(IS_DIRECTORY ${AREA} AND EXISTS ${AREA}/CMakeLists.txt)
    add_subdirectory(${AREA})
  endif()
endforeach()
