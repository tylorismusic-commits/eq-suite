cmake_minimum_required(VERSION 3.16)
# Read the version from src/version.hpp so the CLAP descriptor, LV2 metadata
# and generated bundles always agree.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp" _suite_version_line
     REGEX "kVersion[ \t]*=[ \t]*\"")
string(REGEX MATCH "([0-9]+)\\.([0-9]+)\\.([0-9]+)" _suite_version
       "${_suite_version_line}")
if(NOT _suite_version)
  message(FATAL_ERROR "could not read the version from src/version.hpp")
endif()
project(eq_suite VERSION ${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}
        LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(GNUInstallDirs)

# Shared header-only DSP (ADAA, oversampling, biquad, smoother).
set(HEARTH_DSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/hearth-dsp"
    CACHE PATH "Path to the hearth-dsp checkout")
if(NOT EXISTS "${HEARTH_DSP_DIR}/include/hdsp/hdsp.hpp")
  message(FATAL_ERROR "hearth-dsp not found at ${HEARTH_DSP_DIR}")
endif()
include_directories("${HEARTH_DSP_DIR}/include")

enable_testing()

set(CLAP_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/clap"
    CACHE PATH "Directory where CLAP bundles are installed")
set(LV2_DIR "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/lv2"
    CACHE PATH "Directory where the LV2 bundle is installed")
set(CLAP_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap/include"
    CACHE PATH "Directory containing the CLAP headers")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)

