cmake_minimum_required(VERSION 4.0)
project(under-rubble-core LANGUAGES CXX)

# There are no C++ modules here, and looking for them slows every build
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(options INTERFACE)
target_compile_features(options INTERFACE cxx_std_23)
target_compile_options(options INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wdouble-promotion
  # So that a new kind of order can't be left out of what obeys them
  -Werror=switch
  # arm64 would otherwise merge a multiply and an add, and round differently from x86 and WebAssembly
  -ffp-contract=off)

add_library(core STATIC src/generate.cpp src/goals.cpp src/items.cpp src/light.cpp src/mines.cpp src/needs.cpp src/paths.cpp src/roles.cpp src/save.cpp src/sim.cpp src/tunnel.cpp src/world.cpp)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC options)
target_compile_options(core PRIVATE -fno-exceptions -fno-rtti)

if(EMSCRIPTEN)
  # A plain .wasm with no JavaScript beside it, which src/core.ts loads
  add_executable(core-wasm wasm/exports.cpp)
  set_target_properties(core-wasm PROPERTIES OUTPUT_NAME core SUFFIX .wasm)
  target_link_libraries(core-wasm PRIVATE core)
  target_compile_options(core-wasm PRIVATE -fno-exceptions -fno-rtti)
  target_link_options(core-wasm PRIVATE --no-entry -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH -sFILESYSTEM=0)

  # The lab as well, for Node, to time what the game will get. Only built when asked for.
  add_executable(lab EXCLUDE_FROM_ALL lab/main.cpp)
  target_link_libraries(lab PRIVATE core)
  # Not .js, which package.json has Node read as a module
  set_target_properties(lab PROPERTIES SUFFIX .cjs)
  target_link_options(lab PRIVATE -sALLOW_MEMORY_GROWTH -sENVIRONMENT=node -sEXIT_RUNTIME)
  return()
endif()

add_executable(lab lab/main.cpp)
target_link_libraries(lab PRIVATE core)

include(CTest)
if(BUILD_TESTING)
  include(FetchContent)
  FetchContent_Declare(doctest
    URL https://github.com/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz
    URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
    SYSTEM EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(doctest)

  add_executable(core-tests test/main.cpp test/items.test.cpp test/light.test.cpp test/needs.test.cpp test/report.test.cpp test/roles.test.cpp test/save.test.cpp test/sim.test.cpp test/world.test.cpp)
  target_include_directories(core-tests PRIVATE lab)
  target_link_libraries(core-tests PRIVATE core doctest::doctest)
  target_compile_definitions(core-tests PRIVATE REPLAYS="${CMAKE_CURRENT_SOURCE_DIR}/test/replays.txt")
  add_test(NAME core-tests COMMAND core-tests)
endif()
