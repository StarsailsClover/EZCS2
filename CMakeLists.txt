# VS2026专用配置
cmake_minimum_required(VERSION 3.28)
project(EZCS2 VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# 包含目录
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/utils
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gsi
    ${CMAKE_CURRENT_SOURCE_DIR}/src/training
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/mcp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/cs2-dumper/output
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/cpp-httplib
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/backends
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/nlohmann-json/single_include
)

# 查找包
find_package(Threads REQUIRED)

# VS2026特定设置
if(MSVC)
    # 关键：禁用某些警告和特性
    add_compile_options(
        /W3
        /WX-
        /permissive
        /sdl-
        /MP
        /O2
        /utf-8
        /Zc:__cplusplus
        /wd4819
        /wd4996
        /wd4244
        /wd4267
    )
    
    # 关键：不使用/permissive-，因为它会导致系统头文件错误
    
    # Windows定义
    add_compile_definitions(
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
        _WIN32_WINNT=0x0A00
        NTDDI_VERSION=0x0A000000
        _ALLOW_RTCc_IN_STL
        __STDC_WANT_SECURE_LIB__=1
    )
endif()

# 源文件
set(EZCS2_SOURCES
    src/main.cpp
    src/core/PlayerData.cpp
    src/utils/MemoryReader.cpp
    src/gsi/GSIServer.cpp
    src/training/CounterStrafeTrainer.cpp
    src/ui/UIManager.cpp
    src/mcp/MCPService.cpp
)

# ImGui源文件
set(IMGUI_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/imgui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/imgui_draw.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/imgui_tables.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/imgui_widgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/backends/imgui_impl_win32.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../dependencies/imgui/backends/imgui_impl_dx11.cpp
)

# 创建外部可执行文件
add_executable(${PROJECT_NAME}_External ${EZCS2_SOURCES} ${IMGUI_SOURCES})

# 创建内部注入 DLL
add_library(${PROJECT_NAME}_Internal SHARED 
    src/core/dllmain.cpp
    src/core/PlayerData.cpp
    src/utils/MemoryReader.cpp
    src/training/CounterStrafeTrainer.cpp
    src/training/PreaimTrainer.cpp
    src/training/BallisticVisualizer.cpp
    src/training/AICoach.cpp
    src/mcp/MCPService.cpp
    ${IMGUI_SOURCES}
)

# 外部版本链接库
target_link_libraries(${PROJECT_NAME}_External
    Threads::Threads
    d3d11
    dxgi
    d3dcompiler
    dwmapi
    gdi32
    shell32
    ws2_32
    winmm
)

# 内部DLL链接库 (增加MinHook)
# 注意：这里需要确保你的环境中有MinHook，或者使用git submodule引入
target_link_libraries(${PROJECT_NAME}_Internal
    Threads::Threads
    d3d11
    dxgi
    d3dcompiler
    gdi32
    winmm
)

# 定义宏，用于内部模式切换
target_compile_definitions(${PROJECT_NAME}_Internal PRIVATE EZCS2_INTERNAL)

# Windows特定定义
if(WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE 
        IMGUI_DISABLE_OBSOLETE_FUNCTIONS
        IMGUI_IMPL_API=extern
    )
endif()