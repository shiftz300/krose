include("${CMAKE_SOURCE_DIR}/cmake/NativeEditorResources.cmake")
find_package(Threads REQUIRED)
set(_bank_dir "${SEGRAND_GENERATED}/product-banks")
set(_product_banks "${_bank_dir}/Factory.samples" "${_bank_dir}/EXPCM001.pcm")
option(KROSE_COMPILE_ONLY_ASSETS "Use incomplete banks for installer structure checks" OFF)
if(KROSE_COMPILE_ONLY_ASSETS)
  if(BUILD_TESTING)
    message(FATAL_ERROR "Compile-only banks cannot run audio tests")
  endif()
  set(_split_args --compile-only)
endif()
if(APPLE AND BUILD_TESTING)
  set(_test_expansions "${SEGRAND_GENERATED}/vst3-test-expansions")
  set(_test_pcm "${_test_expansions}/EXPCM002.pcm" "${_test_expansions}/EXPCM004.pcm")
  set(_split_args --test-expansions "${_test_expansions}")
endif()
add_custom_command(OUTPUT ${_product_banks} ${_test_pcm}
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/resources/split_factory_bank.py"
    "${KROSE_FACTORY_ASSET_DIR}/Factory.samples" "${_bank_dir}" ${_split_args}
  DEPENDS "${KROSE_FACTORY_ASSET_DIR}/Factory.samples"
    "${CMAKE_SOURCE_DIR}/tools/resources/split_factory_bank.py"
  VERBATIM)
add_custom_target(krose-product-banks DEPENDS ${_product_banks} ${_test_pcm})
# One removable sidecar serves both native targets and all packaging formats.
set(_oasys_dir "${CMAKE_BINARY_DIR}/out")
if(CMAKE_GENERATOR STREQUAL "Xcode")
  string(APPEND _oasys_dir "/$<CONFIG>")
endif()
set(_default_oasys "${_oasys_dir}/EXPCM001.pcm")
add_custom_command(OUTPUT "${_default_oasys}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_oasys_dir}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_bank_dir}/EXPCM001.pcm" "${_default_oasys}"
  DEPENDS "${_bank_dir}/EXPCM001.pcm"
  VERBATIM)
add_custom_target(krose-default-oasys DEPENDS "${_default_oasys}")
add_dependencies(krose-default-oasys krose-product-banks)
set(_zlib "${IPLUG2_DIR}/WDL/zlib")
add_library(krose-expansion-loader STATIC storage/ExpansionLoader.cpp
  "${_zlib}/inflate.c" "${_zlib}/inffast.c" "${_zlib}/inftrees.c"
  "${_zlib}/adler32.c" "${_zlib}/crc32.c" "${_zlib}/zutil.c")
