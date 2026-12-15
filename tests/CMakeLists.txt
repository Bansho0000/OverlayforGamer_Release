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
