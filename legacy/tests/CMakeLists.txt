add_executable(test-skins test-skins.cpp)

target_compile_features(test-skins PRIVATE cxx_std_17)
target_link_libraries(test-skins PRIVATE OBS::libobs)
target_include_directories(
  test-skins
  PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/deps"
)

add_test(
  NAME test-skins
  COMMAND test-skins "${CMAKE_SOURCE_DIR}/data/skins"
)

if(WIN32)
  set(_ofg_test_path_mods
    "PATH=path_list_prepend:$<TARGET_FILE_DIR:OBS::libobs>"
  )
  if(EXISTS "${CMAKE_SOURCE_DIR}/.deps/bin/64bit")
    list(APPEND _ofg_test_path_mods
      "PATH=path_list_prepend:${CMAKE_SOURCE_DIR}/.deps/bin/64bit"
    )
  endif()
  file(GLOB _ofg_obs_deps_bins LIST_DIRECTORIES true
    "${CMAKE_SOURCE_DIR}/.deps/obs-deps-*/bin"
  )
  foreach(_bin_dir IN LISTS _ofg_obs_deps_bins)
    if(IS_DIRECTORY "${_bin_dir}")
      list(APPEND _ofg_test_path_mods
        "PATH=path_list_prepend:${_bin_dir}"
      )
    endif()
  endforeach()
  set_tests_properties(
    test-skins
    PROPERTIES
      ENVIRONMENT_MODIFICATION "${_ofg_test_path_mods}"
  )
endif()

add_executable(test-history-logic test-history-logic.cpp)

target_compile_features(test-history-logic PRIVATE cxx_std_17)
target_link_libraries(test-history-logic PRIVATE ofg-logic)

add_test(
  NAME test-history-logic
  COMMAND test-history-logic
)

add_executable(test-mouse-motion-logic test-mouse-motion-logic.cpp)

target_compile_features(test-mouse-motion-logic PRIVATE cxx_std_17)
target_link_libraries(test-mouse-motion-logic PRIVATE ofg-logic)

add_test(
  NAME test-mouse-motion-logic
  COMMAND test-mouse-motion-logic
)

add_executable(test-display-name-logic test-display-name-logic.cpp)

target_compile_features(test-display-name-logic PRIVATE cxx_std_17)
target_link_libraries(test-display-name-logic PRIVATE ofg-logic)

add_test(
  NAME test-display-name-logic
  COMMAND test-display-name-logic
)

# Custom layout format (stage 1 of the custom layout editor). The parser is
# part of ofg-logic; input-state.cpp is compiled here for the check against
# the plugin's input names (resolve_input_ref).
add_executable(
  test-custom-layout-format
  test-custom-layout-format.cpp
  "${CMAKE_SOURCE_DIR}/src/input/input-state.cpp"
)

target_compile_features(test-custom-layout-format PRIVATE cxx_std_17)
target_link_libraries(test-custom-layout-format PRIVATE ofg-logic)
target_include_directories(test-custom-layout-format PRIVATE "${CMAKE_SOURCE_DIR}/src")

add_test(
  NAME test-custom-layout-format
  COMMAND test-custom-layout-format "${CMAKE_SOURCE_DIR}"
)

# Custom layout display in OBS (stage 2): render rules shared with the Web
# editor, memory estimate (N05 / T14) and error messages (format-v1.md 4.4).
add_executable(test-custom-layout-render test-custom-layout-render.cpp)

target_compile_features(test-custom-layout-render PRIVATE cxx_std_17)
target_link_libraries(test-custom-layout-render PRIVATE ofg-logic)

add_test(
  NAME test-custom-layout-render
  COMMAND test-custom-layout-render "${CMAKE_SOURCE_DIR}"
)

# Gamepad watcher requests (N02 / T15).
add_executable(test-gamepad-demand-logic test-gamepad-demand-logic.cpp)

target_compile_features(test-gamepad-demand-logic PRIVATE cxx_std_17)
target_link_libraries(test-gamepad-demand-logic PRIVATE ofg-logic)

add_test(
  NAME test-gamepad-demand-logic
  COMMAND test-gamepad-demand-logic
)

# Edit mode in OBS (stage 4): click selection (front-most), coordinate
# conversion, moves kept inside the canvas, drag state (O02, O03, T07, T13).
add_executable(test-custom-layout-edit test-custom-layout-edit.cpp)

target_compile_features(test-custom-layout-edit PRIVATE cxx_std_17)
target_link_libraries(test-custom-layout-edit PRIVATE ofg-logic)

add_test(
  NAME test-custom-layout-edit
  COMMAND test-custom-layout-edit "${CMAKE_SOURCE_DIR}"
)

# Eisu / Katakana Hiragana keys of a JIS keyboard (stage 4 check No.72).
add_executable(test-japanese-key-logic test-japanese-key-logic.cpp)

target_compile_features(test-japanese-key-logic PRIVATE cxx_std_17)
target_link_libraries(test-japanese-key-logic PRIVATE ofg-logic)

add_test(
  NAME test-japanese-key-logic
  COMMAND test-japanese-key-logic
)

# First skin of a new source (0.6.0 A1) and the remembered skin list
# (stamp cache, 0.6.0 A3).
add_executable(test-skin-catalog-logic test-skin-catalog-logic.cpp)

target_compile_features(test-skin-catalog-logic PRIVATE cxx_std_17)
target_link_libraries(test-skin-catalog-logic PRIVATE ofg-logic)

add_test(
  NAME test-skin-catalog-logic
  COMMAND test-skin-catalog-logic
)
