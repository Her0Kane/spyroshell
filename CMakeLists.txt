cmake_minimum_required(VERSION 3.20)
project(core_engine CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(src)

add_executable(core_engine WIN32
    src/main.cpp
    src/Font3D.cpp
    src/Renderer3D.cpp
    src/Terminal3D.cpp
    src/AudioSystem.cpp
)

target_link_libraries(core_engine PRIVATE
    d3d12
    dxgi
    d3dcompiler
    user32
    gdi32
    dwmapi
    winmm
)

if(MSVC)
    target_link_options(core_engine PRIVATE /SUBSYSTEM:WINDOWS)
endif()
