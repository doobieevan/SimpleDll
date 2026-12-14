cmake_minimum_required(VERSION 3.16)
project(ModMenu CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)

# ── MinHook (static) ────────────────────────────────────────
add_library(MinHook STATIC IMPORTED)
set_target_properties(MinHook PROPERTIES
    IMPORTED_LOCATION "${CMAKE_SOURCE_DIR}/lib/MinHook.lib"
)
set_target_properties(MinHook PROPERTIES
    INTERFACE_LINK_LIBRARIES "user32;gdi32;winspool;comdlg32;advapi32;shell32;ole32;oleaut32;uuid;odbc32;ws2_32"
)

# ── JSON (header-only) ──────────────────────────────────────
add_library(Json INTERFACE)
target_include_directories(Json INTERFACE
    "${CMAKE_SOURCE_DIR}/lib/json/include"
    "${CMAKE_SOURCE_DIR}/build/include"
)

# ── ModMenu.exe ─────────────────────────────────────────────
add_executable(ModMenu src/main.cpp src/process_scanner.cpp src/injector.cpp src/config.cpp src/ipc_manager.cpp src/input_handler.cpp src/overlay_menu.cpp)

target_link_libraries(ModMenu MinHook Json)

# ── GameHook.dll ────────────────────────────────────────────
add_library(GameHook SHARED src/gamehook.cpp)
target_compile_definitions(GameHook PRIVATE UNORDERED_MAP=std::unordered_map)
target_link_libraries(GameHook MinHook Json)
set_target_properties(GameHook PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
