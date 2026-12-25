cmake_minimum_required(VERSION 3.20)
project(SC2AutoKicker VERSION 1.0.0 LANGUAGES C CXX RC)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "This project only builds for 64-bit Windows")
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS)
add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)

set(MINHOOK ${CMAKE_CURRENT_SOURCE_DIR}/vendor/minhook)
add_library(minhook STATIC ${MINHOOK}/src/buffer.c ${MINHOOK}/src/hook.c
    ${MINHOOK}/src/trampoline.c ${MINHOOK}/src/hde/hde64.c)
target_include_directories(minhook PUBLIC ${MINHOOK}/include)

set(IMGUI ${CMAKE_CURRENT_SOURCE_DIR}/vendor/imgui)
add_library(imgui STATIC ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
    ${IMGUI}/imgui_widgets.cpp ${IMGUI}/backends/imgui_impl_win32.cpp ${IMGUI}/backends/imgui_impl_dx9.cpp)
target_include_directories(imgui PUBLIC ${IMGUI} ${IMGUI}/backends)
target_link_libraries(imgui PUBLIC d3d9)

add_library(overlay SHARED src/overlay.cpp)
target_link_libraries(overlay PRIVATE minhook imgui winhttp)
target_compile_options(overlay PRIVATE /W4)
set_target_properties(overlay PROPERTIES OUTPUT_NAME SC2AutoKicker)

# The DLL is packed into the program as a resource.
set(PACKED ${CMAKE_CURRENT_BINARY_DIR}/packed)
add_custom_target(pack_overlay
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PACKED}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:overlay> ${PACKED}/SC2AutoKicker.dll)
add_dependencies(pack_overlay overlay)
add_executable(loader WIN32 src/loader.cpp src/loader.rc)
add_dependencies(loader pack_overlay)
set_source_files_properties(src/loader.rc PROPERTIES OBJECT_DEPENDS ${PACKED}/SC2AutoKicker.dll)
target_include_directories(loader PRIVATE ${PACKED})
target_link_libraries(loader PRIVATE psapi)
target_compile_options(loader PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4>)
# Different names keep the program's and the DLL's side files apart.
set_target_properties(loader PROPERTIES OUTPUT_NAME SC2AutoKicker PDB_NAME SC2AutoKickerLoader)
set_target_properties(overlay PROPERTIES ARCHIVE_OUTPUT_NAME SC2AutoKickerDll)

include(CTest)
if(BUILD_TESTING)
    add_executable(unit_tests tests/unit_tests.cpp)
    target_include_directories(unit_tests PRIVATE src)
    add_test(NAME unit_tests COMMAND unit_tests)

    # Shows which addresses an SC2 version supports; see docs/UPDATING.md.
    add_executable(check_signatures tests/check_signatures.cpp)
    target_include_directories(check_signatures PRIVATE src)
    target_link_libraries(check_signatures PRIVATE psapi)

    # Loads the real DLL in a small Direct3D window, then unloads it.
    add_executable(render_host WIN32 tests/render_host.cpp)
    target_link_libraries(render_host PRIVATE d3d9)
    add_dependencies(render_host overlay)

    # Draws the menu with made-up players: menu_preview <tab 0-3, or 4 for the ban window> <output.bmp>
    add_executable(menu_preview tests/menu_preview.cpp)
    target_include_directories(menu_preview PRIVATE src)
    target_link_libraries(menu_preview PRIVATE imgui)
endif()
