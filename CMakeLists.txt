cmake_minimum_required(VERSION 3.21)
project(cs2esp LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "Only MSVC is supported.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_GENERATOR_PLATFORM STREQUAL "x64")
    message(FATAL_ERROR "Configure with a Visual Studio generator and -A x64.")
endif()
set(CMAKE_CONFIGURATION_TYPES "Release" CACHE STRING "Supported configuration" FORCE)
option(DIAG "Define DIAG for optional source diagnostics" OFF)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
add_executable(cs2esp WIN32
    ${APP_SOURCES}
    vendor/imgui/imgui.cpp
    vendor/imgui/imgui_draw.cpp
    vendor/imgui/imgui_tables.cpp
    vendor/imgui/imgui_widgets.cpp
    vendor/imgui/backends/imgui_impl_win32.cpp
    vendor/imgui/backends/imgui_impl_dx11.cpp
)
target_compile_features(cs2esp PRIVATE cxx_std_17)
set_target_properties(cs2esp PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/x64/Release"
)
target_include_directories(cs2esp PRIVATE src vendor/imgui vendor/imgui/backends)
target_compile_definitions(cs2esp PRIVATE
    _CRT_SECURE_NO_WARNINGS
    $<$<CONFIG:Release>:NDEBUG>
    $<$<BOOL:${DIAG}>:DIAG>
)
target_compile_options(cs2esp PRIVATE /W4 /WX /utf-8)
target_link_libraries(cs2esp PRIVATE d3d11 dxgi user32 gdi32 dwmapi dcomp)

