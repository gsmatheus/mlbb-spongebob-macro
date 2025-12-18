cmake_minimum_required(VERSION 3.20)

project(bang_macros_cpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
  add_definitions(-DWIN32_LEAN_AND_MEAN)
endif()

# Fixar caminho do Qt6 para MSYS2 MinGW64
set(Qt6_DIR "C:/msys64/mingw64/lib/cmake/Qt6" CACHE PATH "Qt6 cmake dir")
set(CMAKE_PREFIX_PATH "C:/msys64/mingw64" CACHE PATH "MSYS2 mingw64 prefix")

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 COMPONENTS Widgets Core REQUIRED)

set(SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

set(SOURCES
  ${SRC_DIR}/main.cpp
  ${SRC_DIR}/macro_model.cpp
  ${SRC_DIR}/json_io.cpp
  ${SRC_DIR}/task_executor.cpp
  ${SRC_DIR}/key_injector.cpp
  ${SRC_DIR}/hotkey_manager.cpp
  ${SRC_DIR}/mouse_hook.cpp
  ${SRC_DIR}/keyboard_hook.cpp
  ${SRC_DIR}/key_capture.cpp
  ${SRC_DIR}/macro_app.cpp
)

set(HEADERS
  ${SRC_DIR}/macro_model.hpp
  ${SRC_DIR}/json_io.hpp
  ${SRC_DIR}/task_executor.hpp
  ${SRC_DIR}/key_injector.hpp
  ${SRC_DIR}/hotkey_manager.hpp
  ${SRC_DIR}/mouse_hook.hpp
  ${SRC_DIR}/macro_app.hpp
  ${SRC_DIR}/key_capture.hpp
)

add_executable(bang_macros_cpp
  ${SOURCES}
)

target_include_directories(bang_macros_cpp PRIVATE ${SRC_DIR})

target_link_libraries(bang_macros_cpp PRIVATE Qt6::Widgets Qt6::Core)

if(WIN32)
  target_link_libraries(bang_macros_cpp PRIVATE user32)
endif()
