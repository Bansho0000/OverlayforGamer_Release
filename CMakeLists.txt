cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)
option(ENABLE_TESTS "Build unit tests" ON)
# Development-only prototype for the custom layout editor (stage 0).
# Keep OFF for every build that is installed by users or distributed.
option(OFG_CUSTOM_PROTOTYPE "Build the development-only custom layout prototype source" OFF)

# Fetch and build SDL3 statically (gamepad subsystem only, no SDL3.dll dependency)
include(FetchContent)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
set(SDL_AUDIO OFF CACHE BOOL "" FORCE)
set(SDL_VIDEO OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_POWER OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  SDL3
  URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.2.30.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(SDL3)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(
  ofg-logic
  STATIC
    src/logic/display-name-logic.hpp
    src/logic/display-name-logic.cpp
    src/logic/input-history-logic.hpp
    src/logic/input-history-logic.cpp
    src/logic/mouse-motion-logic.hpp
    src/logic/mouse-motion-logic.cpp
    src/logic/gamepad-demand-logic.hpp
    src/logic/gamepad-demand-logic.cpp
    src/logic/japanese-key-logic.hpp
    src/logic/japanese-key-logic.cpp
    src/logic/skin-catalog-logic.hpp
    src/logic/skin-catalog-logic.cpp
    src/logic/stamp-cache.hpp
    src/logic/custom-layout-errors.hpp
    src/logic/custom-layout-errors.cpp
    src/logic/custom-layout-json.hpp
    src/logic/custom-layout-json.cpp
    src/logic/custom-layout-inputs.hpp
    src/logic/custom-layout-inputs.cpp
    src/logic/custom-layout-format.hpp
    src/logic/custom-layout-format.cpp
    src/logic/custom-layout-render.hpp
    src/logic/custom-layout-render.cpp
    src/logic/custom-layout-budget.hpp
    src/logic/custom-layout-budget.cpp
    src/logic/custom-layout-messages.hpp
    src/logic/custom-layout-messages.cpp
    src/logic/custom-layout-edit.hpp
    src/logic/custom-layout-edit.cpp
)
target_compile_features(ofg-logic PUBLIC cxx_std_17)
target_include_directories(ofg-logic PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ofg-logic OBS::libobs SDL3::SDL3-static shell32)

target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_17)

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/input/input-state.hpp
    src/input/input-state.cpp
    src/input/raw-input-thread.hpp
    src/input/raw-input-thread.cpp
    src/input/gamepad-thread.hpp
    src/input/gamepad-thread.cpp
    src/input/input-manager.hpp
    src/input/input-manager.cpp
    src/skin/skin-types.hpp
    src/skin/skin-loader.hpp
    src/skin/skin-loader.cpp
    src/skin/texture-cache.hpp
    src/skin/texture-cache.cpp
    src/skin/loaded-skin.hpp
    src/skin/loaded-skin.cpp
    src/skin/loaded-history-skin.hpp
    src/skin/loaded-history-skin.cpp
    src/skin/gpu-memory.hpp
    src/skin/gpu-memory.cpp
    src/skin/custom-render.hpp
    src/skin/custom-render.cpp
    src/sources/callback-guard.hpp
    src/sources/custom-layout-data.hpp
    src/sources/custom-layout-data.cpp
    src/sources/input-overlay-source.hpp
    src/sources/input-overlay-source.cpp
    src/sources/input-history-source.hpp
    src/sources/input-history-source.cpp
)

target_include_directories(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/deps"
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(OFG_CUSTOM_PROTOTYPE)
  message(WARNING "OFG_CUSTOM_PROTOTYPE is ON: the development-only prototype source is built in. Do not distribute this build.")
  target_sources(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      dev/custom-prototype/custom-prototype-source.hpp
      dev/custom-prototype/custom-prototype-source.cpp
  )
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/dev/custom-prototype")
  target_compile_definitions(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      OFG_CUSTOM_PROTOTYPE=1
      OFG_PROTO_LOCALE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/dev/custom-prototype/locale"
  )
  add_subdirectory(dev/custom-prototype/render-compare)
endif()

if(ENABLE_TESTS)
  include(CTest)
  enable_testing()
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
  endif()
endif()