set_target_properties(krose-expansion-loader PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(krose-expansion-loader PRIVATE "${_zlib}")
target_compile_definitions(krose-expansion-loader PRIVATE Z_PREFIX)
target_link_libraries(krose-expansion-loader PUBLIC krose::core)
if(WIN32)
  target_link_libraries(krose-expansion-loader PRIVATE bcrypt)
endif()
if(BUILD_TESTING)
  krose_test(expansion-loader "${CMAKE_SOURCE_DIR}/tests/plugin/test_expansion_loader.cpp"
    "${_bank_dir}" "${KROSE_FACTORY_ASSET_DIR}/Factory.samples" "${SEGRAND_ASSET_DIR}/SEGrand.samples")
  add_dependencies(test-expansion-loader krose-product-banks)
  target_include_directories(test-expansion-loader PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(test-expansion-loader PRIVATE krose-expansion-loader)
  krose_test(pcg-loader "${CMAKE_SOURCE_DIR}/tests/plugin/test_pcg_loader.cpp"
    "${KROSE_FACTORY_ASSET_DIR}/Factory.samples" "${SEGRAND_ASSET_DIR}/SEGrand.samples")
  target_include_directories(test-pcg-loader PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(test-pcg-loader PRIVATE krose-expansion-loader)
  krose_test(controller-profile "${CMAKE_SOURCE_DIR}/tests/plugin/test_controller_profile.cpp" "${CMAKE_SOURCE_DIR}/controllers")
  target_include_directories(test-controller-profile PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${IPLUG2_DIR}/Dependencies/Extras/nlohmann")
  set(_sdk "${IPLUG2_DIR}/Dependencies/IPlug/VST3_SDK")
  krose_test(sdk-boundaries "${CMAKE_SOURCE_DIR}/tests/plugin/test_sdk_boundaries.cpp")
  target_sources(test-sdk-boundaries PRIVATE
    "${_sdk}/pluginterfaces/base/funknown.cpp" "${_sdk}/pluginterfaces/base/ustring.cpp"
    "${_sdk}/pluginterfaces/base/coreiids.cpp" "${_sdk}/base/source/fstring.cpp" "${_sdk}/base/source/fdebug.cpp"
    "${_sdk}/base/source/baseiids.cpp" "${_sdk}/base/source/fobject.cpp"
    "${_sdk}/base/source/updatehandler.cpp" "${_sdk}/base/source/fbuffer.cpp" "${_sdk}/base/thread/source/flock.cpp")
  target_include_directories(test-sdk-boundaries PRIVATE "${_sdk}")
  target_compile_definitions(test-sdk-boundaries PRIVATE RELEASE=1)
  if(APPLE)
    target_link_libraries(test-sdk-boundaries PRIVATE "-framework CoreFoundation")
    target_compile_options(test-sdk-boundaries PRIVATE -include "${CMAKE_SOURCE_DIR}/tests/plugin/SdkComCompatibility.h")
  elseif(WIN32)
    target_link_libraries(test-sdk-boundaries PRIVATE ole32)
    # This target compiles the SDK alone, without iPlug's CRT compatibility
    # definitions. Keep the SDK's bounded legacy CRT calls available here too.
    target_compile_definitions(test-sdk-boundaries PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
  krose_test(update-check "${CMAKE_SOURCE_DIR}/tests/plugin/test_update_check.cpp")
  target_sources(test-update-check PRIVATE storage/UpdateCheck.cpp)
  target_include_directories(test-update-check PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${IPLUG2_DIR}/Dependencies/Extras/nlohmann")
  target_link_libraries(test-update-check PRIVATE Threads::Threads)
  if(WIN32)
    target_link_libraries(test-update-check PRIVATE winhttp)
  endif()
  krose_test(user-preset "${CMAKE_SOURCE_DIR}/tests/plugin/test_user_preset.cpp")
  target_include_directories(test-user-preset PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${IPLUG2_DIR}/Dependencies/Extras/nlohmann")
  target_link_libraries(test-user-preset PRIVATE krose::core)
  if(WIN32)
    krose_test(native-file-dialog "${CMAKE_SOURCE_DIR}/tests/plugin/test_file_dialog_windows.cpp")
    target_include_directories(test-native-file-dialog PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
      "${IPLUG2_DIR}/Dependencies/Extras/nlohmann")
    target_compile_options(test-native-file-dialog PRIVATE /utf-8)
    target_link_libraries(test-native-file-dialog PRIVATE krose::core comdlg32 user32)
    set_tests_properties(native-file-dialog PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
  endif()
endif()
set(KROSE_LICENSE_RESOURCES
  "${CMAKE_SOURCE_DIR}/LICENSE"
  "${CMAKE_SOURCE_DIR}/NOTICE"
  "${CMAKE_SOURCE_DIR}/docs/LICENSING.md"
  "${CMAKE_SOURCE_DIR}/licenses/THIRD_PARTY.txt"
  "${CMAKE_SOURCE_DIR}/licenses/Roboto-Apache-2.0.txt")
set(_formats VST3 APP)
set(_plugin_targets Krose-vst3 Krose-app)
if(APPLE)
  list(APPEND _formats AU)
  list(APPEND _plugin_targets Krose-au)
endif()
iplug_add_plugin(Krose
  SOURCES
    KrosePlugin.cpp KrosePlugin.h
    Parameters.cpp Parameters.h storage/UpdateCheck.cpp storage/SoundState.cpp standalone/AudioSettings.cpp
    midi/ControllerInput.cpp midi/ControllerProfiles.cpp midi/ArturiaFeedback.cpp
    editor/NativeEditor.cpp editor/native/NativePanel.cpp
    editor/native/PanelBrowser.cpp editor/native/PanelInput.cpp editor/native/PanelControllers.cpp
    editor/native/PanelEffects.cpp editor/native/PanelFxVisual.cpp editor/native/PanelMotion.cpp
    editor/native/PanelFiles.cpp resources/resource.h
  RESOURCES ${KROSE_NATIVE_IMAGES} "${SEGRAND_GENERATED}/SEGrand.samples" "${_bank_dir}/Factory.samples"
    ${KROSE_LICENSE_RESOURCES}
    "${IPLUG2_DIR}/Examples/IPlugEffect/resources/fonts/Roboto-Regular.ttf"
  FORMATS ${_formats}
  LINK krose::core krose-expansion-loader)
# Share the actual build timestamp between the standalone and plugin.
add_custom_target(krose-build-info
  COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/BuildInfo.h"
    "-DVERSION=${PROJECT_VERSION}" -P "${CMAKE_SOURCE_DIR}/cmake/WriteBuildInfo.cmake"
  BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/BuildInfo.h"
  VERBATIM)
include("${CMAKE_SOURCE_DIR}/cmake/ControllerResources.cmake")
krose_controller_resources(${_plugin_targets})
# Apply to SDK translation units as well as the plugin: all channels expose CC input.
target_compile_definitions(Krose-vst3 PRIVATE VST3_NUM_CC_CHANS=16)
target_include_directories(Krose-vst3 BEFORE PRIVATE "${CMAKE_BINARY_DIR}/generated/iplug-vst3")
foreach(target IN LISTS _plugin_targets)
  add_dependencies(${target} krose-build-info segrand-assets krose-factory-assets
    krose-product-banks krose-default-oasys)
  target_link_libraries(${target} PRIVATE Threads::Threads)
  if(WIN32)
    target_link_libraries(${target} PRIVATE winhttp)
  endif()
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${IPLUG2_DIR}/Dependencies/Extras/nlohmann")
  # Keep high-risk diagnostics actionable in both our code and SDK sources.
  target_compile_options(${target} PRIVATE
    "$<$<OR:$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang>,$<COMPILE_LANG_AND_ID:OBJCXX,Clang,AppleClang>>:-Werror=format;-Werror=vla;-Werror=return-type>")
endforeach()
if(APPLE)
  math(EXPR _au_version "(${PROJECT_VERSION_MAJOR} << 16) | (${PROJECT_VERSION_MINOR} << 8) | ${PROJECT_VERSION_PATCH}")
  configure_file(resources/Krose-AU-Info.plist "${CMAKE_CURRENT_BINARY_DIR}/Krose-AU-Info.plist" @ONLY)
  set_target_properties(Krose-au PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Krose-AU-Info.plist")
  foreach(_format vst3 app au)
    if(_format STREQUAL "vst3")
      set(_plist "Krose-VST3-Info.plist")
    elseif(_format STREQUAL "au")
      set(_plist "Krose-AU-Info.plist")
    else()
      set(_plist "Krose-macOS-Info.plist")
    endif()
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/${_plist}" _plist_text)
    string(REGEX MATCH "<key>CFBundleIdentifier</key>[ \t\r\n]*<string>([^<]+)</string>" _bundle_id "${_plist_text}")
    if(NOT _bundle_id)
      message(FATAL_ERROR "Missing CFBundleIdentifier in ${_plist}")
    endif()
    set_target_properties(Krose-${_format} PROPERTIES XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${CMAKE_MATCH_1}")
  endforeach()
  if(BUILD_TESTING)
    add_executable(test-au-host "${CMAKE_SOURCE_DIR}/tests/plugin/test_au_host.cpp")
    target_link_libraries(test-au-host PRIVATE "-framework AudioToolbox" "-framework CoreFoundation")
    add_dependencies(test-au-host Krose-au)
    add_test(NAME au-host COMMAND test-au-host "$<TARGET_BUNDLE_DIR:Krose-au>")
  endif()
  target_sources(Krose-app PRIVATE StandaloneStartup.mm)
  include("${CMAKE_SOURCE_DIR}/cmake/MacOSAppIcon.cmake")
  krose_add_macos_icon(Krose-app)
  # Re-sign the bundle when an icon-only edit updates its sealed resources.
  set_property(TARGET Krose-app APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/Krose.icns")
  foreach(target IN LISTS _plugin_targets)
    target_sources(${target} PRIVATE storage/OpenDirectory.mm)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E rm -f "$<TARGET_BUNDLE_DIR:${target}>/Contents/Resources/editor.html"
        "$<TARGET_BUNDLE_DIR:${target}>/Contents/Resources/EXPCM001.pcm"
      COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:${target}>"
      VERBATIM)
  endforeach()
endif()
if(WIN32)
  # iPlug2 marks resources for Apple bundles; Windows needs explicit copies.
  foreach(target Krose-vst3 Krose-app)
    if(target STREQUAL "Krose-vst3")
      set(_destination "${CMAKE_BINARY_DIR}/out/Krose.vst3/Contents/Resources")
    else()
      set(_destination "${CMAKE_BINARY_DIR}/out/Resources")
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${_destination}"
      COMMAND ${CMAKE_COMMAND} -E rm -f "${_destination}/EXPCM001.pcm"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KROSE_NATIVE_IMAGES}
        "${SEGRAND_GENERATED}/SEGrand.samples" "${_bank_dir}/Factory.samples"
        ${KROSE_LICENSE_RESOURCES} "${_destination}"
      VERBATIM)
    target_compile_options(${target} PRIVATE /utf-8)
  endforeach()
endif()
