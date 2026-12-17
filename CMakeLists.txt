cmake_minimum_required(VERSION 3.24)
project(FovMenu VERSION 0.1.0 LANGUAGES CXX)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use an x64 MSVC toolchain")
endif()

# Only the six ScriptHookV exports used by this plugin are needed at link time.
set(shv_import "${CMAKE_CURRENT_BINARY_DIR}/ScriptHookV.lib")
add_custom_command(OUTPUT "${shv_import}"
    COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${CMAKE_CURRENT_SOURCE_DIR}/src/ScriptHookV.def" "/out:${shv_import}"
    DEPENDS src/ScriptHookV.def VERBATIM)

set(reference vendor/FirstPersonExtended)
add_library(FovMenu MODULE src/Main.cpp src/Camera.cpp src/Menu.cpp
    ${reference}/Pattern.cpp ${reference}/MemoryPatch.cpp "${shv_import}")
target_include_directories(FovMenu PRIVATE ${reference})
target_compile_features(FovMenu PRIVATE cxx_std_20)
target_compile_definitions(FovMenu PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_compile_options(FovMenu PRIVATE /W4 /permissive- /utf-8)
target_link_libraries(FovMenu PRIVATE user32 "${shv_import}")
set_target_properties(FovMenu PROPERTIES SUFFIX ".asi"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
install(TARGETS FovMenu LIBRARY DESTINATION . RUNTIME DESTINATION .)
install(FILES FovMenu.ini DESTINATION .)
install(FILES ${reference}/LICENSE DESTINATION . RENAME FovMenu.LICENSE.txt)