function(suite_hide_symbols target)
  set_target_properties(${target} PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
endfunction()

if(NOT APPLE)
  pkg_check_modules(LV2 REQUIRED IMPORTED_TARGET lv2)
endif()
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
option(SUITE_NO_X11 "Skip X11 editor targets (portable subset)" OFF)
if(APPLE OR SUITE_NO_X11)
  set(SUITE_X11 OFF)
else()
  pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
  set(SUITE_X11 ON)
endif()

set(EQ_UI_SOURCES src/ui/panel.cpp)
set(EQ_RESOURCE_FILES
  "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
  "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt")

# ---------------------------------------------------------------------------
# CLAP plugin
# ---------------------------------------------------------------------------
if(APPLE)
  enable_language(OBJCXX)
  add_library(eq_suite MODULE
    src/clap/eq_suite_clap.cpp
    ${EQ_UI_SOURCES}
    src/ui/cocoa_view.mm)
  target_include_directories(eq_suite PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CLAP_INCLUDE_DIR}"
    ${CAIRO_INCLUDE_DIRS})
  target_compile_definitions(eq_suite PRIVATE SUITE_MACOS_COCOA=1)
  target_compile_options(eq_suite PRIVATE -fobjc-arc)
  target_link_libraries(eq_suite PRIVATE
    PkgConfig::CAIRO PkgConfig::FREETYPE
    "-framework Cocoa" "-framework CoreGraphics" "-framework QuartzCore"
    Threads::Threads ${CMAKE_DL_LIBS})
  target_compile_features(eq_suite PRIVATE cxx_std_20)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(eq_suite PRIVATE -Wall -Wextra -fvisibility=hidden)
  endif()
  set_target_properties(eq_suite PROPERTIES
    PREFIX ""
    OUTPUT_NAME "EqSuite"
    SUFFIX ".dylib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/macos")

  set(EQ_CLAP_BUNDLE "${CMAKE_BINARY_DIR}/clap/EqSuite.clap")
  add_custom_target(eq_suite_bundle ALL
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${EQ_CLAP_BUNDLE}"
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${EQ_CLAP_BUNDLE}/Contents/MacOS"
    COMMAND ${CMAKE_COMMAND} -E copy
            "$<TARGET_FILE:eq_suite>"
            "${EQ_CLAP_BUNDLE}/Contents/MacOS/EqSuite"
    COMMAND ${CMAKE_COMMAND} -E copy
            "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist"
            "${EQ_CLAP_BUNDLE}/Contents/Info.plist"
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${EQ_CLAP_BUNDLE}/Contents/Resources/EqSuite.resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${EQ_RESOURCE_FILES}
            "${EQ_CLAP_BUNDLE}/Contents/Resources/EqSuite.resources/"
    DEPENDS eq_suite ${EQ_RESOURCE_FILES})
  # VST3 and AUv2 projections via clap-wrapper, embedding the CLAP bundle.
  set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES ON)
  add_subdirectory(third_party/clap-wrapper EXCLUDE_FROM_ALL)
  set(EQ_VST3_BUNDLE "${CMAKE_BINARY_DIR}/vst3/EqSuite.vst3")
  set(EQ_AUV2_BUNDLE "${CMAKE_BINARY_DIR}/au/EqSuite.component")
  add_library(eq_suite_vst3 MODULE)
  add_dependencies(eq_suite_vst3 eq_suite_bundle)
  target_add_vst3_wrapper(TARGET eq_suite_vst3
    OUTPUT_NAME "EqSuite"
    BUNDLE_IDENTIFIER "com.tylorismusic.eqsuite"
    BUNDLE_VERSION "${PROJECT_VERSION}"
    ASSET_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vst3"
    MACOS_EMBEDDED_CLAP_LOCATION "${EQ_CLAP_BUNDLE}")
  add_library(eq_suite_auv2 MODULE)
  add_dependencies(eq_suite_auv2 eq_suite_bundle)
  target_add_auv2_wrapper(TARGET eq_suite_auv2
    OUTPUT_NAME "EqSuite"
    BUNDLE_IDENTIFIER "com.tylorismusic.eqsuite"
    BUNDLE_VERSION "${PROJECT_VERSION}"
    MANUFACTURER_NAME "tylorismusic"
    MANUFACTURER_CODE "Tylr"
    SUBTYPE_CODE "EqSu"
    INSTRUMENT_TYPE "aufx"
    MACOS_EMBEDDED_CLAP_LOCATION "${EQ_CLAP_BUNDLE}")
  add_dependencies(eq_suite_auv2-build-helper eq_suite_bundle)
  set_target_properties(eq_suite_auv2 PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/au")
  add_custom_target(eq_suite_auv2_plist ALL
    COMMAND ${CMAKE_COMMAND} -E copy
            "${CMAKE_BINARY_DIR}/eq_suite_auv2-build-helper-output/auv2_Info.plist"
            "$<TARGET_BUNDLE_DIR:eq_suite_auv2>/Contents/Info.plist"
    COMMENT "Installing the generated AUv2 Info.plist"
    DEPENDS eq_suite_auv2)
  find_program(CODESIGN codesign)
  if(CODESIGN)
    add_custom_target(eq_suite_vst3_sign ALL
      COMMAND "${CODESIGN}" --force --deep --sign - "${EQ_VST3_BUNDLE}"
      DEPENDS eq_suite_vst3)
    add_custom_target(eq_suite_auv2_sign ALL
      COMMAND "${CODESIGN}" --force --deep --sign - "${EQ_AUV2_BUNDLE}"
      DEPENDS eq_suite_auv2)
    add_dependencies(eq_suite_auv2_sign eq_suite_auv2_plist)
  endif()
  file(WRITE "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp" "// wrapper build stamp\n")
  add_custom_target(eq_suite_wrapper_stamp ALL
    COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp")
  foreach(_wrapper eq_suite_vst3 eq_suite_auv2)
    target_sources(${_wrapper} PRIVATE "${CMAKE_BINARY_DIR}/wrapper_stamp.cpp")
    add_dependencies(${_wrapper} eq_suite_wrapper_stamp)
  endforeach()
  install(DIRECTORY "${EQ_CLAP_BUNDLE}" DESTINATION "${CLAP_DIR}")
elseif(SUITE_X11)
  add_library(eq_suite MODULE
    src/clap/eq_suite_clap.cpp
    ${EQ_UI_SOURCES})
  target_include_directories(eq_suite PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${CLAP_INCLUDE_DIR}")
  target_link_libraries(eq_suite PRIVATE
    PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11
    Threads::Threads ${CMAKE_DL_LIBS})
  target_compile_features(eq_suite PRIVATE cxx_std_20)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(eq_suite PRIVATE -Wall -Wextra -fvisibility=hidden)
  endif()
  set_target_properties(eq_suite PROPERTIES
    PREFIX ""
    OUTPUT_NAME "EqSuite"
    SUFFIX ".clap"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/clap")
  add_custom_target(eq_suite_bundle ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${CMAKE_BINARY_DIR}/clap/EqSuite.resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${EQ_RESOURCE_FILES}
            "${CMAKE_BINARY_DIR}/clap/EqSuite.resources/"
    DEPENDS eq_suite ${EQ_RESOURCE_FILES})
  install(TARGETS eq_suite LIBRARY DESTINATION "${CLAP_DIR}")
  install(FILES ${EQ_RESOURCE_FILES}
          DESTINATION "${CLAP_DIR}/EqSuite.resources")
endif()

# ---------------------------------------------------------------------------
# LV2 plugin + X11 UI
# ---------------------------------------------------------------------------
pkg_check_modules(LILV QUIET IMPORTED_TARGET lilv-0)
set(LV2_BUNDLE_DIR "${CMAKE_BINARY_DIR}/lv2/eq-suite.lv2")
if(NOT APPLE)
  add_library(eq_suite_lv2 MODULE src/eq_suite_lv2.cpp)
  target_include_directories(eq_suite_lv2 PRIVATE "${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(eq_suite_lv2 PRIVATE PkgConfig::LV2)
  target_compile_features(eq_suite_lv2 PRIVATE cxx_std_20)
  set_target_properties(eq_suite_lv2 PROPERTIES
    PREFIX ""
    OUTPUT_NAME "eq_suite"
    LIBRARY_OUTPUT_DIRECTORY "${LV2_BUNDLE_DIR}")
endif()
if(SUITE_X11)
  add_library(eq_suite_lv2_ui MODULE src/ui/lv2_ui.cpp ${EQ_UI_SOURCES})
  target_include_directories(eq_suite_lv2_ui PRIVATE
    "${CMAKE_SOURCE_DIR}/src" "${CLAP_INCLUDE_DIR}")
  target_link_libraries(eq_suite_lv2_ui PRIVATE
    PkgConfig::CAIRO PkgConfig::FREETYPE PkgConfig::X11
    PkgConfig::LV2 Threads::Threads)
  target_compile_features(eq_suite_lv2_ui PRIVATE cxx_std_20)
  set_target_properties(eq_suite_lv2_ui PROPERTIES
    PREFIX ""
    OUTPUT_NAME "eq_suite_ui"
    LIBRARY_OUTPUT_DIRECTORY "${LV2_BUNDLE_DIR}")
  add_custom_target(eq_suite_lv2_bundle ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LV2_BUNDLE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/lv2/manifest.ttl"
            "${CMAKE_SOURCE_DIR}/lv2/eq_suite.ttl"
            "${CMAKE_SOURCE_DIR}/lv2/presets.ttl"
            "${CMAKE_SOURCE_DIR}/assets/fonts/Jost-ExtraBold.ttf"
            "${CMAKE_SOURCE_DIR}/assets/fonts/OFL.txt"
            "${LV2_BUNDLE_DIR}/"
    DEPENDS eq_suite_lv2 eq_suite_lv2_ui)
  add_custom_target(dist
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dist"
    COMMAND ${CMAKE_COMMAND} -E tar czf
            "${CMAKE_BINARY_DIR}/dist/eq-suite-${PROJECT_VERSION}-linux-x86_64.tar.gz"
            lv2/eq-suite.lv2 clap/EqSuite.clap clap/EqSuite.resources
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    DEPENDS eq_suite_lv2_bundle eq_suite_bundle
    COMMENT "Packing eq-suite-${PROJECT_VERSION}")
endif()
if(NOT APPLE)
  install(TARGETS eq_suite_lv2 LIBRARY DESTINATION "${LV2_DIR}/eq-suite.lv2")
endif()
if(SUITE_X11)
  install(TARGETS eq_suite_lv2_ui
          LIBRARY DESTINATION "${LV2_DIR}/eq-suite.lv2")
endif()
install(FILES
  lv2/manifest.ttl lv2/eq_suite.ttl lv2/presets.ttl
  assets/fonts/Jost-ExtraBold.ttf assets/fonts/OFL.txt
  DESTINATION "${LV2_DIR}/eq-suite.lv2")

if(TARGET eq_suite)
  suite_hide_symbols(eq_suite)
endif()
if(TARGET eq_suite_lv2)
  suite_hide_symbols(eq_suite_lv2)
endif()
if(TARGET eq_suite_lv2_ui)
  suite_hide_symbols(eq_suite_lv2_ui)
endif()

# ---------------------------------------------------------------------------
# Tests and tools
# ---------------------------------------------------------------------------
add_executable(eq_dsp_test test/test_dsp.cpp)
target_include_directories(eq_dsp_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(eq_dsp_test PRIVATE cxx_std_20)
add_test(NAME eq_dsp COMMAND eq_dsp_test)

add_executable(eq_panel_test test/test_panel.cpp ${EQ_UI_SOURCES})
target_include_directories(eq_panel_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(eq_panel_test PRIVATE PkgConfig::CAIRO PkgConfig::FREETYPE)
target_compile_features(eq_panel_test PRIVATE cxx_std_20)
add_test(NAME eq_panel COMMAND eq_panel_test)

add_executable(eq_geometry_test test/test_geometry.cpp)
target_include_directories(eq_geometry_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(eq_geometry_test PRIVATE PkgConfig::CAIRO)
target_compile_features(eq_geometry_test PRIVATE cxx_std_20)
add_test(NAME eq_geometry COMMAND eq_geometry_test)

add_executable(eq_layout_test test/test_layout.cpp ${EQ_UI_SOURCES})
target_include_directories(eq_layout_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(eq_layout_test PRIVATE PkgConfig::CAIRO PkgConfig::FREETYPE)
target_compile_features(eq_layout_test PRIVATE cxx_std_20)
add_test(NAME eq_layout COMMAND eq_layout_test)

add_executable(eq_presets_test test/test_presets.cpp)
target_include_directories(eq_presets_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(eq_presets_test PRIVATE cxx_std_20)
add_test(NAME eq_presets COMMAND eq_presets_test)

add_executable(eq_tcp_embed_test test/test_tcp_embed.cpp ${EQ_UI_SOURCES})
target_include_directories(eq_tcp_embed_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CLAP_INCLUDE_DIR}")
target_link_libraries(eq_tcp_embed_test PRIVATE
  PkgConfig::CAIRO PkgConfig::FREETYPE -ldl)
target_compile_features(eq_tcp_embed_test PRIVATE cxx_std_20)
add_test(NAME eq_tcp_embed COMMAND eq_tcp_embed_test)

add_executable(eq_ui_preview tools/ui_preview.cpp ${EQ_UI_SOURCES})
target_include_directories(eq_ui_preview PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(eq_ui_preview PRIVATE PkgConfig::CAIRO PkgConfig::FREETYPE)
target_compile_features(eq_ui_preview PRIVATE cxx_std_20)

# Metadata generator: emits lv2/*.ttl from src/params.hpp and presets.hpp.
add_executable(eq_ttl_gen tools/gen_ttl.cpp)
target_include_directories(eq_ttl_gen PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(eq_ttl_gen PRIVATE cxx_std_20)
add_test(NAME eq_ttl COMMAND eq_ttl_gen --check --root "${CMAKE_SOURCE_DIR}")

add_executable(eq_offline_render tools/offline_render.cpp)
target_include_directories(eq_offline_render PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_features(eq_offline_render PRIVATE cxx_std_20)

if(SUITE_X11)
  find_library(XTST_LIBRARY Xtst)
  find_program(XVFB_RUN xvfb-run)
  add_executable(eq_clap_host_test test/clap_host_test.cpp)
  target_include_directories(eq_clap_host_test PRIVATE
    "${CMAKE_SOURCE_DIR}/src" "${CLAP_INCLUDE_DIR}")
  target_link_libraries(eq_clap_host_test PRIVATE PkgConfig::X11 ${CMAKE_DL_LIBS})
  if(XTST_LIBRARY)
    target_link_libraries(eq_clap_host_test PRIVATE ${XTST_LIBRARY})
  endif()
  add_dependencies(eq_clap_host_test eq_suite_bundle)
  if(XVFB_RUN)
    add_test(NAME eq_clap_host
      COMMAND "${XVFB_RUN}" -a -s "-screen 0 1600x1000x24"
        "$<TARGET_FILE:eq_clap_host_test>" "${CMAKE_BINARY_DIR}/clap/EqSuite.clap")
  else()
    add_test(NAME eq_clap_host
      COMMAND eq_clap_host_test "${CMAKE_BINARY_DIR}/clap/EqSuite.clap")
  endif()

  add_executable(eq_lv2_ui_host_test test/lv2_ui_host_test.cpp)
  target_include_directories(eq_lv2_ui_host_test PRIVATE
    "${CMAKE_SOURCE_DIR}/src" ${PKG_CONFIG_LV2_INCLUDE_DIRS})
  target_link_libraries(eq_lv2_ui_host_test PRIVATE
    PkgConfig::X11 ${CMAKE_DL_LIBS})
  target_compile_features(eq_lv2_ui_host_test PRIVATE cxx_std_20)
  add_dependencies(eq_lv2_ui_host_test eq_suite_lv2_bundle)
  if(XVFB_RUN)
    add_test(NAME eq_lv2_ui_host
      COMMAND "${XVFB_RUN}" -a -s "-screen 0 1600x1000x24"
        "$<TARGET_FILE:eq_lv2_ui_host_test>" "${LV2_BUNDLE_DIR}")
  else()
    add_test(NAME eq_lv2_ui_host
      COMMAND eq_lv2_ui_host_test "${LV2_BUNDLE_DIR}")
  endif()
endif()

add_executable(eq_peer_insert_test test/peer_insert_test.cpp)
target_include_directories(eq_peer_insert_test PRIVATE
  "${CMAKE_SOURCE_DIR}/src" "${CLAP_INCLUDE_DIR}")
target_link_libraries(eq_peer_insert_test PRIVATE ${CMAKE_DL_LIBS})
target_compile_features(eq_peer_insert_test PRIVATE cxx_std_20)
add_dependencies(eq_peer_insert_test eq_suite_bundle)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_test(NAME eq_peer_insert
    COMMAND eq_peer_insert_test "${CMAKE_BINARY_DIR}/clap/EqSuite.clap")
endif()

if(SUITE_X11)
  add_executable(eq_lv2_host_test test/lv2_host_test.cpp)
  target_include_directories(eq_lv2_host_test PRIVATE "${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(eq_lv2_host_test PRIVATE ${CMAKE_DL_LIBS})
  target_compile_features(eq_lv2_host_test PRIVATE cxx_std_20)
  add_dependencies(eq_lv2_host_test eq_suite_lv2_bundle)
  add_test(NAME eq_lv2_host
    COMMAND eq_lv2_host_test "${LV2_BUNDLE_DIR}")
endif()
